/** @file jj1levelview.h
 * Read-only software presentation of a JJ1 simulation.
 * Part of OpenJazz, licensed under the GNU GPL version 2 or later.
 */
#ifndef OJ_JJ1LEVELVIEW_H
#define OJ_JJ1LEVELVIEW_H

#include "jj1levelpalette.h"
#include "jj1/sim/jj1sim.h"
#include <array>
#include <vector>

/// Owns the level's pictures and presentation state; never changes the simulation.
class JJ1LevelView {
	public:
		/// Construct after startLevel; recreate the view when the simulation loads another level.
		explicit JJ1LevelView (const jj1::Sim& sim);
		~JJ1LevelView ();
		void fadeTo (int steps, int red, int green, int blue);
		void fadeIn (int steps);
		void fadeBright (int steps);
		/// At level start use 31, and white after the approach screen or black otherwise.
		void fadeFrom (int steps, int red, int green, int blue);
		bool isFading () const { return palette.isFading(); }
		/// Call immediately after every Sim::pass, including passes which are not displayed.
		void pass ();
		void draw ();
		/// View-owned display palette, including the current animation and fade.
		const SDL_Color* getPalette () const;

	private:
		const jj1::Sim& sim;
		JJ1LevelPalette palette;
		std::array<std::array<uint8_t, 1024>, 256> blocks{};
		std::vector<uint8_t> panelSource;
		std::array<uint8_t, 320 * 33> panel{};
		std::array<std::array<uint8_t, 64 * 26>, 6> icons{};
		std::vector<jj1::SpriteFrame> glyphs;
		uint8_t* pixels = nullptr;
		int pitch = 0, width = 0, height = 0, viewHeight = 0;
		int originX = 0, originY = 0, centreX = 0, centreY = 0;
		int shownTime = 0, shownTenths = 0, previousIcon = 0, previousRows = 26;
		static constexpr int BACK_WIDTH = 324, BACK_HEIGHT = 167;
		std::array<uint8_t, BACK_WIDTH * BACK_HEIGHT> back{};
		std::array<uint16_t, jj1::MAP_COLS * jj1::MAP_ROWS> previousMap{};
		std::array<uint8_t, 256> previousPictures{};
		int backX = 0, backY = 0, previousWater = 0;
		int previousX = 0, previousY = 0, previousRespawn = 0, previousFlash = 0;
		void updatePanel (bool initial);
		void panelDigit (int offset, int digit);
		void panelNumber (int offset, int digits, int32_t value);
		void drawBackground ();
		void updateBackground (bool redraw);
		void drawItem (const jj1::DrawItem& item);
		void drawForeground (const jj1::DrawItem& item);
		void drawPicture (const jj1::SpriteFrame& picture, int x, int y, int attr = 0);
		void drawPanel ();
		void drawText (const std::string& text, int x, int y, int alignment);
		void drawOverlays (bool afterWater);
		void rectangle (int x, int y, int w, int h, uint8_t colour);
		uint8_t background (int x, int y, bool full = false, bool changed = false) const;
};

#endif
