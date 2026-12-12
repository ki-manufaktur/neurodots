/* NEURODOTS v2.0 (also supports HW Rev 1.0 via -DNEURODOTS_HW_REV=1)
 * Copyright (C) 2024-2026 ki-manufaktur.de
 *
 * This file is part of NEURODOTS.
 *
 * NEURODOTS is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/critical_section.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/pio.h"
#include "hardware/structs/rosc.h"
#include "hardware/sync.h"

#include "model_data.h"
#include "gpiomap.h"

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/system_setup.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "game.h"
#include "display.h"

#define PUSHBUTTON_PIN 12
#define BTN_DEBOUNCE_US 30000u
#define SW_V1_DEBOUNCE_US 30000u
#define SETTINGS_HOLD_US 2000000u
#define POLL_INTERVAL_MS 2u

#define DEFAULT_BRIGHTNESS_IDX 4 // BRIGHTNESS_LEVELS[4] = 40 (tuned for diffuser in room light)
#define DEFAULT_DIFFICULTY 3     // level2steps[3] = 15 shuffle moves

#define FLASH_TARGET_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define FLASH_SETTINGS_MAGIC 0xA5u

namespace
{

enum AppMode : uint8_t
{
    MODE_IDLE = 0,
    MODE_PLAYING,
    MODE_FINISHED,
    MODE_SETTINGS
};

struct StoredSettings
{
    uint8_t magic;
    uint8_t brightness_idx;
    uint8_t difficulty;
    uint8_t checksum;
};

static_assert(sizeof(StoredSettings) <= FLASH_PAGE_SIZE, "StoredSettings must fit in one flash page");

// -------------------------------------------------------------------------
// Core 1 background AI worker state (RP2040 dual-core)
//   Core 0: switches, button, LEDs, animations -> NEVER blocked by TFLite!
//   Core 1: TFLite Micro inference on latest puzzle snapshot
// -------------------------------------------------------------------------
struct AiSharedState
{
    uint8_t req_maze[6][6];
    int8_t req_last_hint;
    uint32_t req_gen;
    uint32_t done_gen;
    uint8_t result_hint;
};

critical_section_t g_ai_cs;
AiSharedState g_ai = {{{0}}, -1, 0, 0, 0};
volatile bool g_core1_ready = false;

// Dedicated 8 KB stack for Core 1 so TFLite Micro never overflows the default 2 KB stack
uint32_t g_core1_stack[2048];

// TFLite Micro inference state (accessed exclusively by Core 1)
const tflite::Model *g_model = nullptr;
tflite::MicroInterpreter *g_interpreter = nullptr;
TfLiteTensor *g_input_tensor = nullptr;
TfLiteTensor *g_output_tensor = nullptr;

constexpr uint32_t kTensorArenaSize = 32000;
alignas(16) uint8_t g_tensor_arena[kTensorArenaSize];

bool init_tflite()
{
    tflite::InitializeTarget();

    g_model = tflite::GetModel(colordot_q_tfl_tflite);
    if (g_model->version() != TFLITE_SCHEMA_VERSION)
    {
        printf("Model schema version %lu != supported %d\n",
               static_cast<unsigned long>(g_model->version()), TFLITE_SCHEMA_VERSION);
        return false;
    }

    static tflite::MicroMutableOpResolver<12> resolver;
    TfLiteStatus status = kTfLiteOk;
    status = resolver.AddFullyConnected();
    if (status == kTfLiteOk) status = resolver.AddReshape();
    if (status == kTfLiteOk) status = resolver.AddGatherNd();
    if (status == kTfLiteOk) status = resolver.AddSub();
    if (status == kTfLiteOk) status = resolver.AddSlice();
    if (status == kTfLiteOk) status = resolver.AddConv2D();
    if (status == kTfLiteOk) status = resolver.AddDepthwiseConv2D();
    if (status == kTfLiteOk) status = resolver.AddTranspose();
    if (status == kTfLiteOk) status = resolver.AddPad();
    if (status == kTfLiteOk) status = resolver.AddConcatenation();
    if (status == kTfLiteOk) status = resolver.AddMaxPool2D();
    if (status == kTfLiteOk) status = resolver.AddAdd();

    if (status != kTfLiteOk)
    {
        printf("Op resolution failed\n");
        return false;
    }

    static tflite::MicroInterpreter static_interpreter(
        g_model, resolver, g_tensor_arena, kTensorArenaSize);
    g_interpreter = &static_interpreter;

    if (g_interpreter->AllocateTensors() != kTfLiteOk)
    {
        printf("AllocateTensors() failed\n");
        return false;
    }

    g_input_tensor = g_interpreter->input(0);
    g_output_tensor = g_interpreter->output(0);
    return (g_input_tensor != nullptr && g_output_tensor != nullptr);
}

uint8_t run_ai_inference_snapshot(const uint8_t maze[6][6], int8_t last_hint_switch)
{
    if (g_interpreter == nullptr || g_input_tensor == nullptr || g_output_tensor == nullptr)
    {
        return 0;
    }

    for (uint8_t i = 0; i < 36; ++i)
    {
        g_input_tensor->data.i32[i] = maze[i / 6][i % 6];
    }

    g_interpreter->Invoke();

    int8_t max_score = -128;
    uint8_t hint_switch = 0;
    for (uint8_t i = 0; i < NUM_SWITCHES; ++i)
    {
        if ((g_output_tensor->data.int8[i] > max_score) && (static_cast<int8_t>(i) != last_hint_switch))
        {
            max_score = g_output_tensor->data.int8[i];
            hint_switch = i;
        }
    }
    return hint_switch;
}

void core1_ai_worker()
{
    // Allow Core 0 to safely pause Core 1 in RAM during QSPI flash writes
    multicore_lockout_victim_init();

    init_tflite();
    g_core1_ready = true;

    uint32_t local_gen = 0;
    uint8_t local_maze[6][6];
    int8_t local_last_hint = -1;

    while (true)
    {
        bool has_work = false;
        critical_section_enter_blocking(&g_ai_cs);
        if (g_ai.req_gen != local_gen)
        {
            std::memcpy(local_maze, g_ai.req_maze, sizeof(local_maze));
            local_last_hint = g_ai.req_last_hint;
            local_gen = g_ai.req_gen;
            has_work = true;
        }
        critical_section_exit(&g_ai_cs);

        if (!has_work)
        {
            sleep_ms(2);
            continue;
        }

        const uint8_t hint = run_ai_inference_snapshot(local_maze, local_last_hint);

        critical_section_enter_blocking(&g_ai_cs);
        g_ai.result_hint = hint;
        g_ai.done_gen = local_gen;
        critical_section_exit(&g_ai_cs);
    }
}

void submit_ai_job(const uint8_t maze[6][6], int8_t last_hint_switch)
{
    critical_section_enter_blocking(&g_ai_cs);
    std::memcpy(g_ai.req_maze, maze, sizeof(g_ai.req_maze));
    g_ai.req_last_hint = last_hint_switch;
    g_ai.req_gen += 1u;
    critical_section_exit(&g_ai_cs);
}

uint8_t wait_for_ai_hint()
{
    const uint32_t deadline_us = time_us_32() + 1500000u;
    while (true)
    {
        critical_section_enter_blocking(&g_ai_cs);
        const bool ready = (g_ai.done_gen == g_ai.req_gen);
        const uint8_t hint = g_ai.result_hint;
        critical_section_exit(&g_ai_cs);

        if (ready || static_cast<int32_t>(time_us_32() - deadline_us) >= 0)
        {
            return hint;
        }
        sleep_ms(2);
    }
}

// -------------------------------------------------------------------------
// Settings persistence (wear-leveled in last 4 KB flash sector)
// -------------------------------------------------------------------------
uint8_t compute_checksum(uint8_t brightness_idx, uint8_t difficulty)
{
    return static_cast<uint8_t>(FLASH_SETTINGS_MAGIC ^ brightness_idx ^ difficulty);
}

bool is_valid_settings(const StoredSettings &s)
{
    return (s.magic == FLASH_SETTINGS_MAGIC) &&
           (s.brightness_idx < NUM_BRIGHTNESS_LEVELS) &&
           (s.difficulty < NUM_DIFFICULTY_LEVELS) &&
           (s.checksum == compute_checksum(s.brightness_idx, s.difficulty));
}

void load_settings_from_flash(uint8_t &brightness_idx, uint8_t &difficulty, int16_t &current_page)
{
    const int16_t num_pages = static_cast<int16_t>(FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE);
    current_page = -1;

    for (int16_t page = num_pages - 1; page >= 0; --page)
    {
        const uint32_t addr = XIP_BASE + FLASH_TARGET_OFFSET + (static_cast<uint32_t>(page) * FLASH_PAGE_SIZE);
        const auto *stored = reinterpret_cast<const StoredSettings *>(addr);
        if (stored->magic != 0xFFu)
        {
            current_page = page;
            if (is_valid_settings(*stored))
            {
                brightness_idx = stored->brightness_idx;
                difficulty = stored->difficulty;
                return;
            }
            break;
        }
    }

    brightness_idx = DEFAULT_BRIGHTNESS_IDX;
    difficulty = DEFAULT_DIFFICULTY;
}

void save_settings_to_flash(uint8_t brightness_idx, uint8_t difficulty, int16_t &current_page)
{
    const int16_t num_pages = static_cast<int16_t>(FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE);
    current_page += 1;

    const bool need_erase = (current_page >= num_pages || current_page < 0);
    if (need_erase)
    {
        current_page = 0;
    }

    uint8_t buf[FLASH_PAGE_SIZE];
    for (uint32_t i = 0; i < FLASH_PAGE_SIZE; ++i)
    {
        buf[i] = 0xFFu;
    }

    buf[0] = FLASH_SETTINGS_MAGIC;
    buf[1] = brightness_idx;
    buf[2] = difficulty;
    buf[3] = compute_checksum(brightness_idx, difficulty);

    // Pause Core 1 safely in RAM while erasing/programming QSPI XIP flash
    const bool locked_core1 = g_core1_ready;
    if (locked_core1)
    {
        multicore_lockout_start_blocking();
    }

    uint32_t ints = save_and_disable_interrupts();
    if (need_erase)
    {
        flash_range_erase(FLASH_TARGET_OFFSET, FLASH_SECTOR_SIZE);
    }
    flash_range_program(FLASH_TARGET_OFFSET + (static_cast<uint32_t>(current_page) * FLASH_PAGE_SIZE),
                        buf, FLASH_PAGE_SIZE);
    restore_interrupts(ints);

    if (locked_core1)
    {
        multicore_lockout_end_blocking();
    }
}

uint32_t read_rosc_entropy()
{
    uint32_t entropy = 0;
    for (uint8_t i = 0; i < 32; ++i)
    {
        entropy = (entropy << 1u) | (rosc_hw->randombit & 1u);
    }
    return entropy;
}

// -------------------------------------------------------------------------
// GPIO & switch polling
// -------------------------------------------------------------------------
void init_gpio_inputs()
{
#if NEURODOTS_HW_REV == 1
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        const uint8_t p = SWITCH_PINS_V1[sw].pin;
        gpio_init(p);
        gpio_set_dir(p, GPIO_IN);
        gpio_pull_up(p);
    }
#else
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        const uint8_t pins[2] = {SWITCH_PINS[sw].pin_pos0, SWITCH_PINS[sw].pin_pos1};
        for (uint8_t p : pins)
        {
            gpio_init(p);
            gpio_set_dir(p, GPIO_IN);
            gpio_pull_up(p);
        }
    }
#endif

    gpio_init(PUSHBUTTON_PIN);
    gpio_set_dir(PUSHBUTTON_PIN, GPIO_IN);
    gpio_pull_up(PUSHBUTTON_PIN);

    sleep_us(100);
}

#if NEURODOTS_HW_REV == 1
struct SwitchDebounceV1
{
    uint8_t raw_prev[NUM_SWITCHES];
    uint32_t last_change_us[NUM_SWITCHES];
};

void init_switches_state(uint8_t hw_switches[NUM_SWITCHES], SwitchDebounceV1 &deb)
{
    const uint32_t now_us = time_us_32();
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        const uint8_t s = decode_v1_state(gpio_get(SWITCH_PINS_V1[sw].pin), SWITCH_PINS_V1[sw].invert_logic);
        hw_switches[sw] = s;
        deb.raw_prev[sw] = s;
        deb.last_change_us[sw] = now_us;
    }
}

void poll_switches(uint8_t hw_switches[NUM_SWITCHES], bool changed[NUM_SWITCHES],
                   SwitchDebounceV1 &deb, uint32_t now_us)
{
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        const uint8_t raw = decode_v1_state(gpio_get(SWITCH_PINS_V1[sw].pin), SWITCH_PINS_V1[sw].invert_logic);
        if (raw != deb.raw_prev[sw])
        {
            deb.raw_prev[sw] = raw;
            deb.last_change_us[sw] = now_us;
        }
        if ((raw != hw_switches[sw]) && ((now_us - deb.last_change_us[sw]) >= SW_V1_DEBOUNCE_US))
        {
            hw_switches[sw] = raw;
            changed[sw] = true;
        }
        else
        {
            changed[sw] = false;
        }
    }
}
#else
void poll_switches(uint8_t hw_switches[NUM_SWITCHES], bool changed[NUM_SWITCHES])
{
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        const bool p0 = gpio_get(SWITCH_PINS[sw].pin_pos0);
        const bool p1 = gpio_get(SWITCH_PINS[sw].pin_pos1);
        const uint8_t next = decode_spdt_state(p0, p1, hw_switches[sw]);
        changed[sw] = (next != hw_switches[sw]);
        hw_switches[sw] = next;
    }
}
#endif

} // namespace

int main()
{
    stdio_init_all();
    init_gpio_inputs();

    // Launch background TFLite AI worker on Core 1 with dedicated 8 KB stack
    critical_section_init(&g_ai_cs);
    multicore_launch_core1_with_stack(core1_ai_worker, g_core1_stack, sizeof(g_core1_stack));

    // Initialize LED PIO driver on GPIO26 (Rev 1.0: inverting Q1, Rev 2.0: non-inverting U3)
    PIO pio = pio0;
    const uint sm = 0;
#if NEURODOTS_HW_REV == 1
    const uint offset = pio_add_program(pio, &ws2812_inv_program);
    ws2812_inv_program_init(pio, sm, offset, WS2812_PIN, WS2812_FREQ_HZ, IS_RGBW);
#else
    const uint offset = pio_add_program(pio, &ws2812_program);
    ws2812_program_init(pio, sm, offset, WS2812_PIN, WS2812_FREQ_HZ, IS_RGBW);
#endif

    // Load persisted brightness index and difficulty from flash
    uint8_t brightness_idx = DEFAULT_BRIGHTNESS_IDX;
    uint8_t difficulty = DEFAULT_DIFFICULTY;
    int16_t flash_page = -1;
    load_settings_from_flash(brightness_idx, difficulty, flash_page);

    Game game;
    Display display(BRIGHTNESS_LEVELS[brightness_idx]);

    auto update_display = [&]()
    {
        display.serialize_maze(game.maze);
        display.push_leds();
    };

    // Sample initial physical slide switch positions
    uint8_t hw_switches[NUM_SWITCHES] = {0};
    bool sw_changed[NUM_SWITCHES] = {false};
#if NEURODOTS_HW_REV == 1
    SwitchDebounceV1 sw_deb{};
    init_switches_state(hw_switches, sw_deb);
#else
    poll_switches(hw_switches, sw_changed);
#endif

    // Show solved state and smoothly align to actual physical switch positions
    update_display();
    for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
    {
        if (game.switches[sw] != hw_switches[sw])
        {
            sleep_ms(150);
            game.toggle_switch(sw);
            update_display();
        }
    }

    AppMode mode = MODE_IDLE;
    int8_t last_hint_switch = -1;

    uint8_t saved_brightness_idx = brightness_idx;
    uint8_t saved_difficulty = difficulty;

    // Debounced pushbutton state (supports short press + 2 s hold for Settings)
    bool btn_debounced_down = (gpio_get(PUSHBUTTON_PIN) == 0);
    bool btn_raw_prev = btn_debounced_down;
    uint32_t btn_raw_change_us = time_us_32();
    uint32_t btn_press_start_us = btn_raw_change_us;
    bool btn_long_handled = false;

    // Non-blocking win celebration animation state
    uint8_t win_anim_step = 0;
    uint32_t win_anim_next_us = 0;

    while (true)
    {
        const uint32_t now_us = time_us_32();

        // -----------------------------------------------------------------
        // 1. Poll pushbutton (debounced short press + 2 s hold for Settings)
        // -----------------------------------------------------------------
        const bool btn_raw_down = (gpio_get(PUSHBUTTON_PIN) == 0);
        if (btn_raw_down != btn_raw_prev)
        {
            btn_raw_prev = btn_raw_down;
            btn_raw_change_us = now_us;
        }

        if ((btn_raw_down != btn_debounced_down) &&
            ((now_us - btn_raw_change_us) >= BTN_DEBOUNCE_US))
        {
            btn_debounced_down = btn_raw_down;
            if (btn_debounced_down)
            {
                btn_press_start_us = now_us;
                btn_long_handled = false;
            }
            else if (!btn_long_handled)
            {
                const uint32_t press_dur_us = now_us - btn_press_start_us;

                if (mode == MODE_SETTINGS)
                {
                    // Taster: Speichern
                    if ((brightness_idx != saved_brightness_idx) || (difficulty != saved_difficulty))
                    {
                        save_settings_to_flash(brightness_idx, difficulty, flash_page);
                    }

                    display.off();
                    sleep_ms(100);
                    display.serialize_settings(difficulty, brightness_idx);
                    display.push_leds();
                    sleep_ms(120);
                    display.off();
                    sleep_ms(100);

                    game.init();
                    game.sync_switches(hw_switches);
                    update_display();
                    mode = MODE_IDLE;
                    last_hint_switch = -1;
                }
                else if (mode == MODE_IDLE || mode == MODE_FINISHED)
                {
                    // Taster: Neues Spiel
                    const uint32_t seed = now_us ^ (press_dur_us << 7u) ^ read_rosc_entropy();
                    game.shuffle_dots(difficulty, seed, hw_switches);
                    update_display();
                    mode = MODE_PLAYING;
                    last_hint_switch = -1;
                    submit_ai_job(game.maze, last_hint_switch);
                }
                else if (mode == MODE_PLAYING)
                {
                    // Taster: KI-Tipp (result usually already ready from Core 1!)
                    const uint8_t hint_switch = wait_for_ai_hint();
                    last_hint_switch = static_cast<int8_t>(hint_switch);

                    if (hint_switch < 4)
                    {
                        display.serialize_maze_hide_row(game.maze, hint_switch + 1);
                    }
                    else
                    {
                        display.serialize_maze_hide_col(game.maze, hint_switch - 3);
                    }
                    display.push_leds();
                    sleep_ms(250);
                    update_display();
                }
            }
        }

        // Check for 2-second hold -> EINSTELLUNGEN (Taster 2 s halten)
        if (btn_debounced_down && !btn_long_handled &&
            ((now_us - btn_press_start_us) >= SETTINGS_HOLD_US))
        {
            btn_long_handled = true;
            if (mode != MODE_SETTINGS)
            {
                mode = MODE_SETTINGS;
                saved_brightness_idx = brightness_idx;
                saved_difficulty = difficulty;
                display.serialize_settings(difficulty, brightness_idx);
                display.push_leds();
            }
        }

        // -----------------------------------------------------------------
        // 2. Poll all 8 slide switches (Core 0 is NEVER blocked by AI!)
        // -----------------------------------------------------------------
#if NEURODOTS_HW_REV == 1
        poll_switches(hw_switches, sw_changed, sw_deb, now_us);
#else
        poll_switches(hw_switches, sw_changed);
#endif

        for (uint8_t sw = 0; sw < NUM_SWITCHES; ++sw)
        {
            if (!sw_changed[sw])
            {
                continue;
            }

            if (mode == MODE_SETTINGS)
            {
                // Matches Rev 2.0 back silkscreen:
                //   Schwierigkeit: Obere Schalter umlegen (links -1 / rechts +1) -> S1/S2 (-1), S3/S4 (+1)
                //   Helligkeit:    Seitl. Schalter umlegen (oben +1 / unten -1)  -> S5/S6 (+1), S7/S8 (-1)
                if (sw == 4 || sw == 5)
                {
                    if (difficulty > 0) difficulty -= 1;
                }
                else if (sw == 6 || sw == 7)
                {
                    if (difficulty + 1 < NUM_DIFFICULTY_LEVELS) difficulty += 1;
                }
                else if (sw == 0 || sw == 1)
                {
                    if (brightness_idx + 1 < NUM_BRIGHTNESS_LEVELS) brightness_idx += 1;
                }
                else if (sw == 2 || sw == 3)
                {
                    if (brightness_idx > 0) brightness_idx -= 1;
                }

                display.update_brightness(BRIGHTNESS_LEVELS[brightness_idx]);
                display.serialize_settings(difficulty, brightness_idx);
                display.push_leds();
            }
            else
            {
                if (mode == MODE_FINISHED)
                {
                    mode = MODE_IDLE;
                }

                if (last_hint_switch != static_cast<int8_t>(sw))
                {
                    last_hint_switch = -1;
                }

                game.toggle_switch(sw);
                update_display();

                if (mode == MODE_PLAYING && game.check_finish())
                {
                    mode = MODE_FINISHED;
                    win_anim_step = 0;
                    win_anim_next_us = now_us + 200000u;
                }
                else if (mode == MODE_PLAYING)
                {
                    // Hand off latest maze snapshot to Core 1 in < 2 us!
                    submit_ai_job(game.maze, last_hint_switch);
                }
            }
        }

        // -----------------------------------------------------------------
        // 3. Non-blocking win celebration animation
        // -----------------------------------------------------------------
        if (mode == MODE_FINISHED && static_cast<int32_t>(now_us - win_anim_next_us) >= 0)
        {
            switch (win_anim_step)
            {
            case 0:
                display.off();
                win_anim_next_us = now_us + 150000u;
                break;
            case 1:
                display.serialize_maze_inner(game.maze);
                display.push_leds();
                win_anim_next_us = now_us + 150000u;
                break;
            case 2:
                display.serialize_maze_middle(game.maze);
                display.push_leds();
                win_anim_next_us = now_us + 150000u;
                break;
            default:
                update_display();
                win_anim_next_us = now_us + 400000u;
                break;
            }
            win_anim_step = (win_anim_step + 1u) & 3u;
        }

        sleep_ms(POLL_INTERVAL_MS);
    }
}
