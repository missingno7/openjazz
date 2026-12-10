
/**
 *
 * @file jj1scene.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created scene.c
 * - 3rd February 2009: Created scene.h from parts of scene.c
 * - 3rd February 2009: Renamed scene.c to scene.cpp
 * - 27th March 2010: Created sceneload.cpp from parts of scene.cpp
 * - 1st August 2012: Renamed scene.cpp to jj1scene.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2024 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the playing of cutscenes.
 *
 */


#include "jj1scene.h"

#include "io/controls.h"
#include "io/gfx/font.h"
#include "io/log.h"
#include "io/sound.h"
#include "menu/jj1menu.h"
#include "util.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>


namespace {

constexpr int PAGES_OFFSET = 25; ///< File position of the list of pages

constexpr int FADE_STEPS = 15;

/// How pages appear
enum Transition {
	FADE = 0,
	WIPE = 2,
	CUT = 4 ///< The page is not faded out, either
};

/// What scripts consist of
enum Command : unsigned char {
	PALETTE = 'P',
	IMAGE = 'L',
	ANIMATION = 0xA6,
	PLAY_ANIMATION = 0xA7,
	DARKEN = 0xB1,
	LOAD_FONT = 'X',
	SELECT_FONT = 'F',
	TEXT = '@',
	TEXT_NUMBERS = '^',
	TEXT_WINDOW = 'W',
	TEXT_POSITION = 'G',
	TEXT_ALIGN = 'J',
	TEXT_COLOUR = 'A',
	TEXT_SHADOW = 0xDB,
	LINE_SPACING = '_',
	MUSIC = '*',
	STOP_MUSIC = '-',
	TRANSITION = '?',
	SHOW = 'S',
	TIMEOUT = ']',
	QUESTION = '#',
	LAST_PAGE = 'Q',
	HOLD = '>',
	END = 'E'
};

// Placeholders in text
constexpr unsigned char TEXT_PAGES = 0x8A;
constexpr unsigned char TEXT_PAGE = 0x8B;

constexpr unsigned char GLYPH_0 = 53;

} // namespace


/**
 * Create a JJ1 cutscene.
 *
 * @param fileName Name of the file containing the cutscene data
 */
JJ1Scene::JJ1Scene (const char* fileName) : file(std::make_unique<File>(fileName, PATH_TYPE_GAME)),
	page(video.createSurface(nullptr, SW, SH)), target(page), pages(0), dataOffset(0), currentPage(1), fonts{},
	font(nullptr), textColour(0), shadowColour(-1), textAlign(0), lineSpacing(0), transition(FADE),
	lastPage(false), answeredYes(false) {

	LOG_TRACE("Scene: %s", fileName);

	memset(palette, 0, sizeof(palette));

	// Check scene file

	std::unique_ptr<char[]> identifier(file->loadString(19));

	if (strncmp(identifier.get(), "Digital Dimensions\x1A", 19) != 0) {

		LOG_ERROR("Scene not valid!");

		return;

	}

	dataOffset = file->loadInt();
	pages = file->loadShort();

}


/**
 * Delete the JJ1 cutscene.
 */
JJ1Scene::~JJ1Scene () {

	video.destroySurface(page);

	// The scene's own sounds have replaced others
	if (!soundNames.empty()) resampleSounds();

}


/**
 * Play the JJ1 cutscene.
 *
 * @return Error code, JJ1_SCENE_YES if a question has been answered with yes
 */
int JJ1Scene::play () {

	int ret = E_NONE;

	while ((ret == E_NONE) && !lastPage && (currentPage <= pages)) ret = playPage();

	if (ret == E_QUIT) return E_QUIT;

	return answeredYes? JJ1_SCENE_YES: E_NONE;

}


/**
 * Play the current page, and choose the next.
 *
 * @return Error code, E_RETURN if the scene ends
 */
int JJ1Scene::playPage () {

	for (Animation& animation: animations) animation = {};

	windowLeft = windowTop = 0;
	windowRight = SW - 1;
	windowBottom = SH - 1;
	textX = textY = 0;
	question = false;
	musicStops = false;
	keysTurnPages = true;
	timeout = 0;

	movie.restartClock();

	target = page;
	memset(page->pixels, 0, page->pitch * page->h);

	file->seek(PAGES_OFFSET + ((currentPage - 1) * 4), true);

	const int position = file->loadInt();

	if (runScript(position) == E_QUIT) return E_QUIT;

	const int ret = waitForEnd();

	if (ret == E_QUIT) return E_QUIT;

	if ((transition != CUT) && (jj1menu::fade(palette, false, FADE_STEPS) == E_QUIT)) return E_QUIT;

	if (musicStops) stopMusic();

	return ret;

}


/**
 * Do what the script of a page says.
 *
 * @param position File position of the script
 *
 * @return Error code
 */
int JJ1Scene::runScript (int position) {

	const int size = file->getSize();

	file->seek(position, true);

	while (file->tell() < size) {

		const unsigned char command = file->loadChar();

		switch (command) {

			case PALETTE:

				currentPage = file->loadShort();
				position = seekData();
				file->loadPalette(palette);
				file->seek(position, true);

				break;

			case IMAGE:
				{
					const int x = static_cast<short int>(file->loadShort());
					const int y = static_cast<short int>(file->loadShort());

					position = seekData();
					drawImage(loadImage(), x, y);
					file->seek(position, true);
				}

				break;

			case ANIMATION:
				{
					Animation& animation = animations[file->loadChar() % ANIMATIONS];

					animation = {};
					animation.offset = file->loadShort();
					animation.offset += file->loadShort() * SW;

					const int rate = file->loadChar();

					if (rate) animation.interval = JJ1Movie::FRAME_RATE / rate;

					position = seekData();
					loadAnimation(animation);
					file->seek(position, true);
				}

				break;

			case PLAY_ANIMATION:

				animations[file->loadChar() % ANIMATIONS].active = true;

				break;

			case DARKEN:

				darken(file->loadShort());

				break;

			case LOAD_FONT:
				{
					const int id = file->loadShort() % FONTS;
					std::unique_ptr<char[]> name(file->loadTerminatedString());

					if (!fonts[id]) {

						if (!strcmp(name.get(), "FONTBIG")) fonts[id] = fontbig;
						else if (!strcmp(name.get(), "FONTINY")) fonts[id] = fontiny;
						else if (!strcmp(name.get(), "FONTMN1")) fonts[id] = fontmn1;
						else if (!strcmp(name.get(), "FONTMN2")) fonts[id] = fontmn2;
						else fonts[id] = font2;

					}

					font = fonts[id];
				}

				break;

			case SELECT_FONT:

				font = fonts[file->loadShort() % FONTS];

				break;

			case TEXT:
			case TEXT_NUMBERS:

				drawText(command == TEXT_NUMBERS);

				break;

			case TEXT_WINDOW:

				textX = windowLeft = file->loadShort();
				textY = windowTop = file->loadShort();
				windowRight = file->loadShort();
				windowBottom = file->loadShort();

				break;

			case TEXT_POSITION:

				textX = static_cast<short int>(file->loadShort());
				textY = static_cast<short int>(file->loadShort());

				break;

			case TEXT_ALIGN:

				textAlign = file->loadChar();

				break;

			case TEXT_COLOUR:

				textColour = file->loadShort() & 255;

				break;

			case TEXT_SHADOW:
				{
					const bool shadow = file->loadChar();
					const int colour = file->loadChar();

					shadowColour = shadow? colour: -1;
				}

				break;

			case LINE_SPACING:

				lineSpacing = static_cast<short int>(file->loadShort());

				break;

			case MUSIC:
				{
					std::unique_ptr<char[]> name(file->loadTerminatedString());

					playMusic(name.get());
				}

				break;

			case STOP_MUSIC:

				musicStops = true;

				break;

			case TRANSITION:

				transition = file->loadChar();

				break;

			case SHOW:

				if (reveal() == E_QUIT) return E_QUIT;

				break;

			case TIMEOUT:

				timeout = file->loadChar();
				timeoutStart = SDL_GetTicks();
				keysTurnPages = file->loadChar();

				break;

			case QUESTION:

				question = true;

				break;

			case LAST_PAGE:

				lastPage = true;

				break;

			case HOLD: // Has no effect

				break;

			case END:

				return reveal();

			default: // The original has some more, but no scene uses them

				LOG_WARN("Scene: Unknown command 0x%x", command);

				break;

		}

	}

	return reveal();

}


/**
 * Show a page. Afterwards, anything is drawn to the screen.
 *
 * @return Error code
 */
int JJ1Scene::reveal () {

	if (target != page) return E_NONE;

	target = movie.getPicture();

	video.setPalette(palette);

	if (transition == WIPE) return wipe();

	SDL_BlitSurface(page, nullptr, target, nullptr);
	movie.draw();

	if (transition == CUT) return E_NONE;

	return jj1menu::fade(palette, true, FADE_STEPS);

}


/**
 * Show a page by a growing circle.
 *
 * @return Error code
 */
int JJ1Scene::wipe () {

	unsigned char* const dst = static_cast<unsigned char*>(target->pixels);
	const unsigned char* const src = static_cast<unsigned char*>(page->pixels);

	const auto copy = [&](int x, int y) {

		x += SW / 2;
		y += SH / 2;

		if ((x < 0) || (x >= SW) || (y < 0) || (y >= SH)) return;

		// Two pixels, so that there are no gaps between circles

		for (int offset = (y * SW) + x, end = std::min(offset + 2, SW * SH); offset < end; offset++)
			dst[offset] = src[offset];

	};

	memset(dst, 0, SW * SH);

	for (int radius = 0; radius < 222; radius++) {

		int x = radius;

		for (int y = 0, error = 0; y <= x; y++) {

			for (int side = 0; side < 4; side++) {

				const int signX = (side & 1)? 1: -1;
				const int signY = (side & 2)? 1: -1;

				copy(x * signX, y * signY);
				copy(y * signX, x * signY);

			}

			error += (y * 2) + 1;

			if (error > radius) error -= (x-- * 2) + 2;

		}

		if ((radius % 3 == 2) && (movie.show() == E_QUIT)) return E_QUIT;

	}

	return E_NONE;

}


/**
 * Wait until the player or the time that has passed ends the page.
 *
 * @return Error code, E_RETURN if the scene ends
 */
int JJ1Scene::waitForEnd () {

	while (true) {

		const bool animated = playAnimations();

		if (movie.show() == E_QUIT) return E_QUIT;

		int x, y;

		controls.getCursor(x, y);

		x -= (canvasW - SW) >> 1;
		y -= (canvasH - SH) >> 1;

		const bool clicked = controls.wasCursorReleased();
		const bool leave = controls.release(C_ESCAPE) ||
			(clicked && (x >= 0) && (x < 100) && (y >= SH - 12) && (y < SH));
		bool next = false;

		if (question) {

			if (leave || controls.release(C_NO)) return E_RETURN;

			if (clicked || jj1menu::accept() || controls.release(C_YES) || controls.releaseKey('z'))
				answeredYes = next = true;

		} else {

			if (leave) return E_RETURN;

			if (keysTurnPages) {

				if (controls.release(C_UP) || controls.release(C_LEFT) || controls.releaseKey(SDLK_PAGEUP)) {

					if (currentPage > 1) {

						currentPage--;
						lastPage = false;

						return E_NONE;

					}

				} else if (clicked || jj1menu::accept() || controls.release(C_DOWN) || controls.release(C_RIGHT) ||
					controls.releaseKey(SDLK_PAGEDOWN)) next = true;

			}

			// The original counts BIOS ticks

			if (timeout) next = next || ((SDL_GetTicks() - timeoutStart) * 91 / 5000 > timeout * 18);
			else next = next || (!animated && !keysTurnPages);

		}

		if (next) {

			currentPage++;

			return E_NONE;

		}

	}

}


/**
 * Play the animations of the page.
 *
 * @return Whether or not there are any
 */
bool JJ1Scene::playAnimations () {

	bool active = false;

	for (Animation& animation: animations) {

		if (!animation.active) continue;

		active = true;

		if (movie.getTime() - animation.shown > animation.interval) {

			animation.shown = movie.getTime();
			playAnimation(animation);

		}

	}

	return active;

}


/**
 * Draw an image. There are no transparent pixels.
 *
 * @param image The image
 * @param x X-coordinate
 * @param y Y-coordinate
 */
void JJ1Scene::drawImage (const std::vector<unsigned char>& image, int x, int y) {

	const int width = image[0] | (image[1] << 8);
	const int height = image[2] | (image[3] << 8);

	if (!width || ((width * height) + 4 > static_cast<int>(image.size()))) return;

	SDL_Surface* surface = video.createSurface(image.data() + 4, width, height);
	SDL_Rect dst = {x, y, 0, 0};

	SDL_BlitSurface(surface, nullptr, target, &dst);
	video.destroySurface(surface);

}


/**
 * Draw a line of text, and go to the next line.
 *
 * @param numbers Whether or not the text contains placeholders for numbers
 */
void JJ1Scene::drawText (bool numbers) {

	std::string text;

	for (int length = file->loadChar(); length > 0; length--) {

		const unsigned char glyph = file->loadChar();

		if (numbers && ((glyph == TEXT_PAGES) || (glyph == TEXT_PAGE))) {

			for (char digit: std::to_string((glyph == TEXT_PAGES)? pages: currentPage))
				text += static_cast<char>(digit - '0' + GLYPH_0);

		} else text += static_cast<char>(glyph);

	}

	if (!font) return;

	if (!text.empty()) {

		const unsigned char* const glyphs = reinterpret_cast<const unsigned char*>(text.c_str());
		const int width = font->getSceneStringWidth(glyphs);

		if (textAlign == 1) textX = windowRight - width;
		else if (textAlign == 2) textX = ((windowRight - windowLeft + 1) / 2) - (width / 2);

		if (shadowColour >= 0) {

			font->mapPalette(0, MAX_PALETTE_COLORS, shadowColour, 1);
			font->showSceneString(glyphs, textX - 1, textY + 2, target);

		}

		font->mapPalette(0, MAX_PALETTE_COLORS, textColour, MAX_PALETTE_COLORS);
		font->showSceneString(glyphs, textX, textY, target);
		font->restorePalette();

	}

	textX = windowLeft;
	textY += font->getHeight() + lineSpacing;

}


/**
 * Darken the window.
 *
 * @param brightness Brightness, 256 for no change
 */
void JJ1Scene::darken (int brightness) {

	unsigned char map[MAX_PALETTE_COLORS];

	for (int i = 0; i < MAX_PALETTE_COLORS; i++) {

		const int red = ((palette[i].r >> 2) * brightness) >> 8;
		const int green = ((palette[i].g >> 2) * brightness) >> 8;
		const int blue = ((palette[i].b >> 2) * brightness) >> 8;
		int best = 1000;

		for (int j = 0; j < MAX_PALETTE_COLORS; j++) {

			const int difference = abs((palette[j].r >> 2) - red) + abs((palette[j].g >> 2) - green) +
				abs((palette[j].b >> 2) - blue);

			if (difference < best) {

				best = difference;
				map[i] = j;

			}

		}

	}

	for (int y = windowTop; y <= std::min(windowBottom, SH - 1); y++) {

		unsigned char* const row = static_cast<unsigned char*>(target->pixels) + (y * target->pitch);

		for (int x = windowLeft; x <= std::min(windowRight, SW - 1); x++) row[x] = map[row[x]];

	}

}

