/* NEURODOTS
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

#ifndef GPIOMAP_H
#define GPIOMAP_H

#include <cstdint>

#ifndef NEURODOTS_HW_REV
#define NEURODOTS_HW_REV 2
#endif

constexpr uint8_t NUM_SWITCHES = 8;

// Logical switch state convention (matches Game::SOLUTION & TFLite model):
//   sw 0..3 -> Rows 1..4 (right-side switches S5..S8):
//     state 0 = knob LEFT  (row shifted left,  solution state)
//     state 1 = knob RIGHT (row shifted right)
//   sw 4..7 -> Columns 1..4 (top switches S1..S4):
//     state 0 = knob UP    (col shifted up,    solution state)
//     state 1 = knob DOWN  (col shifted down)

#if NEURODOTS_HW_REV == 1

// Rev 1.0 single-throw slide switch mapping (GPIO18..25, internal pull-ups).
struct SwitchPinV1
{
    uint8_t pin;       // Single connected switch throw GPIO
    bool invert_logic; // false: LOW->0, HIGH->1 (rows); true: HIGH->0, LOW->1 (cols)
};

constexpr SwitchPinV1 SWITCH_PINS_V1[NUM_SWITCHES] = {
    {21, false}, // sw 0: Row 1 (GPIO21: LOW=left/0,  HIGH=right/1)
    {20, false}, // sw 1: Row 2 (GPIO20: LOW=left/0,  HIGH=right/1)
    {19, false}, // sw 2: Row 3 (GPIO19: LOW=left/0,  HIGH=right/1)
    {18, false}, // sw 3: Row 4 (GPIO18: LOW=left/0,  HIGH=right/1)
    {25, true},  // sw 4: Col 1 (GPIO25: HIGH=up/0,   LOW=down/1)
    {24, true},  // sw 5: Col 2 (GPIO24: HIGH=up/0,   LOW=down/1)
    {23, true},  // sw 6: Col 3 (GPIO23: HIGH=up/0,   LOW=down/1)
    {22, true},  // sw 7: Col 4 (GPIO22: HIGH=up/0,   LOW=down/1)
};

constexpr uint8_t decode_v1_state(bool pin_level, bool invert_logic)
{
    return static_cast<uint8_t>(invert_logic ? !pin_level : pin_level);
}

#else

// Rev 2.0 dual-throw SPDT slide switch pin mapping (S1..S8 = MS-12D17G3-B).
// Common pin (pad 2) of every switch is tied to GND; both throws (_A, _B)
// use internal RP2040 pull-ups and are active-LOW.
struct SwitchPins
{
    uint8_t pin_pos0; // Active-LOW GPIO for logical state 0 (LEFT for rows, UP for cols)
    uint8_t pin_pos1; // Active-LOW GPIO for logical state 1 (RIGHT for rows, DOWN for cols)
};

constexpr SwitchPins SWITCH_PINS[NUM_SWITCHES] = {
    {21, 16}, // sw 0: Row 1 (S5: /SW5_A=GPIO21 left,  /SW5_B=GPIO16 right)
    {20, 15}, // sw 1: Row 2 (S6: /SW6_A=GPIO20 left,  /SW6_B=GPIO15 right)
    {19, 14}, // sw 2: Row 3 (S7: /SW7_A=GPIO19 left,  /SW7_B=GPIO14 right)
    {18, 13}, // sw 3: Row 4 (S8: /SW8_A=GPIO18 left,  /SW8_B=GPIO13 right)
    {29, 25}, // sw 4: Col 1 (S1: /SW1_B=GPIO29 up,    /SW1_A=GPIO25 down)
    {28, 24}, // sw 5: Col 2 (S2: /SW2_B=GPIO28 up,    /SW2_A=GPIO24 down)
    {27, 23}, // sw 6: Col 3 (S3: /SW3_B=GPIO27 up,    /SW3_A=GPIO23 down)
    {17, 22}, // sw 7: Col 4 (S4: /SW4_B=GPIO17 up,    /SW4_A=GPIO22 down)
};

// Pure SR-latch decoder for a dual-throw SPDT switch (active-LOW throws).
// Returns 0 when only pos0 is closed, 1 when only pos1 is closed,
// and holds `prev_state` while the wiper is mid-travel (both HIGH) or invalid.
constexpr uint8_t decode_spdt_state(bool pos0_level, bool pos1_level, uint8_t prev_state)
{
    const bool closed0 = !pos0_level;
    const bool closed1 = !pos1_level;
    if (closed0 && !closed1)
    {
        return 0;
    }
    if (closed1 && !closed0)
    {
        return 1;
    }
    return prev_state;
}

#endif // NEURODOTS_HW_REV

#endif // GPIOMAP_H
