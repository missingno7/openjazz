/**
 *
 * @file jj1movie.h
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


#ifndef _JJ1MOVIE_H
#define _JJ1MOVIE_H

#include "io/gfx/video.h"


/// Picture of the original's size that fills the screen while the object exists
class JJ1Movie {

	private:
		SDL_Surface* picture;
		unsigned     start; ///< When the clock was started, in milliseconds

	public:
		static constexpr unsigned FRAME_RATE = 70;

		JJ1Movie ();
		~JJ1Movie ();
		JJ1Movie (const JJ1Movie&) = delete; // non construction-copyable
		JJ1Movie& operator=(const JJ1Movie&) = delete; // non copyable

		SDL_Surface* getPicture   () const { return picture; }
		unsigned     getTime      () const;
		void         restartClock ();
		void         draw         ();
		int          show         ();

};

#endif

