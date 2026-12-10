
/**
 *
 * @file filemenu.cpp
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the running of the menu used to load a game.
 *
 */

#include "menu.h"
#include "game/game.h"
#include "jj1menu.h"

#include "io/controls.h"
#include "io/gfx/font.h"
#include "io/gfx/video.h"
#include "io/sound.h"
#include "jj1/save/jj1save.h"
#include "loop.h"
#include "util.h"
#include <memory>

/**
 * Let the player choose a saved game.
 *
 * @return Its number, 4 for a custom level, or an error code
 */
int FileMenu::run () {

	int x, y;
	int chosen = 0;
	JJ1Save save[4];
	constexpr int options = 5;

	// load save games

	for (int i = 0; i < 4; i++)
		save[i].load(i);

	const char *loadGameOptions[5] = { save[0].getName(), save[1].getName(),
		save[2].getName(), save[3].getName(), "custom"};

	auto fileChosen = [&]() -> bool {
		if (chosen < 4) {
			if(!Game::canLoad(save[chosen])) {
				playSound(SE::WAIT);

				return false;
			}
		}

		playConfirmSound();
		return true;
	};

	video.setPalette(menuPalette);

	while (true) {

		if (loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

		if (controls.release(C_ESCAPE)) return E_RETURN;

		if (controls.release(C_UP)) chosen = (chosen + options - 1) % options;

		if (controls.release(C_DOWN)) chosen = (chosen + 1) % options;
		if (controls.releaseKey(SDLK_HOME)) chosen = 0;
		if (controls.releaseKey(SDLK_END)) chosen = options - 1;

		if (jj1menu::accept()) {
			if(fileChosen())
				return chosen;
		}

		if (controls.getCursor(x, y)) {

			if ((x < 100) && (y >= canvasH - 12) && controls.wasCursorReleased()) return E_RETURN;

			x -= canvasW >> 2;
			y -= (canvasH >> 1) - (options << 3);

			if ((x >= 0) && (x < 256) && (y >= 0) && (y < (options << 4))) {

				chosen = y >> 4;

				if (controls.wasCursorReleased()) {
					if(fileChosen())
						return chosen;
				}
			}

		}

		SDL_Delay(T_MENU_FRAME);

		video.clearScreen(0);

		fontmn2->showString("LOAD GAME", canvasW >> 1, (canvasH >> 1) - (options << 3) - 32, alignX::Center);

		for (int i = 0; i < options; i++) {

			if (i == chosen) fontmn2->mapPalette(240, 8, 114, 16);

			fontmn2->showString(loadGameOptions[i], (canvasW >> 1) - 80,
				(canvasH >> 1) + (i << 4) - (options << 3));

			if (i == chosen) fontmn2->restorePalette();

		}

		showEscString();
	}

	return E_NONE;
}
