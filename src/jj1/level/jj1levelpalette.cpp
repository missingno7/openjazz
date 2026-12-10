
/**
 *
 * @file jj1levelpalette.cpp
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
 * The colours of a JJ1 level.
 *
 */

#include "jj1levelpalette.h"

#include "io/file.h"
#include "jj1/sim/jj1sim.h"

#include <algorithm>


namespace {

constexpr int SKY_FIRST = 156; ///< First colour of the sky
constexpr int SKY_COLOURS = 100; ///< Number of colours of the sky
constexpr int WATER = 128; ///< From here on, colours are seen through water
constexpr int RINGS = 112; ///< First colour of those that always cycle
constexpr int RING_COLOURS = 15;
constexpr int RING_PHASES = 8;

} // namespace


/**
 * Create the palette of a level.
 *
 * @param levelSim Simulation of the level
 */
JJ1LevelPalette::JJ1LevelPalette (const jj1::Sim& levelSim) : sim(levelSim), display(), ringPhase(0), fadeStep(0),
	fadeSteps(1), fading(false), fadingIn(false), respawnTimer(0) {

	fadeColours.fill({{0, 0, 0}});

}


/**
 * Load 256 colours.
 *
 * @param file File to read from
 *
 * @return The colours
 */
JJ1LevelPalette::Colours JJ1LevelPalette::loadColours (File& file) {

	SDL_Color palette[256];
	Colours colours;

	file.loadPalette(palette);

	for (int i = 0; i < 256; i++) {

		colours[i][0] = palette[i].r >> 2;
		colours[i][1] = palette[i].g >> 2;
		colours[i][2] = palette[i].b >> 2;

	}

	return colours;

}


/**
 * Load the colours at the start of a BLOCKS file.
 *
 * @param file File to read from
 */
void JJ1LevelPalette::load (File& file) {

	base = loadColours(file);

	// The sky's colours are in two parts. The first is used again for the third.

	const Colours upper = loadColours(file);
	const Colours lower = loadColours(file);

	std::copy(upper.begin(), upper.end(), sky.begin());
	std::copy(lower.begin(), lower.end(), sky.begin() + 256);
	sky[255] = sky[256];
	sky[511] = sky[0];
	std::copy(sky.begin(), sky.begin() + 256, sky.begin() + 512);

	level = base;
	if (sim.level.hasWater()) makeWaterColours();

	animated = level;

	// The rings start a step further where the sky is visible

	if (!sim.level.hasWater() || (sim.scrollY < sim.level.getSkyRows())) animate();

	animate();

	shown = animated;
	darkenWater();
	updateDisplay();

}


/**
 * Make the colours which are seen through water.
 */
void JJ1LevelPalette::makeWaterColours () {

	// The sky ends at the colour which is above the water

	const int row = sim.level.getSkyRows() / 3;

	level[127] = sky[(row > 255)? row + 1: row];

	if (row > 511) std::fill(sky.begin() + row + 1, sky.end(), level[127]);
	else if (row > 255) std::fill(sky.begin() + 256, sky.begin() + 512, level[127]);
	else std::fill(sky.begin() + row, sky.end(), level[127]);

	for (int i = 0; i < 128; i++) {

		const int r = base[i][0];
		const int g = base[i][1];
		const int b = base[i][2];

		int red = r / 2;
		int green = (g / 2) + 8;
		int blue = b - (b / 4);

		switch (sim.level.theme) {

			case jj1::THEME_GREEN_WATER:

				red = r / 4;
				green = (g / 2) + 30;
				blue = (b / 2) + 10;

				break;

			case jj1::THEME_NEGATIVE_WATER:

				red = 23 - (r / 4);
				green = 43 - (g / 2);
				blue = 33 - (b / 2);

				break;

			case jj1::THEME_VIOLET_WATER:

				red = ((r * 3) / 4) + 15;
				green = (g * 2) / 3;
				blue = ((b * 3) / 4) + 15;

				break;

			case jj1::THEME_YELLOW_WATER:

				red = r + (r / 4);
				green = g + (g / 4);
				blue = b / 4;

				break;

		}

		level[WATER + i][0] = std::min(red, 63);
		level[WATER + i][1] = std::min(green, 63);
		level[WATER + i][2] = std::min(blue, 63);

	}

	if (sim.level.theme == jj1::THEME_DEEP_WATER) level[255] = {{0, 0, 63}};

}


/**
 * Move animated colours to their positions in this pass.
 */
void JJ1LevelPalette::animate () {

	const int theme = sim.level.theme;

	if (theme == jj1::THEME_SKY) {

		// The sky scrolls at two thirds of the speed of the level

		const int row = std::max<int>(0, sim.scrollY - 10);

		for (int i = 0; i < SKY_COLOURS; i++)
			animated[SKY_FIRST + (((row / 2) + i) % SKY_COLOURS)] = sky[std::min(row / 3 + i, 767)];

	} else if ((theme == jj1::THEME_DEEP_WATER) && (sim.scrollY >= sim.waterLevel)) {

		const int light = sim.getWaterLight();

		for (int i = WATER; i < 240; i++)
			for (int j = 0; j < 3; j++) animated[i][j] = (level[i][j] * light) >> 8;

	} else if (theme == jj1::THEME_PATTERN) {

		for (int y = 0; y < 8; y++) {

			for (int x = 0; x < 8; x++)
				animated[128 + (((y + (sim.scrollY >> 2)) & 7) * 8) + ((x + (sim.scrollX >> 2)) & 7)] =
					base[128 + (y * 8) + x];

		}

	} else if (theme == jj1::THEME_DIAGONAL) {

		for (int i = 0; i < 32; i++) animated[128 + (((sim.scrollX >> 1) + i + sim.scrollY) & 31)] = base[128 + i];

	}

	if ((theme >= jj1::THEME_PATTERN) && (theme <= jj1::THEME_CYCLING)) {

		const int first = (theme == jj1::THEME_PATTERN)? 192: (theme == jj1::THEME_DIAGONAL)? 160: 128;

		for (int ring = first; ring < 224; ring += 32)
			for (int i = 0; i < 32; i++) animated[ring + i] = base[ring + ((sim.tick + i) & 31)];

	}

	if (sim.frameParity) {

		ringPhase = (ringPhase + 1) % RING_PHASES;

		animateRings(0);
		if (sim.isWaterInView()) animateRings(WATER);

	}

}


/**
 * Rotate the three groups of colours which are cycling in all levels.
 *
 * @param offset Number of colours to skip
 */
void JJ1LevelPalette::animateRings (int offset) {

	const Colour* from = &level[offset + RINGS];
	Colour* to = &animated[offset + RINGS];

	for (int i = 0; i < 4; i++) to[i] = from[(ringPhase + 4 - i) % 4];
	for (int i = 0; i < 8; i++) to[4 + i] = from[4 + ((i + 7 - ringPhase) % 8)];
	for (int i = 0; i < 3; i++) to[12 + i] = from[12 + ((ringPhase + 3 - i) % 3)];

}


/**
 * Darken the water's own colour with depth. In the original that gets lost in fades.
 */
void JJ1LevelPalette::darkenWater () {

	if ((sim.level.theme == jj1::THEME_DEEP_WATER) && (sim.scrollY >= sim.waterLevel))
		shown[255] = {{0, 0, static_cast<uint8_t>((63 * sim.getWaterLight()) >> 8)}};

}


/**
 * Fade to a colour.
 *
 * @param steps Number of passes
 * @param red Red component (0 - 63)
 * @param green Green component
 * @param blue Blue component
 */
void JJ1LevelPalette::fadeTo (int steps, int red, int green, int blue) {

	fadeColours.fill({{static_cast<uint8_t>(red), static_cast<uint8_t>(green), static_cast<uint8_t>(blue)}});

	fadeStep = 0;
	fadeSteps = steps;
	fading = true;
	fadingIn = false;

}


/**
 * Fade to the colours of the level.
 *
 * @param steps Number of passes
 */
void JJ1LevelPalette::fadeIn (int steps) {

	// A life begins in the dark
	if (respawnTimer && !sim.respawnTimer) fadeColours.fill({{0, 0, 0}});

	fadeStep = 0;
	fadeSteps = steps;
	fading = true;
	fadingIn = true;

}


/**
 * Fade to brighter and redder colours.
 *
 * @param steps Number of passes
 */
void JJ1LevelPalette::fadeBright (int steps) {

	for (int i = 0; i < 256; i++) {

		fadeColours[i][0] = std::min(63, 2 * (animated[i][0] + 15));
		fadeColours[i][1] = animated[i][1] / 2;
		fadeColours[i][2] = animated[i][2] / 2;

	}

	fadeStep = 0;
	fadeSteps = steps;
	fading = true;
	fadingIn = false;

}


/**
 * Change to a colour, and fade from there to the colours of the level.
 *
 * @param steps Number of passes
 * @param red Red component (0 - 63)
 * @param green Green component
 * @param blue Blue component
 */
void JJ1LevelPalette::fadeFrom (int steps, int red, int green, int blue) {

	fadeTo(steps, red, green, blue);
	fadeIn(steps);

	shown = fadeColours;
	updateDisplay();

}


/**
 * Advance animation and fading.
 */
void JJ1LevelPalette::pass () {

	animate();

	if (fading) applyFade();
	else showAnimated();

	respawnTimer = sim.respawnTimer;
	updateDisplay();

}


/**
 * Show the next step of a fade.
 */
void JJ1LevelPalette::applyFade () {

	// Fades end a little short of their target

	const Colours& from = fadingIn? fadeColours: animated;
	const Colours& to = fadingIn? animated: fadeColours;
	const int factor = ((256 / fadeSteps) * fadeStep) & 255;

	for (int i = 0; i < 256; i++)
		for (int j = 0; j < 3; j++) shown[i][j] = from[i][j] + (((to[i][j] - from[i][j]) * factor) / 256);

	fadeStep++;

	if (fadeStep > fadeSteps) {

		fading = false;
		if (!fadingIn) animated = fadeColours;

	}

}


/**
 * Show animated colours. Other colours stay as the last fade left them.
 */
void JJ1LevelPalette::showAnimated () {

	const int theme = sim.level.theme;

	if (theme == jj1::THEME_SKY)
		std::copy_n(animated.begin() + SKY_FIRST, SKY_COLOURS, shown.begin() + SKY_FIRST);
	else if ((theme >= jj1::THEME_PATTERN) && (theme <= jj1::THEME_CYCLING))
		std::copy_n(animated.begin() + 128, 96, shown.begin() + 128);
	else if ((theme == jj1::THEME_DEEP_WATER) && (sim.scrollY >= sim.waterLevel))
		std::copy_n(animated.begin() + WATER, 240 - WATER, shown.begin() + WATER);

	darkenWater();

	if (sim.frameParity) {

		std::copy_n(animated.begin() + RINGS, RING_COLOURS, shown.begin() + RINGS);

		if (sim.isWaterInView())
			std::copy_n(animated.begin() + WATER + RINGS, RING_COLOURS, shown.begin() + WATER + RINGS);

	}

}


/**
 * Convert the colours on display for use by SDL.
 */
void JJ1LevelPalette::updateDisplay () {

	for (int i = 0; i < 256; i++) {

		display[i].r = (shown[i][0] << 2) + (shown[i][0] >> 4);
		display[i].g = (shown[i][1] << 2) + (shown[i][1] >> 4);
		display[i].b = (shown[i][2] << 2) + (shown[i][2] >> 4);
#if OJ_SDL3 || OJ_SDL2
		display[i].a = SDL_ALPHA_OPAQUE;
#endif

	}

}


/**
 * Whether or not a fade is in progress.
 */
bool JJ1LevelPalette::isFading () const {

	return fading;

}


/**
 * Get the colours on display.
 *
 * @return 256 colours
 */
const SDL_Color* JJ1LevelPalette::getColours () const {

	return display;

}

