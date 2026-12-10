
/**
 *
 * @file jj1levelview.h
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
 * What a JJ1 level looks like.
 *
 */

#ifndef _JJ1LEVELVIEW_H
#define _JJ1LEVELVIEW_H


#include "jj1/sim/jj1sim.h"
#include "jj1levelpalette.h"
#include "jj1levelpanel.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>


/// Draws a JJ1 level, without having any effect on it
class JJ1LevelView {

	private:
		using Block = std::array<uint8_t, 32 * 32>;

		/// How text is aligned
		enum Alignment { LEFT, CENTRE, RIGHT };

		const jj1::Sim& sim;

		JJ1LevelPalette palette;
		JJ1LevelPanel   panel;

		std::vector<Block>            blocks; ///< Pictures of the tiles
		std::vector<std::array<uint8_t, 256>> playerColours; ///< Of other players
		std::vector<jj1::SpriteFrame> glyphs; ///< The on-screen message font

		// The background as far as it was in view in the last pass. Where the sky is visible depends on how a tile came
		// into view, so tiles are not drawn anew in every pass.
		std::vector<uint8_t>  background;
		int                   backgroundX, backgroundY;
		std::vector<uint16_t> drawnMap; ///< Tiles of the background
		std::array<uint8_t, 256> drawnBlocks; ///< Pictures of the blocks in the background
		int                   drawnWater; ///< Water level in the background

		int scrollX, scrollY, respawnTimer, flashTimer; ///< Of the previous pass

		// The part of the canvas which shows the level
		uint8_t* pixels;
		int      pitch;
		int      width, height;
		int      originX, originY; ///< The level's pixel in the top left corner
		int      classicX, classicY; ///< Position of the area that the original shows

		void loadBlocks ();
		void loadGlyphs ();

		uint8_t getBackground (int x, int y, bool redraw, bool changed) const;
		void    updateBackground (bool redraw);

		void drawBackground ();
		void drawPicture (const jj1::SpriteFrame& picture, int x, int y, int shift, int attr, int player = 0);
		void drawSkyOrb (int x, int y, const Block& block);
		void drawReflection (int x, int y, int colour);
		void drawItem (const jj1::DrawItem& item);
		void drawForeground (const jj1::DrawItem& item);
		void drawWater ();
		void drawText (const std::string& text, int x, int y, Alignment alignment);
		void drawTally (bool captions);
		void drawBossEnergy ();
#if OJ_DEBUG
		void drawDebugInfo ();
#endif

	public:
		explicit JJ1LevelView (const jj1::Sim& levelSim);

		void fadeTo (int steps, int red, int green, int blue) { palette.fadeTo(steps, red, green, blue); }
		void fadeIn (int steps) { palette.fadeIn(steps); }
		void fadeBright (int steps) { palette.fadeBright(steps); }
		void fadeFrom (int steps, int red, int green, int blue) { palette.fadeFrom(steps, red, green, blue); }
		bool isFading () const { return palette.isFading(); }

		void setPlayerColours (int number, const std::array<uint8_t, 256>& colours);
		void pass ();
		void draw ();

		const SDL_Color* getPalette () const { return palette.getColours(); }

};

#endif

