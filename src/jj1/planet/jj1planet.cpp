
/**
 *
 * @file jj1planet.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created planet.c
 * - 3rd February 2009: Renamed planet.c to planet.cpp
 * - 1st August 2012: Renamed planet.cpp to jj1planet.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the loading, displaying and freeing of the planet landing
 * sequence.
 *
 */


#include "jj1planet.h"

#include "io/controls.h"
#include "io/file.h"
#include "io/gfx/font.h"
#include "io/sound.h"
#include "jj1/jj1movie.h"
#include "util.h"

#include <cctype>
#include <cstdlib>
#include <cstring>


namespace {

constexpr int IMAGE_WIDTH = 64;
constexpr int IMAGE_HEIGHT = 55;
constexpr int PLANET_HEIGHT = 51; ///< Rows of the image that are visible

constexpr int BANNER_HEIGHT = 22;

constexpr unsigned char BACKGROUND = 255;

constexpr int STARS = 512;
constexpr int STAR_SPEED = 2;
constexpr int STAR_TAIL = 16; ///< Distance between the two ends of a star's trail
constexpr int STAR_FAR = 500; ///< Distance at which stars appear

// Steps at which something starts
constexpr int START = -140;
constexpr int BANNERS = -20;
constexpr int PLANET = 0;
constexpr int LANDING = 350;

/// Something that is copied to the screen at a different size
struct Picture {

	const unsigned char* pixels;
	int                  pitch;
	int                  width;
	int                  height;

};


/**
 * Draw a picture, centred horizontally.
 *
 * @param screen The screen
 * @param picture The picture
 * @param centreY Y-coordinate of the centre
 * @param width New width
 * @param height New height
 */
void drawScaled (unsigned char* screen, const Picture& picture, int centreY, int width, int height) {

	if ((width < 2) || (height < 2)) return;

	const int stepX = (picture.width << 16) / width;
	const int stepY = (picture.height << 16) / height;

	for (int y = 0; y < height; y++) {

		const unsigned char* const src = picture.pixels + (((y * stepY) >> 16) * picture.pitch);
		unsigned char* const dst = screen + ((centreY - (height >> 1) + y) * SW) + (SW >> 1) - (width >> 1);

		for (int x = 0; x < (width & ~1); x++) dst[x] = src[(x * stepX) >> 16];

	}

}


/// Stars, which leave trails
class Stars {

	private:
		struct Star {
			int x, y;
			int head, tail; ///< Distances of the trail's ends
		};

		Star stars[STARS];
		int  count = 32;

		static bool project (const Star& star, int distance, int& x, int& y);
		static void draw (unsigned char* screen, int x, int y, int distance, int change);

	public:
		Stars ();

		void move (unsigned char* screen);

};


Stars::Stars () {

	const auto random = [](int start) { return (rand() % 250) + start; };

	for (Star& star: stars) {

		const int side = rand() % 5; // There are more stars in one quarter of the screen

		star.x = random(32);
		star.y = random(32);

		if ((side == 0) || (side == 2)) star.x = -star.x;
		if (side >= 2) star.y = -star.y;

		star.head = star.tail = random(150);

	}

}


/**
 * Calculate the position of a star.
 *
 * @return Whether or not it is on the screen
 */
bool Stars::project (const Star& star, int distance, int& x, int& y) {

	// Stars wrap around, as they are 16-bit numbers

	x = (static_cast<short int>(star.x << 8) / distance) + (SW / 2);
	y = (static_cast<short int>(star.y << 8) / distance) + (SH / 2);

	return (x >= 3) && (x <= SW - 4) && (y >= 2) && (y <= SH - 3);

}


/**
 * Change the pixels of a star. Those of banners and planets remain.
 *
 * @param change What to add to the colour, 1 or -1
 */
void Stars::draw (unsigned char* screen, int x, int y, int distance, int change) {

	unsigned char* pixel = screen + (y * SW) + x;

	const auto add = [&](int offset, int amount) {

		if (pixel[offset] & 128) pixel[offset] += change * amount;

	};

	if (distance >= 400) add(0, 1);
	else if (distance >= 300) add(0, 2);
	else if (distance >= 200) {

		add(0, 2);
		add(1, 1);
		add(SW, 1);
		add(SW + 1, 2);

	} else {

		// A diamond, the lowest pixel of which is at the star's position

		const int radius = (distance >= 100)? 1: 2;

		pixel -= SW * radius;

		for (int dy = -radius; dy <= radius; dy++)
			for (int dx = abs(dy) - radius; dx <= radius - abs(dy); dx++) add((dy * SW) + dx, 2);

	}

}


/**
 * Move the stars towards the viewer.
 */
void Stars::move (unsigned char* screen) {

	int x, y;

	if (count < STARS - 2) count++;

	for (int i = 0; i < count; i++) {

		Star& star = stars[i];

		star.head -= STAR_SPEED;

		if ((star.head > 0) && project(star, star.head, x, y)) draw(screen, x, y, star.head, -1);

		// The end of the trail follows

		if (star.tail < star.head + STAR_TAIL) continue;

		star.tail -= STAR_SPEED;

		if ((star.tail > 0) && project(star, star.tail, x, y)) draw(screen, x, y, star.tail, 1);
		else star.head = star.tail = STAR_FAR;

	}

}

} // namespace


/**
 * Create a JJ1 planet approach sequence.
 *
 * @param fileName Name of the file containing the planet data
 */
JJ1Planet::JJ1Planet (const char* fileName) {

	File file(fileName, PATH_TYPE_GAME);

	file.loadShort(); // Unused

	std::unique_ptr<char[]> newName(file.loadTerminatedString());

	for (const char* c = newName.get(); *c; c++) name += tolower(static_cast<unsigned char>(*c));

	file.loadPalette(palette, false);
	palette[BACKGROUND] = palette[0];
	palette[BACKGROUND].r = palette[BACKGROUND].g = palette[BACKGROUND].b = 0;

	std::unique_ptr<unsigned char[]> pixels(file.loadBlock(IMAGE_WIDTH * IMAGE_HEIGHT));

	image.assign(pixels.get(), pixels.get() + (IMAGE_WIDTH * IMAGE_HEIGHT));

}


/**
 * Run the JJ1 planet approach sequence.
 *
 * @return Error code
 */
int JJ1Planet::play () {

	JJ1Movie movie;
	unsigned char* const screen = static_cast<unsigned char*>(movie.getPicture()->pixels);

	// Let the fonts draw the banners

	const char* const title = "now approaching";

	fontmn1->mapPalette(0, MAX_PALETTE_COLORS, 0xC0, MAX_PALETTE_COLORS * 2);
	video.clearScreen(0);
	fontmn1->showString(name.c_str(), 0, 0);
	// Spaces are narrower here
	fontmn1->showString("approaching", fontmn1->showString("now", 0, BANNER_HEIGHT).x + fontmn1->getSpaceWidth() - 1, BANNER_HEIGHT);
	fontmn1->restorePalette();

	SDL_Surface* const banners = video.createSurface(nullptr, SW, BANNER_HEIGHT * 2);

	SDL_BlitSurface(canvas, nullptr, banners, nullptr);

	const unsigned char* const bannerPixels = static_cast<unsigned char*>(banners->pixels);
	const auto bannerWidth = [](const char* text) {
		return fontmn1->getStringWidth(text) + static_cast<int>(strlen(text));
	};
	const Picture nameBanner = {bannerPixels, SW, bannerWidth(name.c_str()), BANNER_HEIGHT};
	const Picture titleBanner = {bannerPixels + (BANNER_HEIGHT * SW), SW, bannerWidth(title) - 1, BANNER_HEIGHT};
	const Picture planet = {image.data(), IMAGE_WIDTH, IMAGE_WIDTH, PLANET_HEIGHT};

	const auto drawBanner = [&](const Picture& banner, int y, int zoom) {

		const int width = (banner.width * zoom) >> 6;
		const int height = (banner.height * zoom) >> 6;

		if ((width < 2) || (height < 2)) return;

		// Remove what might remain of the previous one

		unsigned char* const top = screen + ((y - (height >> 1)) * SW) + (SW >> 1) - (width >> 1);

		memset(top, BACKGROUND, (width & ~1) + 2);
		drawScaled(screen, banner, y + 1, width, height);
		memset(top + ((height + 1) * SW), BACKGROUND, width & ~1);

	};

	Stars stars;
	int nameY = 120;
	int zoom = 2;
	int size = 2;
	int speed = 0;
	int ret = E_NONE;

	stopMusic();

	video.setPalette(palette);
	memset(screen, BACKGROUND, SW * SH);

	const int rate = setSoundRate(SE::PHOTON, 3000);

	for (int step = START; size <= 200; step++) {

		if (step > LANDING) {

			if (step == LANDING + 1) playSound(SE::INVULN);

			speed += 2;
			size += speed;

			if (size > 200) break;

		} else {

			stars.move(screen);

			if (step > BANNERS) {

				if (zoom < 64) zoom++;
				if (nameY < 187) nameY++;

				drawBanner(nameBanner, nameY, zoom);
				drawBanner(titleBanner, 75 - zoom, zoom);

			}

			if (step > PLANET) {

				if (size == 8) playSound(SE::PHOTON);
				if (size < IMAGE_WIDTH) size++;

			}

		}

		if (step > PLANET) drawScaled(screen, planet, SH >> 1, size, (size * PLANET_HEIGHT) >> 6);

		ret = movie.show();

		if ((ret == E_QUIT) || controls.release(C_ESCAPE) || controls.wasCursorReleased()) break;

	}

	setSoundRate(SE::PHOTON, rate);
	video.destroySurface(banners);

	return ret;

}

