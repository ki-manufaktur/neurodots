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

#include "display.h"
#include "game.h"
#include "hardware/pio.h"

Display::Display(uint8_t brightness)
{
    for (uint8_t i = 0; i < NUM_PIXELS; ++i)
    {
        this->pix_array[i] = 0;
        this->pix_home[i] = true;
    }
    this->update_brightness(brightness);
}

void Display::update_brightness(uint8_t brightness)
{
    auto fill_palette = [](uint32_t palette[6], uint8_t b)
    {
        // Exact integer GRB palette (no float rounding loss at low brightness):
        // 0 = Off/Black, 1 = White, 2 = Red, 3 = Green, 4 = Yellow, 5 = Blue
        palette[0] = 0;
        palette[1] = urgb_u32(b, b, b);
        palette[2] = urgb_u32(b, 0, 0);
        palette[3] = urgb_u32(0, b, 0);
        palette[4] = urgb_u32(b, b, 0);
        palette[5] = urgb_u32(0, 0, b);
    };

    fill_palette(this->color_map, brightness);

    uint8_t dim_b = static_cast<uint8_t>((static_cast<uint16_t>(brightness) * DISPLACED_BRIGHTNESS_SCALE + 127u) / 255u);
    if (brightness > 0 && dim_b == 0)
    {
        dim_b = 1;
    }
    fill_palette(this->dim_color_map, dim_b);
}

void Display::put_pixel(uint32_t pixel_grb)
{
    pio_sm_put_blocking(pio0, 0, pixel_grb << 8u);
}

void Display::off()
{
    for (uint8_t i = 0; i < NUM_PIXELS; ++i)
    {
        this->pix_array[i] = 0;
        this->pix_home[i] = true;
        put_pixel(0);
    }
    while (!pio_sm_is_tx_fifo_empty(pio0, 0))
    {
        tight_loop_contents();
    }
    sleep_us(WS2812_RESET_US);
}

void Display::push_leds()
{
    for (uint8_t i = 0; i < NUM_PIXELS; ++i)
    {
        uint8_t color_id = this->pix_array[i];
        if (color_id < 6)
        {
            const uint32_t *pal = this->pix_home[i] ? this->color_map : this->dim_color_map;
            put_pixel(pal[color_id]);
        }
        else
        {
            put_pixel(0);
        }
    }
    while (!pio_sm_is_tx_fifo_empty(pio0, 0))
    {
        tight_loop_contents();
    }
    sleep_us(WS2812_RESET_US);
}

uint32_t Display::urgb_u32(uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)(r) << 8) |
           ((uint32_t)(g) << 16) |
           (uint32_t)(b);
}

void Display::serialize_maze(const uint8_t maze[6][6], const uint8_t maze_mask[6][6], bool highlight_home)
{
    uint8_t mask[6][6] = {
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1}};
    if (maze_mask != nullptr)
    {
        for (uint8_t i = 0; i < 6; ++i)
        {
            for (uint8_t j = 0; j < 6; ++j)
            {
                mask[i][j] = maze_mask[i][j];
            }
        }
    }

    auto set_cell = [&](uint8_t idx, uint8_t r, uint8_t c)
    {
        this->pix_array[idx] = maze[r][c] * mask[r][c];
        this->pix_home[idx] = (!highlight_home) || (maze[r][c] == Game::SOLUTION[r][c]);
    };

    for (uint8_t i = 0; i < 4; i++)
    {
        set_cell(i, 0, i + 1);
    }
    for (uint8_t i = 0; i < 6; i++)
    {
        set_cell(i + 4, 1, 5 - i);
    }
    for (uint8_t i = 0; i < 6; i++)
    {
        set_cell(i + 10, 2, i);
    }
    for (uint8_t i = 0; i < 6; i++)
    {
        set_cell(i + 16, 3, 5 - i);
    }
    for (uint8_t i = 0; i < 6; i++)
    {
        set_cell(i + 22, 4, i);
    }
    for (uint8_t i = 0; i < 4; i++)
    {
        set_cell(i + 28, 5, 4 - i);
    }
}

void Display::serialize_maze_inner(const uint8_t maze[6][6])
{
    uint8_t maze_mask[6][6] = {};

    for (uint8_t i = 2; i < 4; ++i)
    {
        for (uint8_t j = 2; j < 4; ++j)
        {
            maze_mask[i][j] = 1;
        }
    }

    this->serialize_maze(maze, maze_mask, false);
}

void Display::serialize_maze_middle(const uint8_t maze[6][6])
{
    uint8_t maze_mask[6][6] = {};

    for (uint8_t i = 1; i < 5; ++i)
    {
        for (uint8_t j = 1; j < 5; ++j)
        {
            maze_mask[i][j] = 1;
        }
    }

    this->serialize_maze(maze, maze_mask, false);
}

void Display::serialize_maze_hide_row(const uint8_t maze[6][6], uint8_t row)
{
    uint8_t maze_mask[6][6] = {
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1}};

    if (row < 6)
    {
        for (uint8_t i = 0; i < 6; ++i)
        {
            maze_mask[row][i] = 0;
        }
    }

    this->serialize_maze(maze, maze_mask, true);
}

void Display::serialize_maze_hide_col(const uint8_t maze[6][6], uint8_t col)
{
    uint8_t maze_mask[6][6] = {
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1, 1}};

    if (col < 6)
    {
        for (uint8_t i = 0; i < 6; ++i)
        {
            maze_mask[i][col] = 0;
        }
    }

    this->serialize_maze(maze, maze_mask, true);
}

void Display::serialize_settings(uint8_t difficulty, uint8_t brightness_idx)
{
    // Settings visualization uses each window's native diffuser color at uniform 100% brightness:
    //   - White perimeter corners (row 0 cols 1,4 & col 0 rows 1,4): mode/axis markers
    //   - Top 2 inner rows (rows 1..2, cols 1..4): Difficulty bar (1..8 dots, left->right)
    //   - Bottom 2 inner rows (rows 4..3, cols 1..4): Brightness bar (1..8 dots, bottom->top)
    uint8_t settings_maze[6][6] = {};

    // Perimeter markers indicating Settings Mode + White brightness preview
    settings_maze[0][1] = 1; // Top-left  (S1/S2: difficulty -1)
    settings_maze[0][4] = 1; // Top-right (S3/S4: difficulty +1)
    settings_maze[1][0] = 1; // Side-top  (S5/S6: brightness +1)
    settings_maze[4][0] = 1; // Side-bot  (S7/S8: brightness -1)

    const uint8_t diff_dots = (difficulty < 8 ? difficulty : 7) + 1;
    for (uint8_t i = 0; i < diff_dots; ++i)
    {
        uint8_t r = 1 + (i / 4); // row 1 (dots 1..4), row 2 (dots 5..8)
        uint8_t c = 1 + (i % 4); // left -> right
        settings_maze[r][c] = Game::SOLUTION[r][c];
    }

    const uint8_t bright_dots = (brightness_idx < 8 ? brightness_idx : 7) + 1;
    for (uint8_t i = 0; i < bright_dots; ++i)
    {
        uint8_t r = 4 - (i / 4); // row 4 (dots 1..4), row 3 (dots 5..8)
        uint8_t c = 1 + (i % 4); // left -> right
        settings_maze[r][c] = Game::SOLUTION[r][c];
    }

    this->serialize_maze(settings_maze, nullptr, false);
}
