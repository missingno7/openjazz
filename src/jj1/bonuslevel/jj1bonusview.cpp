/**
 *
 * @file jj1bonusview.cpp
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


#include "jj1bonusview.h"

#include "io/file.h"
#include "io/gfx/video.h"

#include <algorithm>
#include <cstring>
#include <memory>


namespace {

constexpr int CLASSIC_PITCH = 336; ///< Width of the original's screens, some of which is not visible
constexpr int ROWS = 200;
constexpr int SKY_ROW = 53;
constexpr int PANORAMA_ROW = 96;
constexpr int FLOOR_ROWS = 84;

constexpr int SKY_COLOUR = 128; ///< Colour of the sky's first row
constexpr int KEY = 254; ///< Transparent colour of pictures that have one

constexpr int MAP_PIXELS = 256 * 32;
constexpr int SCALES = 32;

constexpr int HERO_X = 124;
constexpr int HERO_Y = 94;
constexpr int HERO_DEPTH = 90;
constexpr int HERO_STACK = -1; ///< Marks the picture of the player, which is not scaled

constexpr int INTRO_TIME = 180; ///< How long the message is visible
constexpr int FADE_IN = 31;

} // namespace


/**
 * Create the view of a bonus stage.
 *
 * @param bonusSim The bonus stage
 */
JJ1BonusView::JJ1BonusView (const jj1::BonusSim& bonusSim) : sim(bonusSim), screen(0), width(0), pitch(0), classicX(0),
	gemsDrawn(sim.gemsShown), timeDrawn(sim.timeShown), introTimer(-INTRO_TIME), fadeStep(0), fadeSteps(FADE_IN),
	fadingIn(true) {

	loadPictures();

	// Too far to the left, so that all of the floor is updated
	floorX = ((sim.camX >> 11) - 256) & (MAP_PIXELS - 1);
	floorY = (sim.camY >> 11) & (MAP_PIXELS - 1);
	updateFloor();

	animated.fill(0);
	shown.fill(0);
	fadeColours = sim.palette;
	memset(display, 0, sizeof(display));

	resize();

	for (screen = 0; screen < 2; screen++) {

		skyTop[screen] = 43;
		drawSky();
		drawFloor();
		drawText(std::to_string(sim.timeLeft / 60) + ":" + std::to_string(sim.timeLeft % 60 / 10) +
			std::to_string(sim.timeLeft % 10), 230, 0);
		drawObjects();
		drawText("GET " + std::to_string(sim.gemsGoal) + " GEMS", 80, 20);

	}

	screen = 1;

}


/**
 * Load the sprites and the font.
 */
void JJ1BonusView::loadPictures () {

	File file("BONUS.000", PATH_TYPE_GAME);

	pictures.resize(file.loadShort(128));
	firstGlyph = file.loadShort();

	for (Picture& picture: pictures) {

		picture.width = file.loadShort(SW);
		picture.height = file.loadShort(ROWS);
		picture.key = KEY;

		const int size = file.loadShort();
		const int otherSize = file.loadShort();

		if (size == 0xFFFF) {

			const size_t count = picture.width * picture.height;
			std::unique_ptr<uint8_t[]> data(file.loadBlock(std::max<size_t>(otherSize, count)));

			picture.pixels.assign(data.get(), data.get() + count);
			picture.key = 0;
			scale(picture);

		} else if (&picture - pictures.data() >= firstGlyph) loadGlyph(file, picture, size);
		else loadMasked(file, picture, size, otherSize);

	}

}


/**
 * Load a character of the font. There are four sets of its pixels, each with every fourth column.
 *
 * @param file File to read from
 * @param picture Receives the character
 * @param size Size of a set
 */
void JJ1BonusView::loadGlyph (File& file, Picture& picture, int size) {

	const int cols = (picture.width + 3) / 4;

	picture.advance = picture.width;
	picture.width = cols * 4;
	picture.pixels.assign(picture.width * picture.height, KEY);

	for (int set = 0; set < 4; set++) {

		std::unique_ptr<uint8_t[]> data(file.loadBlock(size));

		for (int i = 0; i < std::min(size, cols * picture.height); i++) picture.pixels[(i * 4) + set] = data[i];

	}

}


/**
 * Load a sprite which has a mask. It precedes four sets of pixels, each with every fourth column.
 *
 * @param file File to read from
 * @param picture Receives the sprite
 * @param size Size of a set, groups of four pixels which are not visible at all are left out
 * @param maskSize Size of the mask
 */
void JJ1BonusView::loadMasked (File& file, Picture& picture, int size, int maskSize) {

	const int count = picture.width * picture.height;

	picture.width *= 4;
	picture.pixels.assign(count * 4, KEY);

	if (maskSize < count) throw E_FILE;

	std::unique_ptr<uint8_t[]> mask(file.loadBlock(maskSize));

	for (int set = 0; set < 4; set++) {

		std::unique_ptr<uint8_t[]> data(file.loadBlock(size));
		int pos = 0;

		for (int i = 0; (i < count) && (pos < size); i++) {

			if (mask[i] & (1 << set)) picture.pixels[(i * 4) + set] = data[pos];
			if (mask[i]) pos++;

		}

	}

}


/**
 * Scale a picture.
 *
 * @param picture Picture to which to add its scaled versions
 */
void JJ1BonusView::scale (Picture& picture) {

	for (int size = 1; size <= SCALES; size++) {

		Picture scaled;

		scaled.width = ((size * picture.width) / 10) + 1;
		scaled.height = ((size * picture.height) / 10) + 1;
		scaled.key = picture.key;
		scaled.pixels.reserve(scaled.width * scaled.height);

		const int stepX = (picture.width << 16) / scaled.width;
		const int stepY = (picture.height << 16) / scaled.height;

		for (int y = 0; y < scaled.height; y++)
			for (int x = 0; x < scaled.width; x++)
				scaled.pixels.push_back(picture.pixels[(((y * stepY) >> 16) * picture.width) + ((x * stepX) >> 16)]);

		picture.scaled.push_back(std::move(scaled));

	}

}


/**
 * Adapt the screens to the width of the canvas.
 */
void JJ1BonusView::resize () {

	const int newWidth = std::max(SW, canvasW);

	if (newWidth == width) return;

	const int newPitch = newWidth + CLASSIC_PITCH - SW;
	const int newX = (newWidth - SW) / 2;

	for (std::vector<uint8_t>& pixels: screens) {

		std::vector<uint8_t> resized(newPitch * ROWS, 0);

		// Keep the panel, everything else will be drawn anew

		for (int y = 0; (y < ROWS) && !pixels.empty(); y++)
			memcpy(resized.data() + (y * newPitch) + newX, pixels.data() + (y * pitch) + classicX, SW);

		pixels.swap(resized);

	}

	width = newWidth;
	pitch = newPitch;
	classicX = newX;

}


/**
 * Follow the player with the visible part of the floor.
 */
void JJ1BonusView::updateFloor () {

	const int targetX = (sim.camX >> 11) & (MAP_PIXELS - 1);
	const int targetY = (sim.camY >> 11) & (MAP_PIXELS - 1);

	auto update = [this] (int x, int y) {

		const uint16_t cell = ((y >> 5) * 256) + (x >> 5);
		const uint16_t pixel = (sim.mapTiles[cell] * 1024) + ((y & 31) * 32) + (x & 31);

		floor[((y & 255) * 256) + (x & 255)] = sim.tilePixels[pixel];

	};

	// The original is a pixel late when moving to the left or upwards

	while (floorX != targetX) {

		const int x = (floorX > targetX)? floorX: floorX + 255;

		for (int y = 0; y < 256; y++) update(x, (targetY + y) & (MAP_PIXELS - 1));

		floorX = (floorX + ((floorX > targetX)? -1: 1)) & (MAP_PIXELS - 1);

	}

	while (floorY != targetY) {

		const int y = (floorY > targetY)? floorY: floorY + 255;

		for (int x = 0; x < 256; x++) update((targetX + x) & (MAP_PIXELS - 1), y & (MAP_PIXELS - 1));

		floorY = (floorY + ((floorY > targetY)? -1: 1)) & (MAP_PIXELS - 1);

	}

}


/**
 * Draw the floor.
 */
void JJ1BonusView::drawFloor () {

	const int sine = jj1::Sim::sine(sim.camAngle * 2) / sim.floorDiv;
	const int cosine = jj1::Sim::sine((sim.camAngle + 128) * 2) / sim.floorDiv;

	for (int row = 0; row < FLOOR_ROWS; row++) {

		// Positions on the floor, in 256ths of a pixel

		const int distance = 66736 / (446 - (5 * row));
		const int stepX = static_cast<int16_t>((distance * cosine) >> 8);
		const int stepY = static_cast<int16_t>((distance * sine) >> 8);
		const int left = (static_cast<int>((sim.camX * 32) + 0x800000 + (distance * sine * (row - 30))) >> 8) -
			(40 * stepX);
		const int top = (static_cast<int>((sim.camY * 32) + 0x800000 + (distance * cosine * (30 - row))) >> 8) -
			(40 * stepY);

		uint8_t* pixels = getRow(ROWS - 1 - row);

		for (int x = -classicX; x < width - classicX; x++) {

			// There is a step every four pixels, and half a step after two

			const int count = x >> 2;
			const int half = (x >> 1) & 1;
			const uint16_t texX = left + (count * stepX) + (half * (stepX >> 1));
			const uint16_t texY = top + (count * stepY) + (half * (stepY >> 1));

			pixels[x] = floor[(texY & 0xFF00) | (texX >> 8)];

		}

	}

}


/**
 * Draw the sky, as far as anything has been drawn there, and the horizon.
 */
void JJ1BonusView::drawSky () {

	for (int y = std::max(0, std::min(skyTop[screen], 80)); y < PANORAMA_ROW; y++)
		memset(getRow(y) - classicX, (y < SKY_ROW)? 0: SKY_COLOUR + y - SKY_ROW, pitch);

	for (int y = 0; y < jj1::BonusSim::PANORAMA_HEIGHT; y++) {

		const uint8_t* picture = sim.panorama.data() + (y * jj1::BonusSim::PANORAMA_WIDTH);
		uint8_t* pixels = getRow(PANORAMA_ROW + y);

		for (int x = -classicX; x < width - classicX; x++) pixels[x] = picture[(x + (sim.camAngle * 2)) & 511];

	}

}


/**
 * Draw the objects, the player, and the player's shadow.
 */
void JJ1BonusView::drawObjects () {

	// Position and length of the shadow's rows, some of which are not ellipses
	static const struct { uint8_t y, x, length; } shadow[] = {
		{164, 146, 28}, {165, 140, 40}, {166, 136, 48}, {167, 135, 50}, {168, 136, 48}, {169, 140, 40}, {170, 145, 30}};

	for (const auto& row: shadow)
		for (int x = row.x; x < row.x + row.length; x++) getRow(row.y)[x] &= 3;

	std::vector<jj1::BonusDrawItem> items = sim.drawQueue;

	items.push_back({HERO_X, HERO_Y + sim.jumpY, HERO_DEPTH, sim.heroAnim, HERO_STACK});
	std::stable_sort(items.begin(), items.end(),
		[] (const jj1::BonusDrawItem& a, const jj1::BonusDrawItem& b) { return a.depth > b.depth; });

	skyTop[screen] = HERO_Y + sim.jumpY;

	for (const jj1::BonusDrawItem& item: items) {

		if (item.sprite >= static_cast<int>(pictures.size())) continue;

		const Picture& picture = pictures[item.sprite];

		if (item.stack == HERO_STACK) {

			drawPicture(picture, item.x, item.y);

			continue;

		}

		if (picture.scaled.empty()) continue;

		const int distance = (item.depth < 100)? 0: std::min((((600 - sim.floorDiv) / 2) + item.depth) / 16, SCALES - 1);
		const Picture& scaled = picture.scaled[SCALES - 1 - distance];
		int y = item.y;

		if (item.x + scaled.width > CLASSIC_PITCH) continue;

		for (int i = 0; (i <= item.stack) && (y > 60); i++) {

			y -= scaled.height;
			drawPicture(scaled, item.x - (((scaled.width - 1) >> 4) * 4), y);

		}

		skyTop[screen] = std::min(skyTop[screen], y);

	}

}


/**
 * Draw a picture.
 *
 * @param picture The picture
 * @param x X-coordinate
 * @param y Y-coordinate
 */
void JJ1BonusView::drawPicture (const Picture& picture, int x, int y) {

	const uint8_t* pixels = picture.pixels.data();

	for (int row = y; row < y + picture.height; row++) {

		for (int col = x; col < x + picture.width; col++, pixels++) {

			if ((row < 0) || (row >= ROWS) || (col < -classicX) || (col >= pitch - classicX)) continue;

			if (*pixels != picture.key) getRow(row)[col] = *pixels;

		}

	}

}


/**
 * Write text.
 *
 * @param text The text
 * @param x X-coordinate
 * @param y Y-coordinate
 */
void JJ1BonusView::drawText (const std::string& text, int x, int y) {

	static const char characters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:!/.";

	for (char c: text) {

		const char* character = strchr(characters, c);
		const size_t number = firstGlyph + (character - characters);

		if (character && (number < pictures.size())) {

			drawPicture(pictures[number], x, y);
			x += pictures[number].advance;

		} else x += 12;

	}

}


/**
 * Draw what has changed in the panel.
 */
void JJ1BonusView::drawPanel () {

	const int current = screen;

	if (gemsDrawn != sim.gemsShown) {

		gemsDrawn = sim.gemsShown;

		std::string text = (gemsDrawn < 10)? "!0": "!";
		text += std::to_string(gemsDrawn) + "/" + ((sim.gemsGoal < 10)? "0": "") + std::to_string(sim.gemsGoal);

		for (screen = 0; screen < 2; screen++) drawText(text, 0, 0);

	}

	if (timeDrawn != sim.timeShown) {

		timeDrawn = sim.timeShown;

		const std::string text = std::to_string(timeDrawn / 60) + ":" + std::to_string(timeDrawn % 60 / 10) +
			std::to_string(timeDrawn % 10);

		for (screen = 0; screen < 2; screen++) drawText(text, 230, 0);

	} else if (sim.timeUp) {

		screen = current;
		drawText("TIME UP", 120, 40);

	}

	screen = current;

}


/**
 * Move the message out of the view, every other row to the other side.
 */
void JJ1BonusView::drawIntro () {

	if (introTimer >= 40) return;

	for (int i = 0; (i < 8) && (i < introTimer); i++) {

		const int shift = (introTimer - i) * 4;
		const int length = CLASSIC_PITCH - shift;

		uint8_t* pixels = getRow(19 + (i * 2));

		memmove(pixels, pixels + shift, length);

		// The original goes past the end of the row, into the next one

		pixels = getRow(20 + (i * 2));
		uint8_t* next = getRow(21 + (i * 2));

		for (int x = CLASSIC_PITCH + 3; x > CLASSIC_PITCH + 3 - length; x--) {

			const uint8_t pixel = (x < CLASSIC_PITCH)? pixels[x]: next[x - CLASSIC_PITCH];

			if (x + shift < CLASSIC_PITCH) pixels[x + shift] = pixel;
			else next[x + shift - CLASSIC_PITCH] = pixel;

		}

	}

	introTimer++;

}


/**
 * Start fading to a colour.
 *
 * @param steps Number of passes
 * @param red Red, 6 bits
 * @param green Green
 * @param blue Blue
 */
void JJ1BonusView::fadeTo (int steps, int red, int green, int blue) {

	for (int i = 0; i < 256; i++) {

		fadeColours[i * 3] = red;
		fadeColours[(i * 3) + 1] = green;
		fadeColours[(i * 3) + 2] = blue;

	}

	fadingIn = false;
	fadeStep = 0;
	fadeSteps = steps;

}


/**
 * Animate the colours, and fade.
 */
void JJ1BonusView::updatePalette () {

	constexpr int RING = 16 * 3;

	for (int ring: {112, 192, 208, 224, 240}) {

		uint8_t* colours = animated.data() + (ring * 3);

		// The original loses a colour here
		memmove(colours, colours + 3, RING - 3);
		memcpy(colours + RING - 3, colours, 3);

		if (!isFading()) memcpy(shown.data() + (ring * 3), colours, RING);

	}

	if (isFading()) {

		// As in the original, some of these differ from what one would expect

		const int factor = ((256 / fadeSteps) * fadeStep) & 255;

		for (size_t i = 0; i < shown.size(); i++) {

			const int start = fadingIn? 0: animated[i];
			const int difference = fadeColours[i] - start;

			shown[i] = start + ((difference < 0)? -((-difference * factor) >> 8): (difference * factor) >> 8);

		}

		fadeStep++;

		if (!isFading()) animated = fadeColours;

	}

	for (int i = 0; i < 256; i++) {

		display[i].r = (shown[i * 3] << 2) | (shown[i * 3] >> 4);
		display[i].g = (shown[(i * 3) + 1] << 2) | (shown[(i * 3) + 1] >> 4);
		display[i].b = (shown[(i * 3) + 2] << 2) | (shown[(i * 3) + 2] >> 4);
#if OJ_SDL3 || OJ_SDL2
		display[i].a = SDL_ALPHA_OPAQUE;
#endif

	}

}


/**
 * Advance by one pass.
 *
 * @param advanced Whether or not the simulation has advanced too
 */
void JJ1BonusView::pass (bool advanced) {

	if (advanced) {

		screen = sim.tick & 1;

		resize();
		drawPanel();
		updateFloor();
		drawFloor();
		drawSky();
		drawIntro();
		drawObjects();

		if (sim.isMacroPlaying()) drawText("DEMO", 130, 180);

	}

	updatePalette();

}


/**
 * Draw the beginning of a pause, in which the word PAUSE jumps into the view.
 *
 * @param pass Number of passes since the beginning of the pause
 * @param y Position of the word
 */
void JJ1BonusView::pausePass (int pass, int y) {

	screen = (sim.tick + 1 + pass) & 1;

	resize();
	drawFloor();
	drawSky();
	drawObjects();
	drawText("PAUSE", HERO_X, y);

	skyTop[screen ^ 1] = 33;

}


/**
 * Continue after a pause.
 */
void JJ1BonusView::endPause () {

	introTimer = -1;
	skyTop[0] = skyTop[1] = 33;

}


/**
 * Show what has been drawn.
 */
void JJ1BonusView::draw () {

	video.changePalette(display, 0, 256);
	video.clearScreen(0);

	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);

	const int top = (canvasH - ROWS) / 2;
	const int count = std::min(canvasW, width);
	uint8_t* pixels = static_cast<uint8_t*>(canvas->pixels) + (top * canvas->pitch);

	for (int y = 0; y < ROWS; y++) memcpy(pixels + (y * canvas->pitch), screens[screen].data() + (y * pitch), count);

	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);

}
