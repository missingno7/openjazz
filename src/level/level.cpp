
/**
 *
 * @file level.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created level.c
 * - 3rd February 2009: Renamed level.c to level.cpp
 * - 19th July 2009: Created levelframe.cpp from parts of level.cpp
 * - 19th July 2009: Added parts of levelload.cpp to level.cpp
 * - 30th March 2010: Created baselevel.cpp from parts of level.cpp and
 *                  levelframe.cpp
 * - 1st August 2012: Renamed baselevel.cpp to level.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with functionality common to ordinary levels and bonus levels.
 *
 */


#include "level.h"

#include "game/game.h"
#include "io/controls.h"
#include "io/gfx/font.h"
#include "io/gfx/sprite.h"
#include "io/gfx/video.h"
#include "io/sound.h"
#include "player/player.h"
#include "jj1/scene/jj1scene.h"
#include "loop.h"
#include "setup.h"
#include "debug.h"
#include "menu/jj1menu.h"
#include <algorithm>
#include <cstring>

/**
 * Create a new base level
 */
Level::Level (Game* owner) :
	menuOptions{"continue game", "save game", "load game", "music",
		"sound fx", "", "setup options", "quit game", "debug menus"} {

	game = owner;

#if OJ_DEBUG
	nMenuOptions = 9;
#else
	nMenuOptions = 8;
#endif

	// Arbitrary initial value
	smoothfps = 50.0f;
	paletteEffects = NULL;
	paused = false;

	// Set the level stage
	stage = LS_NORMAL;
	sprites = tickOffset = steps = prevTicks = ticks = endTime = items = stats = 0;
	multiplayer = false;
}


/**
 * Destroy base level
 */
Level::~Level () {

	stopMusic();

	if (paletteEffects) delete paletteEffects;

}


/**
 * Set the players' initial values.
 *
 * @param levelType The type of level for which to create a level player
 * @param anims New level player animations
 * @param flippedAnims New level player flipped animations
 * @param checkpoint Whether or not a checkpoint is in use
 * @param x The level players' new grid x-coordinate
 * @param y The level players' new grid y-coordinate
 */
void Level::createLevelPlayers (LevelType levelType, Anim** anims,
	Anim** flippedAnims, bool checkpoint, unsigned char x, unsigned char y) {

	int count;

	if (!checkpoint) game->setCheckpoint(x, y);

	for (count = 0; count < nPlayers; count++) {

		players[count].createLevelPlayer(levelType, anims, flippedAnims, x, y);
		game->resetPlayer(players + count);

	}

}


/**
 * Play a cutscene.
 *
 * @param file File name of the cutscene to be played
 *
 * @return Error code
 */
int Level::playScene (const char* file) {

	JJ1Scene* scene;
	int ret;

	delete paletteEffects;
	paletteEffects = NULL;

	try {

		scene = new JJ1Scene(file);

	} catch (int e) {

		return e;

	}

	ret = scene->play();

	delete scene;

	return ret;

}


/**
 * Perform timing calculations.
 */
void Level::timeCalcs () {

	// Calculate smoothed fps
	smoothfps = smoothfps + 1.0f -
		(smoothfps * ((float)(ticks - prevTicks)) / 1000.0f);
	/* This equation is a simplified version of
	(fps * c) + (smoothfps * (1 - c))
	where c = (1 / fps)
	and fps = 1000 / (ticks - prevTicks)
	In other words, the response of smoothFPS to changes in FPS decreases as the
	framerate increases
	The following version is for c = (1 / smoothfps)
	*/
	// smoothfps = (fps / smoothfps) + smoothfps - 1;

	// Ignore outlandish values
	if (smoothfps > 9999.0f) smoothfps = 9999.0f;
	if (smoothfps < 1.0f) smoothfps = 1.0f;


	// Track number of ticks of gameplay since the level started

	if (paused) {

		tickOffset = globalTicks - ticks;

	} else if (globalTicks - tickOffset > ticks + 100) {

		prevTicks = ticks;
		ticks += 100;

		tickOffset = globalTicks - ticks;

	} else {

		prevTicks = ticks;
		ticks = globalTicks - tickOffset;

	}

}


/**
 * Calculate the amount of time since the last completed step.
 *
 * @return Time since last step
 */
int Level::getTimeChange () {

	return paused? 0: ticks - ((steps * (setup.slowMotion? 100: 50)) / 3);

}


/**
 * Display menu (if visible) and statistics.
 *
 * @param bg Palette index of the box(es)
 * @param menu Whether or not the level menu should be displayed
 * @param option Selected menu uption
 * @param textPalIndex The first palette index for unseleceted text
 * @param selectedTextPalIndex The first palette index for selected text
 * @param textPalSpan The number of palette indices for text
 */
void Level::drawOverlay (unsigned char bg, bool menu, int option,
	unsigned char textPalIndex, unsigned char selectedTextPalIndex,
	int textPalSpan) {

	int count, width, y;

	// Draw graphics statistics

	if (stats & S_SCREEN) {
		if (video.getScaleFactor() > MIN_SCALE)
			video.drawRect(canvasW - 84, 11, 80, 37, bg);
		else
			video.drawRect(canvasW - 84, 11, 80, 25, bg);

		panelBigFont->showNumber(video.getWidth(), canvasW - 52, 14);
		panelBigFont->showString("x", canvasW - 48, 14);
		panelBigFont->showNumber(video.getHeight(), canvasW - 12, 14);
		panelBigFont->showString("fps", canvasW - 76, 26);
		panelBigFont->showNumber((int)smoothfps, canvasW - 12, 26);

		if (video.getScaleFactor() > MIN_SCALE) {
			panelBigFont->showNumber(canvasW, canvasW - 52, 38);
			panelBigFont->showString("x", canvasW - 48, 39);
			panelBigFont->showNumber(canvasH, canvasW - 12, 38);
		}
	}

	// Draw player list

	if (stats & S_PLAYERS) {

		width = 39;

		for (count = 0; count < nPlayers; count++)
			if (panelBigFont->getStringWidth(players[count].getName()) > width)
				width = panelBigFont->getStringWidth(players[count].getName());

		video.drawRect((canvasW >> 1) - 48, 11, width + 57, (nPlayers * 12) + 1, bg);

		for (count = 0; count < nPlayers; count++) {

			panelBigFont->showNumber(count + 1,
				(canvasW >> 1) - 24, 14 + (count * 12));
			panelBigFont->showString(players[count].getName(),
				(canvasW >> 1) - 16, 14 + (count * 12));
			panelBigFont->showNumber(players[count].teamScore,
				(canvasW >> 1) + width + 1, 14 + (count * 12));

		}

	}


	if (!menu) return;

	// Draw the menu

	const int left = (canvasW - SW) >> 1;
	const int top = (canvasH - SH) >> 1;

	auto drawBox = [&] (int x1, int y1, int x2, int y2) {

		const int light = textPalIndex + (textPalSpan / 8);

		video.drawRect(left + x1, top + y1, x2 - x1 + 1, y2 - y1 + 1, bg);
		jj1menu::bevel(x1, y1, x2 - x1 + 1, y2 - y1 + 1, light, textPalIndex);
		jj1menu::bevel(x1 + 4, y1 + 21, x2 - x1 - 7, y2 - y1 - 24, textPalIndex, light);

	};

	auto drawText = [&] (const char* text, int x, int y, bool selected, bool capitals = true) {

		fontmn2->mapPalette(240, 8, selected? selectedTextPalIndex: textPalIndex, textPalSpan);

		const int end = jj1menu::glyphs(text, x, y, capitals);

		fontmn2->restorePalette();

		return end;

	};

	if (menuPage != GAME_MENU) {

		drawBox(40, 40, 280, 140);
		drawText((menuPage == LOAD_SLOTS)? "load game": "save game", 50, 41, false, false);

		for (count = 0; count < SAVE_SLOT_COUNT; count++) {

			y = 65 + (count * 12);

			if ((menuPage == SAVE_TITLE) && (count == selectedSlot)) {

				// A ring that grows indicates where the next character will be

				const int end = drawText(saveTitle.c_str(), 60, y, true);
				const int size = (SDL_GetTicks() / 33) % 5;

				jj1menu::bevel(end + 4 - size, y + 5 - size, (size * 2) + 1, (size * 2) + 2, textPalIndex, textPalIndex);

			} else drawText(saves[count].getName(), 60, y, count == selectedSlot);

		}

		drawText("quit back to game", 50, 118, selectedSlot == SAVE_SLOT_COUNT);

		return;

	}

	drawBox(20, 20, 168, 50 + (nMenuOptions * 12));
	drawText("esc pressed", 30, 21, false, false);

	for (count = 0; count < nMenuOptions; count++) {

		y = 45 + (count * 12);

		// Gray out what is impossible in multiplayer

		if (multiplayer && ((count == 1) || (count == 2) || (count == 5) || (count == 6)))
			video.drawRect(left + 28, top + y - 1, 114, 12, textPalIndex);

		if (count == 5) drawText(setup.slowMotion? "slow motion on": "slow motion off", 30, y, count == option);
		else drawText(menuOptions[count], 30, y, count == option);

		if ((count == 3) || (count == 4)) {

			const int volume = (count == 3)? getMusicVolume(): getSoundVolume();

			video.drawRect(left + 128, top + y + 1, 32, 9, textPalIndex);
			video.drawRect(left + 128, top + y + 1, volume * 32 / MAX_VOLUME, 9, selectedTextPalIndex);

		}

	}

}


/**
 * Process in-game menu selection.
 *
 * @param menu Whether or not the level menu should be displayed
 * @param option Chosen menu option
 *
 * @return Error code
 */
int Level::select (bool& menu, int option) {

	playConfirmSound();

	switch (option) {

		case 0: // Continue

			menu = false;

			break;

		case 1: // Save
		case 2: // Load

			if (!multiplayer && (game->getLevelType() == LT_JJ1)) openSlots(option == 1);
			else playSound(SE::OW);

			break;

		case 3: // Music

			toggleMusic();

			break;

		case 4: // Sound effects

			if (getSoundVolume()) {

				savedSoundVolume = getSoundVolume();
				setSoundVolume(0);

			} else setSoundVolume(savedSoundVolume);

			break;

		case 5: // Slow motion

			if (!multiplayer) toggleSlowMotion();

			break;

		case 6: // Setup

			if (!multiplayer) {

				const bool wasSlow = setup.slowMotion;

				if (setupMenu.run() == E_QUIT) return E_QUIT;

				if (wasSlow && !setup.slowMotion) steps <<= 1;
				else if (!wasSlow && setup.slowMotion) steps >>= 1;

				// Restore level palette
				video.setPalette(palette);

			}

			break;

		case 7: // Quit game

			return E_RETURN;

#if OJ_DEBUG
		case 8: // Debug menus

			if (debugMenu.run(-1) == E_QUIT) return E_QUIT;

			// Restore level palette
			video.setPalette(palette);

			break;
#endif

	}

	return E_NONE;

}


/**
 * Turn slow motion on or off.
 */
void Level::toggleSlowMotion () {

	setup.slowMotion = !setup.slowMotion;

	if (setup.slowMotion) steps >>= 1;
	else steps <<= 1;

}


/**
 * Change a volume in the original's steps, of which there are more than OpenJazz can tell apart.
 *
 * @param music Whether to change the volume of music or sound effects
 * @param change Number of steps
 */
void Level::adjustVolume (bool music, int change) {

	constexpr int UNITS = 240;

	int& units = music? musicUnits: soundUnits;
	const int volume = music? getMusicVolume(): getSoundVolume();

	// It may have been changed by other means
	if ((units < 0) || (((units * MAX_VOLUME) + (UNITS / 2)) / UNITS != volume))
		units = ((volume * UNITS) + (MAX_VOLUME / 2)) / MAX_VOLUME;

	units = std::max(0, std::min(UNITS, units + (change * 4)));

	const int newVolume = ((units * MAX_VOLUME) + (UNITS / 2)) / UNITS;

	if (music) setMusicVolume(newVolume);
	else setSoundVolume(newVolume);

}


/**
 * Turn music on or off.
 */
void Level::toggleMusic () {

	if (getMusicVolume()) {

		savedMusicVolume = getMusicVolume();
		setMusicVolume(0);

	} else setMusicVolume(savedMusicVolume);

}


/**
 * Show the saved games.
 *
 * @param saving Whether a game is to be saved or loaded
 */
void Level::openSlots (bool saving) {

	menuPage = saving? SAVE_SLOTS: LOAD_SLOTS;
	selectedSlot = 0;

	for (int i = 0; i < SAVE_SLOT_COUNT; i++) saves[i].load(i);

}


/**
 * Process input for the menu. The level may go on in the meantime.
 *
 * @param menu Whether or not the level menu should be displayed
 * @param option Selected menu option
 *
 * @return Error code
 */
int Level::menuInput (bool& menu, int& option) {

	if (controls.release(C_ESCAPE)) {

		if (menuPage == SAVE_TITLE) menuPage = SAVE_SLOTS;
		else menu = false;

		return E_NONE;

	}

	if (menuPage == SAVE_TITLE) {

		for (int key = ' '; key <= 'z'; key++) {

			const bool letter = (key >= 'a') && (key <= 'z');

			if (!letter && (key != ' ') && ((key < '0') || (key > '9'))) continue;

			if (controls.releaseKey(key) && (saveTitle.size() < 16)) saveTitle += letter? key - 'a' + 'A': key;

		}

		if (controls.releaseKey(SDLK_BACKSPACE) && !saveTitle.empty()) saveTitle.pop_back();

		if (controls.release(C_ENTER)) {

			if (game->getSave(saveTitle.c_str()).save(selectedSlot)) {

				playSound(SE::WAIT);
				menu = false;

			} else playSound(SE::OW);

		}

		return E_NONE;

	}

	const bool slots = (menuPage != GAME_MENU);
	const int count = slots? SAVE_SLOT_COUNT + 1: nMenuOptions;
	int& item = slots? selectedSlot: option;
	const int oldItem = item;
	bool selected = jj1menu::accept();
	int x, y;

	if (controls.release(C_UP)) item = (item + count - 1) % count;
	if (controls.release(C_DOWN)) item = (item + 1) % count;

	if (item != oldItem) playSound(SE::CUSTOM_27);

	if (controls.getCursor(x, y)) {

		x -= (canvasW - SW) >> 1;
		y -= (canvasH - SH) >> 1;

		if ((x >= 30) && (x < (slots? 280: 168)) && (y >= (slots? 65: 45))) {

			const int row = (y - (slots? 65: 45)) / 12;

			if (row < count) {

				item = row;
				selected |= controls.wasCursorReleased();

			}

		} else if (controls.wasCursorReleased()) menu = false;

	}

	if (slots) {

		if (!selected) return E_NONE;

		if (selectedSlot == SAVE_SLOT_COUNT) {

			menu = false;

		} else if (menuPage == SAVE_SLOTS) {

			saveTitle = saves[selectedSlot].valid? saves[selectedSlot].name: "";

			while (!saveTitle.empty() && (saveTitle.back() == ' ')) saveTitle.pop_back();

			menuPage = SAVE_TITLE;

		} else if (Game::canLoad(saves[selectedSlot])) return E_LOAD0 + selectedSlot;
		else playSound(SE::OW);

		return E_NONE;

	}

	const int change = controls.release(C_RIGHT) - controls.release(C_LEFT);

	if (change) {

		if (option == 3) adjustVolume(true, change * 2);
		if (option == 4) adjustVolume(false, change * 2);
		if ((option == 5) && !multiplayer) toggleSlowMotion();

	}

	return selected? select(menu, option): E_NONE;

}


/**
 * Process iteration.
 *
 * @param menu Whether or not the level menu should be displayed
 * @param option Selected menu uption
 * @param message Whether or not the "paused" message is being displayed
 *
 * @return Error code
 */
int Level::loop (bool& menu, int& option, bool& message) {

	// Networking

	if (multiplayer) {

		const int ret = game->step(ticks);

		if (ret < 0) return ret;

	}


	// Main loop
	if (::loop(NORMAL_LOOP, paletteEffects, paused) == E_QUIT) return E_QUIT;


	if (menu) {

		// Deal with menu controls

		const int ret = menuInput(menu, option);

		if (ret < 0) return ret;

	} else {

		if (controls.release(C_ESCAPE) || controls.wasCursorReleased()) {

			menu = true;
			menuPage = GAME_MENU;
			option = 0;

		}

		if (controls.release(C_PAUSE)) message = !message;

		if (!multiplayer && (game->getLevelType() == LT_JJ1)) {

			const bool save = controls.releaseHotkey(SDLK_F6) || controls.releaseHotkey('s');
			const bool load = controls.releaseHotkey(SDLK_F5) || controls.releaseHotkey('l');

			if (save || load) {

				menu = true;
				openSlots(save);

			}

		}

	}

	// What is typed as the title of a saved game doesn't count

	if (!menu || (menuPage != SAVE_TITLE)) {

		if (controls.releaseHotkey('-')) adjustVolume(true, -1);
		if (controls.releaseHotkey('=')) adjustVolume(true, 1);
		if (controls.releaseHotkey('[')) adjustVolume(false, -1);
		if (controls.releaseHotkey(']')) adjustVolume(false, 1);
		if (controls.releaseHotkey('m')) toggleMusic();
		if (!multiplayer && controls.releaseHotkey('t')) toggleSlowMotion();

	}

	if (controls.release(C_STATS)) {

		if (!multiplayer) stats ^= S_SCREEN;
		else stats = (stats + 1) & 3;

	}

	if (!multiplayer) paused = message || menu;

	timeCalcs();

	return E_NONE;

}


/**
 * Add extra time.
 *
 * @param seconds Number of seconds to add
 */
void Level::addTimer (int seconds) {

	if (stage != LS_NORMAL) return;

	endTime += seconds * 1000;

	if (endTime >= ticks + (10 * 60 * 1000))
		endTime = ticks + (10 * 60 * 1000) - 1;

	if (multiplayer) {

		unsigned char buffer[MTL_L_PROP];
		buffer[0] = MTL_L_PROP;
		buffer[1] = MT_L_PROP;
		buffer[2] = 2; // add timer
		buffer[3] = seconds;
		buffer[4] = 0; // not used

		game->send(buffer);

	}

}


/**
 * Set the level stage.
 *
 * @param newStage New level stage
 */
void Level::setStage (LevelStage newStage) {

	if (stage == newStage) return;

	stage = newStage;

	if (multiplayer) {

		unsigned char buffer[MTL_L_STAGE];
		buffer[0] = MTL_L_STAGE;
		buffer[1] = MT_L_STAGE;
		buffer[2] = stage;
		game->send(buffer);

	}

}


/**
 * Determine the current level stage.
 *
 * @return The current level stage.
 */
LevelStage Level::getStage () {

	return stage;

}
