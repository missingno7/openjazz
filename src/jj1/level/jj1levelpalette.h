
/**
 *
 * @file jj1levelpalette.h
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
 * The colours of a JJ1 level: animation of backgrounds and tiles, water, and fading.
 *
 * Colours are kept with the six bits per component that the original's display had, as rounding is visible in fades.
 *
 */

#ifndef _JJ1LEVELPALETTE_H
#define _JJ1LEVELPALETTE_H


#include "SDL_wrapper.h"

#include <array>
#include <cstdint>


class File;

namespace jj1 {

class Sim;

} // namespace jj1


/// Colours of a JJ1 level
class JJ1LevelPalette {

	private:
		using Colour = std::array<uint8_t, 3>;
		using Colours = std::array<Colour, 256>;

		const jj1::Sim& sim;

		Colours level; ///< The level's colours, the upper half replaced by colours seen through water
		Colours base; ///< The same as they are in the file
		Colours animated; ///< With animated colours at their current positions
		Colours shown; ///< What is on display
		Colours fadeColours; ///< What is faded to or from
		std::array<Colour, 768> sky; ///< Colours of the rows of the sky

		SDL_Color display[256]; ///< shown, as used by SDL

		int  ringPhase;
		int  fadeStep, fadeSteps;
		bool fading, fadingIn;
		int  respawnTimer; ///< Of the previous pass

		static Colours loadColours (File& file);

		void makeWaterColours ();
		void animate ();
		void animateRings (int offset);
		void darkenWater ();
		void applyFade ();
		void showAnimated ();
		void updateDisplay ();

	public:
		explicit JJ1LevelPalette (const jj1::Sim& levelSim);

		void load (File& file);
		void fadeTo (int steps, int red, int green, int blue);
		void fadeIn (int steps);
		void fadeBright (int steps);
		void fadeFrom (int steps, int red, int green, int blue);
		void pass ();

		bool isFading () const;
		const SDL_Color* getColours () const;

};

#endif

