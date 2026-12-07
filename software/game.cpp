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

#include "game.h"

#include <cstdlib>
#include <cstdint>

constexpr uint8_t Game::SOLUTION[6][6];

Game::Game()
{
    this->init();
}

void Game::init()
{
    for (uint8_t i = 0; i < 6; i++)
    {
        for (uint8_t j = 0; j < 6; j++)
        {
            this->maze[i][j] = Game::SOLUTION[i][j];
        }
    }
    for (uint8_t i = 0; i < 8; i++)
    {
        this->switches[i] = 0;
    }
}

bool Game::check_finish() const
{
    for (uint8_t i = 0; i < 6; i++)
    {
        for (uint8_t j = 0; j < 6; j++)
        {
            if (this->maze[i][j] != Game::SOLUTION[i][j])
            {
                return false;
            }
        }
    }
    return true;
}

void Game::shiftRowRight(uint8_t row)
{
    for (uint8_t i = 5; i > 0; i--)
    {
        this->maze[row][i] = this->maze[row][i - 1];
    }
    this->maze[row][0] = 0;
}

void Game::shiftRowLeft(uint8_t row)
{
    for (uint8_t i = 0; i < 5; i++)
    {
        this->maze[row][i] = this->maze[row][i + 1];
    }
    this->maze[row][5] = 0;
}

void Game::shiftColDown(uint8_t col)
{
    for (uint8_t i = 5; i > 0; i--)
    {
        this->maze[i][col] = this->maze[i - 1][col];
    }
    this->maze[0][col] = 0;
}

void Game::shiftColUp(uint8_t col)
{
    for (uint8_t i = 0; i < 5; i++)
    {
        this->maze[i][col] = this->maze[i + 1][col];
    }
    this->maze[5][col] = 0;
}

void Game::toggle_switch(uint8_t sw)
{
    if (sw >= 8)
    {
        return;
    }

    if (sw < 4)
    {
        // Right-side switches S5..S8 control rows 1..4
        uint8_t row = 1 + sw;
        if (this->switches[sw] == 0)
        {
            this->shiftRowRight(row);
        }
        else
        {
            this->shiftRowLeft(row);
        }
        this->switches[sw] ^= 1;
    }
    else
    {
        // Top switches S1..S4 control columns 1..4
        uint8_t col = sw - 3;
        if (this->switches[sw] == 0)
        {
            this->shiftColDown(col);
        }
        else
        {
            this->shiftColUp(col);
        }
        this->switches[sw] ^= 1;
    }
}

void Game::sync_switches(const uint8_t target_switches[8])
{
    for (uint8_t sw = 0; sw < 8; ++sw)
    {
        if (this->switches[sw] != target_switches[sw])
        {
            this->toggle_switch(sw);
        }
    }
}

void Game::shuffle_dots(uint8_t level, uint32_t seed, const uint8_t physical_switches[8])
{
    static constexpr uint16_t level2steps[NUM_DIFFICULTY_LEVELS] = {
        3, 6, 10, 15, 25, 50, 100, 500
    };

    if (level >= NUM_DIFFICULTY_LEVELS)
    {
        level = NUM_DIFFICULTY_LEVELS - 1;
    }

    srand(seed);

    for (uint8_t attempt = 0; attempt < 64; ++attempt)
    {
        this->init();
        uint16_t steps = level2steps[level];
        int8_t last_sw = -1;

        while (steps > 0)
        {
            uint8_t sw = static_cast<uint8_t>(rand() % 8);
            if (static_cast<int8_t>(sw) != last_sw)
            {
                this->toggle_switch(sw);
                last_sw = static_cast<int8_t>(sw);
                steps -= 1;
            }
        }

        // Align virtual switch states with the real physical slide switches
        this->sync_switches(physical_switches);

        if (!this->check_finish())
        {
            return;
        }
    }
}
