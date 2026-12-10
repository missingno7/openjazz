
/**
 *
 * @file jj1levelpanel.h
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
 * The status panel of JJ1 levels.
 *
 */

#ifndef _JJ1LEVELPANEL_H
#define _JJ1LEVELPANEL_H


#include <cstdint>
#include <vector>


namespace jj1 {

class Sim;

} // namespace jj1


/// Status panel of a JJ1 level
class JJ1LevelPanel {

	private:
		const jj1::Sim& sim;

		std::vector<uint8_t> source; ///< Empty panel, followed by digits
		std::vector<uint8_t> icons; ///< Pictures of the weapons
		std::vector<uint8_t> pixels; ///< The panel as it looks at present

		int time; ///< In seconds
		int tenths;
		int icon; ///< Weapon icon in the previous pass
		int iconRows; ///< Visible rows of the icon in the previous pass

		void drawDigit (int x, int y, int digit);
		void drawNumber (int x, int y, int digits, int value);
		void drawIcon (bool initial);
		void drawSparkle ();
		void fill (int x, int y, int width, int height, uint8_t colour);

		void drawModern (uint8_t* dest, int pitch) const;
		void drawCentred (uint8_t* dest, int pitch, int width) const;

		void update (bool initial);

	public:
		static constexpr int WIDTH = 320;
		static constexpr int HEIGHT = 33;

		explicit JJ1LevelPanel (const jj1::Sim& levelSim);

		void pass ();
		void draw (uint8_t* dest, int pitch, int width) const;

};

#endif

