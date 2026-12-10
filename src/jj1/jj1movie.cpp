/**
 *
 * @file jj1movie.cpp
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2026 OpenJazz contributors
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Shows what is not part of the game itself, at the speed of the original's screen mode.
 *
 */


#include "jj1movie.h"

#include "loop.h"
#include "OpenJazz.h"


/**
 * Start to show a black picture.
 */
JJ1Movie::JJ1Movie () : picture(video.createSurface(nullptr, SW, SH)) {

	video.clearScreen(0);
	video.moviePlayback(true);

	restartClock();

}


/**
 * Return to the size of the game's screen.
 */
JJ1Movie::~JJ1Movie () {

	video.moviePlayback(false);
	video.destroySurface(picture);

}


/**
 * Get the time since the clock was restarted.
 *
 * @return Time, in frames
 */
unsigned JJ1Movie::getTime () const {

	return (static_cast<unsigned>(SDL_GetTicks()) - start) * FRAME_RATE / 1000;

}


void JJ1Movie::restartClock () {

	start = SDL_GetTicks();

}


/**
 * Draw the picture.
 */
void JJ1Movie::draw () {

	SDL_Rect dst = {(canvasW - SW) >> 1, (canvasH - SH) >> 1, 0, 0};

	SDL_BlitSurface(picture, nullptr, canvas, &dst);

}


/**
 * Show the picture for a frame.
 *
 * @return Error code
 */
int JJ1Movie::show () {

	const unsigned frame = getTime();

	draw();

	if (loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

	while (getTime() == frame) SDL_Delay(1);

	return E_NONE;

}

