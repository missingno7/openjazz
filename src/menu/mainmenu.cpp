
/**
 *
 * @file mainmenu.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd of August 2005: Created menu.c
 * - 3rd of February 2009: Renamed menu.c to menu.cpp
 * - 19th July 2009: Created menumain.cpp from parts of menu.cpp
 * - 26th July 2009: Renamed menumain.cpp to mainmenu.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the running of the main menu and its generic sub-menus.
 *
 */


#include "menu.h"
#include "jj1menu.h"

#include "game/game.h"
#include "io/controls.h"
#include "io/gfx/video.h"
#include "io/gfx/font.h"
#include "io/sound.h"
#include "jj1/scene/jj1scene.h"
#include "loop.h"
#include "util.h"
#include "io/log.h"
#include "logo.h"
#include "version.h"

#include <miniz.h>
#include <time.h>


/**
 * Create the main menu.
 */
MainMenu::MainMenu () : background(nullptr), highlight(nullptr), logo(nullptr), gameMenu(nullptr) {

	jj1menu::SurfacePtr logoOwner;
	std::unique_ptr<unsigned char[]> pixels(new unsigned char[oj_logo.size]);
	const size_t size = tinfl_decompress_mem_to_mem(pixels.get(), oj_logo.size, oj_logo.data,
		oj_logo.compressed_size, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF | TINFL_FLAG_PARSE_ZLIB_HEADER);
	if (size == oj_logo.size) {
		logoOwner.reset(video.createSurface(pixels.get(), oj_logo.width, oj_logo.height));
		video.enableColorKey(logoOwner.get(), 28);
	} else LOG_WARN("Could not uncompress logo (expected: %d, actual: %llu).", oj_logo.size, static_cast<unsigned long long>(size));

	const time_t now = time(nullptr);
	const tm* date = localtime(&now);
	bool holiday = date && (date->tm_mon >= 10 || (date->tm_mon == 0 && date->tm_mday < 15));
	File file("MENU.000", PATH_TYPE_GAME);
	// Only version 1.3 celebrates
	const bool hasHolidayPicture = file.getSize() > 200000;
	holiday = holiday && hasHolidayPicture;
	plasma.reset(holiday);
	if (holiday) {
		file.skipRLE(); file.skipRLE(); file.skipRLE();
	}
	file.loadPalette(palette);
	jj1menu::SurfacePtr pictureOwner(file.loadSurface(SW, SH));
	jj1menu::SurfacePtr highlightOwner(file.loadSurface(SW, SH));
	if (hasHolidayPicture && !holiday) {
		file.skipRLE(); file.skipRLE(); file.skipRLE();
	}
	video.enableColorKey(pictureOwner.get(), 0);
	video.enableColorKey(highlightOwner.get(), 0);
	std::unique_ptr<GameMenu> newGameMenu(new GameMenu(&file, palette, pictureOwner.get(), plasma));
	background = pictureOwner.release();
	highlight = highlightOwner.release();
	logo = logoOwner.release();
	gameMenu = newGameMenu.release();
}


/**
 * Delete the main menu.
 */
MainMenu::~MainMenu () {

	// Video retains its palette pointer beyond the menu object.
	video.setPalette(menuPalette);

	video.destroySurface(background);
	video.destroySurface(highlight);
	video.destroySurface(logo);

	delete gameMenu;

}


/**
 * Process a main menu selection.
 *
 * @param option Chosen menu option
 *
 * @return Error code
 */
int MainMenu::select (int option) {

	playConfirmSound();
	int result = E_NONE;
	switch (option) {
		case 0: result = gameMenu->newGame(); break;
		case 1: result = gameMenu->loadGame(); break;
		case 2:
		case 4:
			try {
				JJ1Scene scene(option == 2? "INSTRUCT.0SC": "ORDER.0SC");
				result = scene.play();
			} catch (int) {
				result = message("COULD NOT LOAD SCENE");
			}
			break;
		case 3: {
			SetupMenu setupMenu;
			result = setupMenu.run();
			break;
		}
		case 5: return E_RETURN;
	}
	video.setPalette(palette);
	return result == E_QUIT? E_QUIT: E_NONE;
}


/**
 * Run the main menu.
 *
 * @return Error code
 */
int MainMenu::run () {

	const SDL_Rect options[6] = {
		{92, 35, 136, 22}, {90, 58, 142, 22}, {88, 83, 144, 22},
		{84, 109, 152, 23}, {82, 137, 156, 26}, {78, 166, 166, 29}};
	int option = 0, previous = -1, attract = 0;
	unsigned int idleTime = globalTicks + T_DEMO;
	std::string unusedName;
	video.setPalette(palette);
	playMusic("MENUSNG.PSM");
	jj1menu::prepareSounds();
	video.clearScreen(0);
	bool redraw = true, fadeIn = true;
	bool fullscreen = video.isFullscreen();
	// The snow settles on these
	jj1menu::SurfacePtr picture, normal, highlighted;
	auto copy = [](SDL_Surface* source) {
		jj1menu::SurfacePtr target(video.createSurface(nullptr, SW, SH));
		SDL_BlitSurface(source, nullptr, target.get(), nullptr);
		return target;
	};

	while (true) {
		if (fullscreen != video.isFullscreen()) {
			// The canvas is new
			fullscreen = video.isFullscreen();
			redraw = true;
		}
		const int ox = (canvasW - SW) / 2, oy = (canvasH - SH) / 2;
		SDL_Rect dst = {ox, oy, SW, SH};
		if (redraw) {
			plasma.hideSnow();
			normal = copy(background);
			highlighted = copy(highlight);
			picture = copy(normal.get());
			SDL_Rect highlightDst = options[option];
			SDL_BlitSurface(highlighted.get(), &options[option], picture.get(), &highlightDst);
			SDL_BlitSurface(picture.get(), nullptr, canvas, &dst);
			previous = option;
			redraw = false;
		} else if (previous != option) {
			plasma.hideSnow();
			SDL_Rect oldDst = options[previous];
			SDL_BlitSurface(normal.get(), &options[previous], picture.get(), &oldDst);
			SDL_Rect newDst = options[option];
			SDL_BlitSurface(highlighted.get(), &options[option], picture.get(), &newDst);
			oldDst.x += ox; oldDst.y += oy;
			newDst.x += ox; newDst.y += oy;
			SDL_BlitSurface(picture.get(), &options[previous], canvas, &oldDst);
			SDL_BlitSurface(picture.get(), &options[option], canvas, &newDst);
			previous = option;
		}
		plasma.draw(picture.get(), normal.get(), highlighted.get());
		// Branding belongs in the extra canvas, outside the 320 x 200 picture.
		if (canvasW >= SW + 2 * static_cast<int>(oj_logo.width) && logo) {
			SDL_Rect logoDst = {0, canvasH - static_cast<int>(oj_logo.height), 0, 0};
			SDL_BlitSurface(logo, nullptr, canvas, &logoDst);
		}
		if (canvasH >= SH + 20) {
			panelBigFont->showString(oj_version, canvasW - 8, canvasH - 2, alignX::Right, alignY::Bottom);
		}
		if (fadeIn) {
			if (jj1menu::fade(palette, true, 31) == E_QUIT) return E_QUIT;
			fadeIn = false;
		}
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		if (controls.hasInput()) idleTime = globalTicks + T_DEMO;
		if (controls.release(C_ESCAPE)) {
			playConfirmSound();
			return jj1menu::fade(palette, false, 31) == E_QUIT? E_QUIT: E_RETURN;
		}
		const int oldOption = option;
		if (controls.release(C_UP) || controls.release(C_LEFT)) option = (option + 5) % 6;
		if (controls.release(C_DOWN) || controls.release(C_RIGHT)) option = (option + 1) % 6;
		if (controls.releaseKey(SDLK_HOME)) option = 0;
		if (controls.releaseKey(SDLK_END)) option = 5;
		bool selected = jj1menu::accept();
		int x, y;
		if (controls.getCursor(x, y)) {
			idleTime = globalTicks + T_DEMO;
			x -= ox; y -= oy;
			for (int i = 0; i < 6; i++) {
				if (x >= options[i].x && x < options[i].x + options[i].w &&
					y >= options[i].y && y < options[i].y + options[i].h) {
					option = i;
					selected |= controls.wasCursorReleased();
					break;
				}
			}
		}
		if (option != oldOption) { playSound(SE::JUMPA); idleTime = globalTicks + T_DEMO; }
		if (selected) {
			if (jj1menu::fade(palette, false, 15) == E_QUIT) return E_QUIT;
			const int ret = select(option);
			if (ret < 0) return ret;
			redraw = fadeIn = true;
			idleTime = globalTicks + T_DEMO;
		}
		if (globalTicks >= idleTime) {
			if (attract == 1 || attract == 3) {
				const int ret = jj1menu::highScores(plasma, unusedName);
				if (ret == E_QUIT) return E_QUIT;
			}
			try {
				if (attract == 4) {
					if (jj1menu::fade(palette, false, 15) == E_QUIT) return E_QUIT;
					JJ1Scene scene("STARTUP.0SC");
					if (scene.play() == E_QUIT) return E_QUIT;
				} else {
					char fileName[] = "MACRO.1";
					fileName[6] += attract;
					if (File::exists(fileName, PATH_TYPE_GAME)) {
						LocalGame game("", difficultyType::Normal);
						if (game.playLevel(fileName) == E_QUIT) return E_QUIT;
					}
				}
			} catch (int) {
				// Missing attract files do not affect later sessions.
			}
			attract = (attract + 1) % 5;

			// What has ended the attraction is not meant for the menu
			controls.loop();
			for (int i = 0; i < CONTROLS; i++) controls.release(i);

			video.setPalette(palette);
			playMusic("MENUSNG.PSM");
			redraw = true;
			idleTime = globalTicks + T_DEMO;
		}
		SDL_Delay(1000 / 70);
	}
}


/**
 * Skip the main menu. Directly loads game
 *
 * @return Error code
 */
int MainMenu::skip (int levelNum, int worldNum) {

	if (gameMenu->loadGame(levelNum, worldNum) == E_QUIT) return E_QUIT;

	return E_RETURN;

}
