
/**
 *
 * @file jj1planet.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 3rd February 2009: Created planet.h
 * - 1st August 2012: Renamed planet.h to jj1planet.h
 *
 * @par Licence:
 * Copyright (c) 2009-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef _PLANET_H
#define _PLANET_H


#include "io/gfx/video.h"

#include <string>
#include <vector>


// Class

/// Planet approach sequence
class JJ1Planet {

	private:
		SDL_Color                  palette[MAX_PALETTE_COLORS];
		std::vector<unsigned char> image;
		std::string                name;

	public:
		explicit JJ1Planet (const char* fileName);

		int play ();

};

#endif

