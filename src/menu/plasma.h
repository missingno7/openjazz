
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
		bool snowing;
		bool hidden; ///< The snow has been taken off the screen

		unsigned int randomValue(unsigned int limit);
		void seedDrop(int index, bool nearTop);
		void stepDrops(SDL_Surface* picture, SDL_Surface* normal, SDL_Surface* highlighted);

	public:
		Plasma();
		void reset(bool snow);
		void draw(SDL_Surface* picture, SDL_Surface* normal = nullptr, SDL_Surface* highlighted = nullptr);
		void hideSnow();
};

#endif
