/** @file jj1levelpalette.h
 * JJ1 level colours, in the original six-bit DAC precision.
 * Part of OpenJazz, licensed under the GNU GPL version 2 or later.
 */
#ifndef OJ_JJ1LEVELPALETTE_H
#define OJ_JJ1LEVELPALETTE_H

#include "SDL_wrapper.h"
#include <array>
#include <cstdint>

class File;
namespace jj1 { class Sim; }

class JJ1LevelPalette {
	public:
		explicit JJ1LevelPalette (const jj1::Sim& sim);
		void load (File& file);
		void fadeTo (int steps, int red, int green, int blue);
		void fadeIn (int steps);
		void fadeBright (int steps);
		void fadeFrom (int steps, int red, int green, int blue);
		bool isFading () const { return fading; }
		void pass ();
		const SDL_Color* getPalette () const { return display.data(); }

	private:
		using Colour = std::array<uint8_t, 3>;
		using Palette = std::array<Colour, 256>;
		const jj1::Sim& sim;
		Palette base{}, level{}, current{}, flash{}, shown{};
		std::array<Colour, 768> sky{};
		std::array<SDL_Color, 256> display{};
		int cycle = 0, fadeStep = 0, fadeSteps = 0;
		bool fading = false, fadingIn = false;
		int previousRespawn = 0;
		void animate ();
		void updateDisplay ();
};

#endif
