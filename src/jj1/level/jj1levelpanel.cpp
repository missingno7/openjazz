
/**
 *
 * @file jj1levelpanel.cpp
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

#include "jj1levelpanel.h"

#include "io/file.h"
#include "jj1/sim/jj1sim.h"
#include "setup.h"

#include <algorithm>
#include <memory>


namespace {

constexpr int SOURCE_SIZE = 46272; ///< Pixels in PANEL.000
constexpr int ROWS = 32; ///< Height of the panel itself. The row below it is black
constexpr uint8_t BLACK = 31;

constexpr int DIGITS_Y = 48; ///< Row of PANEL.000 with the digits
constexpr int DIGIT_WIDTH = 8;
constexpr int DIGIT_HEIGHT = 7;
constexpr int INFINITY_DIGIT = 10; ///< The infinity sign takes the place of two digits

constexpr int ICONS = 6;
constexpr int ICONS_Y = 55; ///< Row of PANEL.000 where the icons begin
constexpr int ICON_WIDTH = 64;
constexpr int ICON_HEIGHT = 26;
constexpr int ICON_SIZE = 2048; ///< Distance between icons in PANEL.000
constexpr int ICON_X = 248;
constexpr int ICON_Y = 3;
constexpr int ICON_SPARKLE = 0xF1; ///< Higher icon numbers show noise

constexpr int TOP = 6; ///< Upper line of digits
constexpr int BOTTOM = 20; ///< Lower line of digits

constexpr int ENERGY_X = 20;
constexpr int ENERGY_WIDTH = 64;

} // namespace


/**
 * Load the panel, and show the state at the start of a level.
 *
 * @param levelSim Simulation of the level
 */
JJ1LevelPanel::JJ1LevelPanel (const jj1::Sim& levelSim) : sim(levelSim), icons(ICONS * ICON_WIDTH * ICON_HEIGHT),
	pixels(WIDTH * HEIGHT, BLACK), time(0), tenths(0), icon(0), iconRows(ICON_HEIGHT) {

	File file("PANEL.000", PATH_TYPE_GAME);

	std::unique_ptr<unsigned char[]> data(file.loadRLE(SOURCE_SIZE));

	source.assign(data.get(), data.get() + SOURCE_SIZE);
	std::copy_n(source.begin(), WIDTH * ROWS, pixels.begin());

	// In the file, the columns of the icons are sorted by their two lowest bits

	uint8_t* pixel = icons.data();

	for (int i = 0; i < ICONS; i++) {

		const uint8_t* picture = &source[(ICONS_Y * WIDTH) + (i * ICON_SIZE)];

		for (int y = 0; y < ICON_HEIGHT; y++)
			for (int x = 0; x < ICON_WIDTH; x++) *(pixel++) = picture[(y * ICON_WIDTH) + ((x & 3) * 16) + (x >> 2)];

	}

	update(true);

}


/**
 * Draw on the panel: Fill a rectangle.
 */
void JJ1LevelPanel::fill (int x, int y, int width, int height, uint8_t colour) {

	for (int row = y; row < y + height; row++) std::fill_n(&pixels[(row * WIDTH) + x], width, colour);

}


/**
 * Draw on the panel: Digit.
 */
void JJ1LevelPanel::drawDigit (int x, int y, int digit) {

	const uint8_t* from = &source[(DIGITS_Y * WIDTH) + ((digit + 1) * DIGIT_WIDTH)];

	for (int row = 0; row < DIGIT_HEIGHT; row++)
		std::copy_n(from + (row * WIDTH), DIGIT_WIDTH, &pixels[((y + row) * WIDTH) + x]);

}


/**
 * Draw on the panel: Number with leading zeroes.
 */
void JJ1LevelPanel::drawNumber (int x, int y, int digits, int value) {

	for (int i = digits - 1; i >= 0; i--) {

		drawDigit(x + (i * DIGIT_WIDTH), y, value % 10);
		value /= 10;

	}

}


/**
 * Draw on the panel: Current weapon.
 *
 * @param initial Whether or not the panel is new
 */
void JJ1LevelPanel::drawIcon (bool initial) {

	const int oldIcon = icon;
	const int oldRows = iconRows;

	icon = sim.panel.icon;
	iconRows = sim.panel.iconRows;

	if (icon > ICON_SPARKLE) {

		drawSparkle();

		return;

	}

	if (icon >= ICONS) return;

	const uint8_t* picture = &icons[icon * ICON_WIDTH * ICON_HEIGHT];
	uint8_t* to = &pixels[(ICON_Y * WIDTH) + ICON_X];

	if (initial || (oldIcon > ICON_SPARKLE) || (iconRows >= ICON_HEIGHT)) {

		for (int y = 0; y < ICON_HEIGHT; y++)
			std::copy_n(picture + (y * ICON_WIDTH), ICON_WIDTH, to + (y * WIDTH));

	} else if ((iconRows > oldRows) && (iconRows > 0)) {

		// New icons slide in from the top

		for (int y = iconRows - 1; y > 0; y--) std::copy_n(to + ((y - 1) * WIDTH), ICON_WIDTH, to + (y * WIDTH));

		std::copy_n(picture + ((ICON_HEIGHT - iconRows) * ICON_WIDTH), ICON_WIDTH, to);

	}

}


/**
 * Draw on the panel: The noise shown while the weapon changes.
 */
void JJ1LevelPanel::drawSparkle () {

	// Two pixels out of every four come from each random number

	for (int pair = 0; pair < 2; pair++) {

		uint16_t value = (pair? sim.panel.sparkleB: sim.panel.sparkleA) + 256;
		uint16_t step = value;

		for (int y = 0; y < ICON_HEIGHT; y++) {

			uint8_t* row = &pixels[((ICON_Y + y) * WIDTH) + ICON_X + (pair * 2)];

			for (int x = 0; x < ICON_WIDTH; x += 8) {

				if (x > 0) value += step;

				row[x] = row[x + 1] = (value ^ 2) & 15;
				row[x + 4] = row[x + 5] = ((value >> 8) ^ 2) & 15;

			}

			step = (step << 1) | (step >> 15);

		}

	}

}


/**
 * Bring the panel up to date.
 *
 * @param initial Whether or not the panel is new
 */
void JJ1LevelPanel::update (bool initial) {

	if (initial || ((sim.cameraMode == jj1::CAMERA_FOLLOW) && (sim.respawnTimer == 0))) {

		time = std::max(0, std::min<int>(sim.timeLeft, 599));
		if (sim.timeLeft > 0) tenths = std::max(0, sim.subSecond / 7);

	}

	drawNumber(20, TOP, 7, sim.panel.score);
	drawNumber(108, TOP, 1, time / 60);
	drawNumber(120, TOP, 2, time % 60);
	if (!initial) drawNumber(140, TOP, 1, tenths);

	drawNumber(108, BOTTOM, 2, std::max<int>(sim.lives, 0));
	drawNumber(168, BOTTOM, 2, sim.worldCount);
	drawNumber(188, BOTTOM, 1, sim.level.number + 1);

	if (sim.weapon == jj1::WEAPON_BLASTER) {

		drawDigit(224, BOTTOM, INFINITY_DIGIT);
		drawDigit(224 + DIGIT_WIDTH, BOTTOM, INFINITY_DIGIT + 1);
		fill(224 + (2 * DIGIT_WIDTH), BOTTOM, DIGIT_WIDTH, DIGIT_HEIGHT, BLACK);

	} else drawNumber(224, BOTTOM, 3, sim.panel.ammo);

	drawIcon(initial);

	const int energy = (sim.panel.energy > 0)? std::max<int>(sim.panel.energy, 4): 0;

	fill(ENERGY_X, BOTTOM, energy, DIGIT_HEIGHT, sim.panel.energyColour);
	fill(ENERGY_X + energy, BOTTOM, ENERGY_WIDTH - energy, DIGIT_HEIGHT, BLACK);

}


/**
 * Bring the panel up to date after a pass.
 */
void JJ1LevelPanel::pass () {

	update(false);

}


/**
 * Draw the panel.
 *
 * @param dest The canvas's first pixel of the panel
 * @param pitch Distance between rows of the canvas
 * @param width Width of the canvas
 */
void JJ1LevelPanel::draw (uint8_t* dest, int pitch, int width) const {

	if (setup.hudStyle == hudType::Modern) drawModern(dest, pitch);
	else if ((setup.hudStyle == hudType::FPS) && (width > WIDTH)) drawCentred(dest, pitch, width);
	else for (int y = 0; y < HEIGHT; y++) std::copy_n(&pixels[y * WIDTH], WIDTH, dest + (y * pitch));

}


/**
 * Draw nothing but the numbers and the energy bar.
 *
 * @param dest The canvas's first pixel of the panel
 * @param pitch Distance between rows of the canvas
 */
void JJ1LevelPanel::drawModern (uint8_t* dest, int pitch) const {

	static const struct { int x, y, width; } areas[] = {
		{20, TOP, 56}, // Score
		{108, TOP, 8}, {120, TOP, 16}, {140, TOP, 8}, // Time
		{ENERGY_X, BOTTOM, ENERGY_WIDTH},
		{108, BOTTOM, 16}, // Lives
		{168, BOTTOM, 16}, {188, BOTTOM, 8}, // Level
		{224, BOTTOM, 24} // Ammunition
	};

	for (const auto& area: areas) {

		for (int y = area.y; y < area.y + DIGIT_HEIGHT; y++)
			std::copy_n(&pixels[(y * WIDTH) + area.x], area.width, dest + (y * pitch) + area.x);

	}

}


/**
 * Draw the panel in the middle of a wide canvas, continuing its pattern to both sides.
 *
 * @param dest The canvas's first pixel of the panel
 * @param pitch Distance between rows of the canvas
 * @param width Width of the canvas
 */
void JJ1LevelPanel::drawCentred (uint8_t* dest, int pitch, int width) const {

	const int left = ((width - WIDTH) / 2) + 5;
	const int right = left + 312;

	for (int y = 0; y < ROWS; y++) {

		uint8_t* row = dest + (y * pitch);

		for (int x = 0; x < left; x++) {

			const int col = x & 31;

			row[x] = source[((y & 15) * WIDTH) + 176 + ((col < 16)? col: 31 - col)];

		}

		std::copy_n(&pixels[(y * WIDTH) + 1], right - left, row + left);

		const int sourceY = (y < 12)? y: (y < 24)? y - 10: y - 16;

		for (int x = right; x < width; x++) row[x] = source[(sourceY * WIDTH) + 199 + (((x - width) & 31) % 9)];

	}

	std::fill_n(dest + (ROWS * pitch), width, BLACK);

}

