
/**
 *
 * @file jj1scene.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created scene.c
 * - 3rd February 2009: Created scene.h from parts of scene.c
 * - 1st August 2012: Renamed scene.h to jj1scene.h
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2024 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef _SCENE_H
#define _SCENE_H

#include "io/file.h"
#include "io/gfx/video.h"
#include "jj1/jj1movie.h"

#include <string>
#include <vector>


/// Returned by JJ1Scene::play() if a question has been answered with yes
constexpr int JJ1_SCENE_YES = 1;


class Font;

/// Cutscene
class JJ1Scene {

	private:
		/// Animation, the frames of which are read from the file while it is shown
		struct Animation {
			int      image;    ///< File position of the first image
			int      frames;   ///< File position after the first image
			int      next;     ///< File position of the next frame
			int      offset;   ///< Position of the frames in the picture
			unsigned interval; ///< Time between frames
			unsigned shown;    ///< Time of the last frame
			bool     active;
		};

		static constexpr int ANIMATIONS = 8;
		static constexpr int FONTS = 3;

		FilePtr          file;
		JJ1Movie         movie;
		SDL_Surface*     page;    ///< Picture of a page that is not visible yet
		SDL_Surface*     target;  ///< Where to draw, the page or the screen

		int              pages;       ///< Number of pages
		int              dataOffset;  ///< File position of the list of images, animations and palettes
		int              currentPage; ///< Number of the current page, starting at 1

		// What scripts set for more than one page
		SDL_Color        palette[MAX_PALETTE_COLORS];
		Font*            fonts[FONTS];
		Font*            font;
		int              textColour;   ///< Added to the font's colours
		int              shadowColour; ///< -1 for no shadow
		int              textAlign;
		int              lineSpacing;
		int              transition;

		// What scripts set for one page
		Animation        animations[ANIMATIONS];
		int              windowLeft, windowTop, windowRight, windowBottom;
		int              textX, textY;
		bool             question;      ///< Wait for a yes or no
		bool             musicStops;    ///< Stop the music at the end of the page
		bool             keysTurnPages;
		unsigned         timeout;       ///< How long the page is visible, in seconds
		unsigned         timeoutStart;

		bool             lastPage;
		bool             answeredYes;
		std::vector<std::string> soundNames;

		int  playPage       ();
		int  runScript      (int position);
		int  reveal         ();
		int  wipe           ();
		int  waitForEnd     ();

		int  seekData       ();
		std::vector<unsigned char> loadImage ();
		void drawImage      (const std::vector<unsigned char>& image, int x, int y);
		void drawText       (bool numbers);
		void darken         (int brightness);
		void loadAnimation  (Animation& animation);
		void playAnimation  (Animation& animation);
		bool playAnimations ();
		void playTaggedSound ();

	public:
		explicit JJ1Scene (const char* fileName);
		~JJ1Scene ();
		JJ1Scene (const JJ1Scene&) = delete; // non construction-copyable
		JJ1Scene& operator=(const JJ1Scene&) = delete; // non copyable

		int play ();
};

#endif

