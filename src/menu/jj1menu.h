/**
 *
 * @file jj1menu.h
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2026 OpenJazz contributors
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */

#ifndef _JJ1MENU_H
#define _JJ1MENU_H

#include "io/gfx/video.h"
#include "plasma.h"
#include <memory>
#include <string>

namespace jj1menu {

struct SurfaceDeleter {
	void operator() (SDL_Surface* surface) const { video.destroySurface(surface); }
};
using SurfacePtr = std::unique_ptr<SDL_Surface, SurfaceDeleter>;

bool accept ();
void prepareSounds ();
void bevel (int x, int y, int width, int height, int light, int dark);
void menuBox (int left, int top, int right, int bottom);
void panel (int left, int top, int right, int bottom);
int glyphs (const char* string, int x, int y, bool capitals = true);
int text (const char* string, int x, int y, int add = 0, bool capitals = true);
int textWidth (const char* string, bool capitals = true);
int fade (SDL_Color* palette, bool in, int steps);
SurfacePtr capture ();
int highScores (Plasma& plasma, std::string& playerName, int episode = -1, int score = 0);
int bonusStats (int finished, int gems, int time);

}

#endif
