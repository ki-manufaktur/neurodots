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

#ifndef DISPLAY_H
#define DISPLAY_H

#include <cstdint>
#include "pico/stdlib.h"
#include "include/ws2812.h"

#define IS_RGBW false
#define NUM_PIXELS 32
#define WS2812_PIN 26
#define WS2812_FREQ_HZ 833333.0f
#define WS2812_RESET_US 300 // >= 280 us for WS2812B (Rev 1.0) & >= 80 us for SK6812MINI-HS (Rev 2.0)

// 8-step perceptual brightness table tuned for SK6812MINI-HS + 1.00 mm diffuser
// (max ~180 keeps peak USB current comfortably below 500 mA).
constexpr uint8_t NUM_BRIGHTNESS_LEVELS = 8;
constexpr uint8_t BRIGHTNESS_LEVELS[NUM_BRIGHTNESS_LEVELS] = {
    4, 8, 14, 24, 40, 68, 112, 180
};

// Displaced-dot brightness scale (out of 255): ~22% linear PWM (~50% perceived brightness
// under gamma ~2.2) so home-cell dots stand out clearly (set to 255 for uniform brightness).
constexpr uint8_t DISPLACED_BRIGHTNESS_SCALE = 55;

class Display
{
public:
  explicit Display(uint8_t brightness);
  void off();
  void push_leds();
  void serialize_maze(const uint8_t maze[6][6], const uint8_t maze_mask[6][6] = nullptr, bool highlight_home = true);
  void serialize_maze_inner(const uint8_t maze[6][6]);
  void serialize_maze_middle(const uint8_t maze[6][6]);
  void serialize_maze_hide_col(const uint8_t maze[6][6], uint8_t col);
  void serialize_maze_hide_row(const uint8_t maze[6][6], uint8_t row);
  void serialize_settings(uint8_t difficulty, uint8_t brightness_idx);
  void update_brightness(uint8_t brightness);
  uint8_t pix_array[NUM_PIXELS];
  bool pix_home[NUM_PIXELS];

private:
  uint32_t color_map[6];
  uint32_t dim_color_map[6];
  void put_pixel(uint32_t pixel_grb);
  static uint32_t urgb_u32(uint8_t r, uint8_t g, uint8_t b);
};

#endif // DISPLAY_H
