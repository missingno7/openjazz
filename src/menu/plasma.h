
/**
 *
 * @file plasma.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd June 2010: Created plasma.h
 *
 * @par Licence:
 * Copyright (c) 2010 Alireza Nejati
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */

#ifndef OJ_MENU_PLASMA_H
#define OJ_MENU_PLASMA_H

#include "SDL_wrapper.h"

#include <array>
#include <cstdint>

/// Original 320 x 200 menu plasma with the seasonal snow layer.
class Plasma {
	private:
		struct Drop {
			int y;
			int baseX;
			std::uint16_t state;
			unsigned char saved;
		};

		std::array<unsigned char, 256 * 256> texture;
		std::array<Drop, 512> drops;
		unsigned int randomSeed;
		unsigned int frame;
		unsigned int lastTick;
		bool holiday;

		unsigned int randomValue(unsigned int limit);
		void seedDrop(int index, bool nearTop);
		void stepDrops(SDL_Surface* screen, SDL_Surface* background, int xOffset, int yOffset);

	public:
		Plasma();
		void reset(bool holidaySeason);
		void draw(SDL_Surface* screen, SDL_Surface* background, int xOffset, int yOffset);
		void restoreDrops(SDL_Surface* screen, int xOffset, int yOffset);
};

#endif
