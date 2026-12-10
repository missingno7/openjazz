/**
 *
 * @file jj1bonusview.h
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
 * What a JJ1 bonus stage looks like.
 *
 */

#ifndef _JJ1BONUSVIEW_H
#define _JJ1BONUSVIEW_H


#include "jj1bonussim.h"
#include "SDL_wrapper.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>


class File;

/// Draws a JJ1 bonus stage, without having any effect on it
class JJ1BonusView {

	private:
		using Colours = std::array<uint8_t, 256 * 3>;

		struct Picture {

			int width = 0, height = 0;
			int advance = 0; ///< Width of a character
			int key = 0; ///< Transparent colour
			std::vector<uint8_t> pixels;
			std::vector<Picture> scaled; ///< The picture in other sizes

		};

		const jj1::BonusSim& sim;

		std::vector<Picture> pictures; ///< Sprites and the characters of the font
		int firstGlyph; ///< The font's first picture

		std::array<uint8_t, 256 * 256> floor; ///< The part of the map around the player
		int floorX, floorY; ///< Its position on the map

		// The original has two screens, and draws on one while displaying the other. Only parts of them are drawn anew.
		std::vector<uint8_t> screens[2];
		int screen; ///< The screen that has been drawn
		int width, pitch;
		int classicX; ///< Position of the area that the original shows
		int skyTop[2]; ///< From here on, objects have been drawn on the sky

		int gemsDrawn, timeDrawn;
		int introTimer; ///< Until the message has left

		Colours animated; ///< With animated colours at their current positions
		Colours shown; ///< What is on display
		Colours fadeColours; ///< What is faded to
		int     fadeStep, fadeSteps;
		bool    fadingIn;

		SDL_Color display[256]; ///< shown, as used by SDL

		void    loadPictures ();
		void    loadMasked (File& file, Picture& picture, int size, int maskSize);
		void    loadGlyph (File& file, Picture& picture, int size);
		void    scale (Picture& picture);

		uint8_t* getRow (int y) { return screens[screen].data() + (y * pitch) + classicX; }
		void    resize ();
		void    updateFloor ();
		void    updatePalette ();
		void    drawFloor ();
		void    drawSky ();
		void    drawObjects ();
		void    drawPanel ();
		void    drawIntro ();
		void    drawPicture (const Picture& picture, int x, int y);
		void    drawText (const std::string& text, int x, int y);

	public:
		explicit JJ1BonusView (const jj1::BonusSim& bonusSim);

		void fadeTo (int steps, int red, int green, int blue);
		bool isFading () const { return fadeStep <= fadeSteps; }
		bool isIntroOver () const { return introTimer > 38; }
		void pass (bool advanced);
		void pausePass (int pass, int y);
		void endPause ();
		void draw ();

		const SDL_Color* getPalette () const { return display; }

};

#endif
