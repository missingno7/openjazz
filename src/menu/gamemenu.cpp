
/**
 *
 * @file gamemenu.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd of August 2005: Created menu.c
 * - 3rd of February 2009: Renamed menu.c to menu.cpp
 * - 18th July 2009: Created menugame.cpp from parts of menu.cpp
 * - 26th July 2009: Renamed menugame.cpp to gamemenu.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the running of the menus used to create a new game.
 *
 */


#include "menu.h"
#include "jj1menu.h"
#include "jj1/sim/jj1sim.h"
#include <vector>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "game/game.h"
#include "game/gamemode.h"
#include "io/controls.h"
#include "io/gfx/font.h"
#include "io/gfx/video.h"
#include "io/sound.h"
#include "jj1/save/jj1save.h"
#include "jj1/jj1episodeutils.h"
#include "loop.h"
#include "util.h"
#include "io/log.h"
#include <memory>

/**
 * Create the game menu.
 *
 * @param file File containing menu graphics
 * @param mainPalette The main menu's colours
 * @param mainPicture The main menu's picture
 * @param plasma Animated background
 */
GameMenu::GameMenu (File *file, const SDL_Color* mainPalette, SDL_Surface* mainPicture, Plasma& plasma): plasma(plasma) {

	difficulty = difficultyType::Normal;
	randomSeed = static_cast<unsigned int>(std::time(nullptr));
	mainScreen = mainPicture;
	std::copy(mainPalette, mainPalette + 256, scorePalette);

	// Load the difficulty graphics
	file->loadPalette(menuPalette);
	std::copy(mainPalette, mainPalette + 16, menuPalette);
	std::copy(mainPalette + 240, mainPalette + 256, menuPalette + 240);
	jj1menu::SurfacePtr difficultyOwner(file->loadSurface(SW, SH));
	video.enableColorKey(difficultyOwner.get(), 0);

	// Load the episode pictures (max. 10 episodes + bonus level)

	// Load their palette
	file->loadPalette(palette);
	std::copy(mainPalette, mainPalette + 16, palette);
	std::copy(mainPalette + 240, mainPalette + 256, palette + 240);

	// Generate a greyscale mapping
	for (int i = 0; i < MAX_PALETTE_COLORS; i++) {

		int col = ((palette[i].r >> 2) * 30 + (palette[i].g >> 2) * 59 + (palette[i].b >> 2) * 11) / 100;

		if (col > 79) col = 79;

		greyPalette[i] = palette[i];
		greyPalette[i].r = greyPalette[i].g = greyPalette[i].b = col << 2;

	}

	episodes = MAX_EPISODES;
	std::array<jj1menu::SurfacePtr, MAX_EPISODES> pictureOwners;

	for (int i = 0; i < MAX_EPISODES; i++) {

		pictureOwners[i].reset(file->loadSurface(134, 110));

		if (file->tell() >= file->getSize()) {

			episodes = ++i;

			for (; i < MAX_EPISODES; i++) {

				unsigned char pixel = 0;
				pictureOwners[i].reset(video.createSurface(&pixel, 1, 1));

			}

		}

	}

	fileMenu = new FileMenu();
	difficultyScreen = difficultyOwner.release();
	for (int i = 0; i < MAX_EPISODES; i++) episodeScreens[i] = pictureOwners[i].release();

}


/**
 * Delete the game menu.
 */
GameMenu::~GameMenu () {

	for (int i = 0; i < MAX_EPISODES; i++)
		video.destroySurface(episodeScreens[i]);

	video.destroySurface(difficultyScreen);

	delete fileMenu;

}


/**
 * Create and play a new game.
 *
 * @param mode Game mode
 * @param firstLevel First level's file name
 *
 * @return Error code
 */
int GameMenu::playNewGame (GameModeType mode, char* firstLevel) {
	playConfirmSound();
	try {
		std::unique_ptr<Game> game;
		if (mode == M_SINGLE) game.reset(new LocalGame(firstLevel, difficulty));
		else game.reset(new ServerGame(mode, firstLevel, difficulty));
		return runGame(std::move(game));
	} catch (int) {
		return message("COULD NOT START GAME");
	}
}


/// A load replaces the whole game, so no player state leaks across sessions.
int GameMenu::runGame (std::unique_ptr<Game> game) {

	while (true) {
		int ret = game->play();
		const int episode = game->getEpisode();
		const bool enterScore = game->getMode()->getMode() == M_SINGLE && episode < 10 && game->getLevelType() == LT_JJ1 && ret >= 0;
		const int score = enterScore? static_cast<int32_t>(static_cast<uint32_t>(game->getSim().score) * 10u): 0;
		game.reset();
		video.setPalette(menuPalette);
		if (ret == E_QUIT) return E_QUIT;
		playMusic("MENUSNG.PSM");
		jj1menu::prepareSounds();
		if (ret >= E_LOAD0 && ret <= E_LOAD3) {
			JJ1Save save;
			if (!save.load(ret - E_LOAD0) || !Game::canLoad(save)) return message("COULD NOT LOAD GAME");
			game.reset(new LocalGame(save));
			continue;
		}
		if (enterScore) {
			video.setPalette(scorePalette);
			SDL_Rect dst = {(canvasW - SW) / 2, (canvasH - SH) / 2, SW, SH};
			SDL_BlitSurface(mainScreen, nullptr, canvas, &dst);
			ret = jj1menu::highScores(plasma, highScoreName, episode, score);
			if (ret < 0) return ret;
		}
		if (ret == E_FILE) return message("FILE NOT FOUND OR CORRUPTED");
		return E_NONE;
	}
}

int GameMenu::playSavedGame (int slot) {

	JJ1Save save;
	if (!save.load(slot) || !Game::canLoad(save)) return message("COULD NOT LOAD GAME");
	try {
		return runGame(std::unique_ptr<Game>(new LocalGame(save)));
	} catch (int) {
		return message("COULD NOT START GAME");
	}
}

unsigned int GameMenu::randomValue (unsigned int range) {

	randomSeed = randomSeed * 0x08088405u + 1;
	return static_cast<unsigned int>((static_cast<uint64_t>(randomSeed) * range) >> 32);
}

/// Move each portrait pixel along the original 32-frame, 8.8 fixed-point lines.
int GameMenu::transitionDifficulty (SDL_Surface* page, int previous, int next, int mode) {

	struct Pixel { int x, y, colour; };
	struct Line { Pixel from, to; };
	std::vector<Line> lines;
	const auto* pixels = static_cast<const unsigned char*>(difficultyScreen->pixels);
	auto colourAt = [&](int portrait, int x, int y) {
		return pixels[(portrait / 2 * 100 + y) * difficultyScreen->pitch + (portrait & 1) * 160 + 20 + x];
	};
	if (!mode) {
		struct Scan { int column = 0, row = 0; bool repeated = false; };
		Scan a, b;
		auto scan = [&](Scan& cursor, int portrait, int shift) -> Pixel {
			while (true) {
				if (++cursor.column > 127) {
					cursor.column = 0;
					if (++cursor.row >= 99) cursor.repeated = true;
				}
				if (cursor.repeated) cursor.row = portraitRows[(cursor.column + cursor.row) & 127];
				const int x = portraitColumns[(cursor.column + cursor.row + shift) & 127];
				const int colour = colourAt(portrait, x, cursor.row);
				if (colour) return {x, cursor.row, colour};
			}
		};
		do {
			const Pixel from = scan(a, previous, 0), to = scan(b, next, 64);
			lines.push_back({from, to});
		} while (!a.repeated || !b.repeated);
	} else {
		for (int y = 0; y < 99; y++)
			for (int x = 0; x < 128; x++) {
				const int colour = colourAt(previous, x, y);
				if (!colour) continue;
				Pixel target = {64, 50, colour};
				if (mode == 1) {
					if (randomValue(2) == 0) {
						target.x = randomValue(2) == 0? 127: 0;
						target.y = randomValue(100);
					} else {
						target.x = randomValue(128);
						target.y = randomValue(2) * 99;
					}
				}
				lines.push_back({{x, y, colour}, target});
			}
	}
	const int ox = (canvasW - SW) / 2 + 128, oy = (canvasH - SH) / 2 + 70;
	jj1menu::SurfacePtr frame(video.createSurface(nullptr, 128, 100));
	const char* names[] = {"easy", "medium", "hard", "turbo"};
	const auto* background = static_cast<const unsigned char*>(canvas->pixels) + oy * canvas->pitch + ox;
	for (int step = 1; step <= 32; step++) {
		// What is behind the portrait
		SDL_Rect dst = {ox, oy, 112, 98};
		SDL_Rect src = {128, 70, 112, 98};
		plasma.hideSnow();
		SDL_BlitSurface(page, &src, canvas, &dst);
		jj1menu::text(names[next], 100, 105 + next * 14, 8);
		auto* dest = static_cast<unsigned char*>(frame->pixels);
		for (int row = 0; row < 98; row++)
			std::copy_n(background + row * canvas->pitch, 126, dest + (row + 1) * frame->pitch + 2);
		auto interpolate = [&](int from, int to) {
			const int delta = static_cast<int16_t>((to - from) * 256) >> 5;
			return static_cast<uint16_t>(from * 256 + delta * step) >> 8;
		};
		for (const Line& line : lines) {
			const int x = interpolate(line.from.x, line.to.x) & 127;
			const int y = interpolate(line.from.y, line.to.y);
			dest[y * frame->pitch + x] = interpolate(line.from.colour, line.to.colour);
		}
		SDL_Rect inner = {2, 1, 112, 98};
		dst = {ox, oy, 112, 98};
		SDL_BlitSurface(frame.get(), &inner, canvas, &dst);
		plasma.draw(page);
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		SDL_Delay(1000 / 70);
	}
	return E_NONE;
}


int GameMenu::chooseDifficulty () {

	static const char* names[] = {"easy", "medium", "hard", "turbo"};
	for (int i = 0; i < 128; i++) { portraitColumns[i] = i; portraitRows[i] = i % 99; }
	for (int i = 0; i < 256; i++) std::swap(portraitColumns[randomValue(128)], portraitColumns[randomValue(128)]);
	for (int i = 0; i < 256; i++) std::swap(portraitRows[randomValue(128)], portraitRows[randomValue(128)]);
	difficulty = difficultyType::Normal;
	video.setPalette(menuPalette);
	jj1menu::SurfacePtr page; // Without what depends on the choice
	auto draw = [&]() {
		plasma.hideSnow();
		video.clearScreen(0);
		jj1menu::menuBox(80, 60, 242, 180);
		jj1menu::text("select difficulty", 88, 60, 0, false);
		jj1menu::bevel(96, 102, 60, 59, 0xF2, 0xF1);
		for (int i = 0; i < 4; i++) jj1menu::text(names[i], 100, 105 + i * 14);
		page = jj1menu::capture();
		const int choice = +difficulty;
		jj1menu::text(names[choice], 100, 105 + choice * 14, 8);
		SDL_Rect src = {(choice & 1) * 160 + 20, (choice >> 1) * 100, 112, 98};
		SDL_Rect dst = {(canvasW - SW) / 2 + 128, (canvasH - SH) / 2 + 70, 112, 98};
		SDL_BlitSurface(difficultyScreen, &src, canvas, &dst);
	};
	draw();
	plasma.draw(page.get());
	if (jj1menu::fade(menuPalette, true, 31) == E_QUIT) return E_QUIT;
	bool fullscreen = video.isFullscreen();
	while (true) {
		if (fullscreen != video.isFullscreen()) {
			fullscreen = video.isFullscreen();
			draw();
		}
		plasma.draw(page.get());
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		int next = +difficulty;
		if (controls.release(C_UP) || controls.release(C_LEFT)) next = (next + 3) & 3;
		if (controls.release(C_DOWN) || controls.release(C_RIGHT)) next = (next + 1) & 3;
		if (controls.releaseKey(SDLK_HOME)) next = 0;
		if (controls.releaseKey(SDLK_END)) next = 3;
		bool selected = jj1menu::accept();
		int x, y;
		if (controls.getCursor(x, y)) {
			x -= (canvasW - SW) / 2; y -= (canvasH - SH) / 2;
			if (x >= 96 && x < 160 && y >= 105 && y < 161) {
				next = std::min((y - 105) / 14, 3);
				selected |= controls.wasCursorReleased();
			}
		}
		if (next != static_cast<int>(+difficulty)) {
			playSound(SE::JUMPA);
			plasma.hideSnow();
			for (int i = 0; i < 4; i++) jj1menu::text(names[i], 100, 105 + i * 14, i == next? 8: 0);
			if (transitionDifficulty(page.get(), +difficulty, next, 0) == E_QUIT) return E_QUIT;
			difficulty = static_cast<difficultyType>(next);
		}
		const bool back = controls.release(C_ESCAPE);
		if (selected || back) {
			playConfirmSound();
			if (transitionDifficulty(page.get(), +difficulty, +difficulty, back? 1: 2) == E_QUIT) return E_QUIT;
			if (jj1menu::fade(menuPalette, false, 15) == E_QUIT) return E_QUIT;
			return back? E_RETURN: E_NONE;
		}
		SDL_Delay(1000 / 70);
	}
}


/**
 * Run the new game difficulty menu.
 *
 * @param mode Game mode
 * @param firstLevel First level's file name
 *
 * @return Error code
 */
int GameMenu::newGameDifficulty (GameModeType mode, char* firstLevel) {
	const int ret = chooseDifficulty();
	if (ret < 0) return ret == E_QUIT? E_QUIT: E_NONE;
	return playNewGame(mode, firstLevel);
}


/**
 * Run the new game difficulty menu.
 *
 * @param mode Game mode
 * @param levelNum First level's number
 * @param levelNum First level's world number
 *
 * @return Error code
 */
int GameMenu::newGameDifficulty (GameModeType mode, int levelNum, int worldNum) {

	char* firstLevel;
	int ret;

	if (levelNum == -1) firstLevel = createFileName("BONUSMAP", worldNum);
	else firstLevel = createFileName("LEVEL", levelNum, worldNum);

	ret = newGameDifficulty(mode, firstLevel);

	delete[] firstLevel;

	return ret;

}


/**
 * Run the game loading menu.
 *
 * @return Error code
 */
int GameMenu::loadGame () {
	const int slot = fileMenu->run();
	if (slot == E_QUIT) return E_QUIT;
	if (slot < 0) return E_NONE;
	if (slot == 4) return loadGameCustom();
	return playSavedGame(slot);
}


/**
 * Run the custom game loading menu.
 *
 * @return Error code
 */
int GameMenu::loadGameCustom () {

	int option, worldNum, levelNum, x, y;

	worldNum = levelNum = option = 0;

	video.setPalette(menuPalette);

	while (true) {

		if (loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

		if (controls.release(C_ESCAPE)) return E_NONE;

		if (controls.release(C_UP)) option ^= 1;

		if (controls.release(C_DOWN)) option ^= 1;

		if (controls.release(C_LEFT)) {

			if (option) levelNum = ((levelNum + MAX_EPISODES) % MAX_EPISODES) - 1;
			else worldNum = (worldNum + 999) % 1000;

		}

		if (controls.release(C_RIGHT)) {

			if (option) levelNum = ((levelNum + 2) % MAX_EPISODES) - 1;
			else worldNum = (worldNum + 1) % 1000;

		}

		if (controls.release(C_ENTER)) {

			playConfirmSound();

			if (newGameDifficulty(M_SINGLE, levelNum, worldNum) == E_QUIT) return E_QUIT;

			video.setPalette(menuPalette);

		}

		if (controls.getCursor(x, y)) {

			// ESC
			if ((x < 100) && (y >= canvasH - 12) && controls.wasCursorReleased()) return E_NONE;

			if (y < (canvasH >> 1)) option = 0;
			else option = 1;

		}


		SDL_Delay(T_MENU_FRAME);

		video.clearScreen(15);

		if (option == 0) fontmn2->mapPalette(240, 8, 114, 16);
		Point pos = fontmn2->showString("choose world:", canvasW >> 1, canvasH / 3, alignX::Right);
		fontmn2->showNumber(worldNum, pos.x + 36, canvasH / 3);

		if (option == 0) fontmn2->restorePalette();
		else fontmn2->mapPalette(240, 8, 114, 16);

		pos = fontmn2->showString("choose level:", canvasW >> 1, (canvasH << 1) / 3, alignX::Right);
		if (levelNum >= 0) fontmn2->showNumber(levelNum, pos.x + 36, (canvasH << 1) / 3);
		else fontmn2->showString("bonus", pos.x + 8, (canvasH << 1) / 3);

		if (option != 0) fontmn2->restorePalette();

		showEscString();

	}

	return E_NONE;

}


/**
 * Directly load level.
 *
 * @return Error code
 */
int GameMenu::loadGame (int levelNum, int worldNum) {

	if (newGameDifficulty(M_SINGLE, levelNum, worldNum) == E_QUIT) return E_QUIT;

	return E_NONE;

}


/**
 * Run the new game level selection menu.
 *
 * @param mode Game mode
 *
 * @return Error code
 */
int GameMenu::newGameLevel (GameModeType mode) {

	char* fileName;
	int ret;

	fileName = createString("level0.000");

	ret = E_NONE;

	while (true) {

		ret = textInput("level file name:", fileName);

		if (ret < 0) break;

		ret = playNewGame(mode, fileName);

		if (ret < 0) break;

	}

	delete[] fileName;

	return ret;

}


/**
 * Run the appropriate menu for the given episode selection.
 *
 * @param mode Game mode
 * @param episode Episode number
 *
 * @return Error code
 */
int GameMenu::selectEpisode (GameModeType mode, int episode) {
	if (episode > 10) return newGameLevel(mode);
	std::unique_ptr<char[]> fileName(episode == 10? createFileName("BONUSMAP", 0): createFileName("LEVEL", 0, episodeToWorld(episode)));
	return playNewGame(mode, fileName.get());
}


/**
 * Run the new game episode menu.
 *
 * @param mode Game mode
 *
 * @return Error code
 */
int GameMenu::newGameEpisode (GameModeType mode) {
	bool available[11] = {};
	for (int i = 0; i < 10; i++) {
		JJ1Save probe;
		probe.valid = true;
		probe.planet = episodeToWorld(i);
		available[i] = Game::canLoad(probe);
	}
	available[10] = mode == M_SINGLE && File::exists("BONUS.000", PATH_TYPE_GAME);
	int episode = !available[0] && available[9]? 9: 0;
	int previous = episode;
	jj1menu::SurfacePtr page;
	auto draw = [&](int picture) {
		plasma.hideSnow();
		jj1menu::menuBox(8, 16, 312, 196);
		jj1menu::text("episodes", 160 - jj1menu::textWidth("episodes", false) / 2, 16, 0, false);
		jj1menu::bevel(163, 49, 136, 112, 0xF2, 0xF1);
		for (int i = 0; i < 11; i++) {
			const int x = i == 10? 156: 8, y = i == 10? 159: 47 + i * 14;
			jj1menu::text(i == 10? "z": episodeTag(i), x + 6, y + 4, available[i]? 0: 8);
			jj1menu::text(i == 10? "bonus levels": episodeTitle(i), x + 24, y + 4, available[i]? 0: 8);
			if (i == episode) {
				const int ox = (canvasW - SW) / 2 + x + 6, oy = (canvasH - SH) / 2 + y + 2;
				if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);
				auto* pixels = static_cast<unsigned char*>(canvas->pixels);
				for (int row = 0; row < 15; row++)
					for (int col = 0; col < 146; col++) {
						auto& pixel = pixels[(oy + row) * canvas->pitch + ox + col];
						pixel = (available[i]? 0xF7: 0xFF) - (pixel & 7);
					}
				if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);
			}
		}
		if (picture == 10) picture = episodes - 1;
		if (picture < episodes) {
			SDL_Rect dst = {(canvasW - SW) / 2 + 164, (canvasH - SH) / 2 + 50, 134, 110};
			SDL_BlitSurface(episodeScreens[picture], nullptr, canvas, &dst);
		}
		jj1menu::text("f3 custom level", 166, 178, 8);
		page = jj1menu::capture();
	};
	auto restart = [&]() {
		video.setPalette(palette);
		video.clearScreen(0);
		draw(episode);
		plasma.draw(page.get());
	};
	restart();
	if (jj1menu::fade(palette, true, 31) == E_QUIT) return E_QUIT;
	bool fullscreen = video.isFullscreen();
	while (true) {
		if (fullscreen != video.isFullscreen()) {
			fullscreen = video.isFullscreen();
			restart();
		}
		plasma.draw(page.get());
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		if (controls.release(C_ESCAPE)) return jj1menu::fade(palette, false, 15) == E_QUIT? E_QUIT: E_NONE;
		previous = episode;
		int direction = 0;
		if (controls.release(C_UP) || controls.release(C_LEFT)) { episode = (episode + 10) % 11; direction = -1; }
		if (controls.release(C_DOWN) || controls.release(C_RIGHT)) { episode = (episode + 1) % 11; direction = 1; }
		const char shortcuts[] = "123456abcxz";
		for (int i = 0; i < 11; i++) if (controls.releaseKey(shortcuts[i])) { episode = i; direction = 1; }
		if (controls.releaseKey(SDLK_HOME)) episode = 0;
		if (controls.releaseKey(SDLK_END)) episode = 8;
		bool selected = jj1menu::accept();
		int x, y;
		if (controls.getCursor(x, y)) {
			x -= (canvasW - SW) / 2; y -= (canvasH - SH) / 2;
			if (x >= 14 && x < 160 && y >= 49 && y < 189) {
				episode = std::min((y - 49) / 14, 9);
				selected |= controls.wasCursorReleased();
			} else if (x >= 162 && x < 308 && y >= 161 && y < 176) {
				episode = 10;
				selected |= controls.wasCursorReleased();
			}
		}
		if (previous != episode) {
			playSound(SE::JUMPA);
			draw(previous);
			if (blendEpisode(page.get(), previous, episode, direction? direction: 1) == E_QUIT) return E_QUIT;
			draw(episode);
		}
		if (selected) {
			if (available[episode]) {
				if (jj1menu::fade(palette, false, 31) == E_QUIT) return E_QUIT;
				return selectEpisode(mode, episode);
			}
			if (message("EPISODE NOT AVAILABLE") == E_QUIT) return E_QUIT;
			restart();
		}
		if (controls.releaseKey(SDLK_F3)) {
			const int ret = newGameLevel(mode);
			if (ret == E_QUIT) return E_QUIT;
			restart();
		}
		SDL_Delay(1000 / 70);
	}
}

/// The episode image fades through the palette's grey ramp while the old image slides.
int GameMenu::blendEpisode (SDL_Surface* page, int previous, int next, int direction) {

	const int a = previous == 10? episodes - 1: previous;
	const int b = next == 10? episodes - 1: next;
	if (a >= episodes || b >= episodes) return E_NONE;
	SDL_Color work[256];
	std::copy(palette, palette + 256, work);
	auto toward = [&](const SDL_Color* target) -> int {
		for (int frame = 0; frame < 32; frame++) {
			for (int i = 80; i < 240; i++) {
				auto step = [](unsigned char from, unsigned char to) -> unsigned char {
					return from < to? std::min<int>(from + 4, to): std::max<int>(from - 4, to);
				};
				work[i].r = step(work[i].r, target[i].r);
				work[i].g = step(work[i].g, target[i].g);
				work[i].b = step(work[i].b, target[i].b);
			}
			video.changePalette(work, 0, 256);
			plasma.draw(page);
			if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
			SDL_Delay(1000 / 70);
		}
		return E_NONE;
	};
	jj1menu::SurfacePtr oldPage(video.createSurface(nullptr, SW, SH));
	jj1menu::SurfacePtr newPage(video.createSurface(nullptr, SW, SH));
	SDL_Rect picture = {164, 50, 134, 110};
	SDL_BlitSurface(episodeScreens[a], nullptr, oldPage.get(), &picture);
	SDL_BlitSurface(episodeScreens[b], nullptr, newPage.get(), &picture);
	std::vector<unsigned char> oldPixels(65536), newPixels(65536); // Too large for the stack of some devices
	for (int row = 0; row < SH; row++) {
		std::copy_n(static_cast<const unsigned char*>(oldPage->pixels) + row * oldPage->pitch, SW, oldPixels.data() + row * SW);
		std::copy_n(static_cast<const unsigned char*>(newPage->pixels) + row * newPage->pitch, SW, newPixels.data() + row * SW);
	}
	if (toward(greyPalette) == E_QUIT) return E_QUIT;
	jj1menu::SurfacePtr frame(video.createSurface(nullptr, 136, 110));
	const unsigned int start = SDL_GetTicks();
	for (int tick = 0; tick < 64; tick++) {
		auto* pixels = static_cast<unsigned char*>(frame->pixels);
		for (int y = 0; y < 110; y++)
			for (int x = 0; x < 136; x++) {
				const int index = (50 + y) * SW + 164 + x;
				const unsigned char oldColour = oldPixels[(index + tick * 2 * direction) & 65535];
				const unsigned char newColour = newPixels[index];
				pixels[y * frame->pitch + x] = 16 + (greyPalette[oldColour].r / 4 * (128 - tick * 2) >> 7) +
					(greyPalette[newColour].r / 4 * (tick * 2) >> 7);
			}
		SDL_Rect dst = {(canvasW - SW) / 2 + 164, (canvasH - SH) / 2 + 50, 136, 110};
		plasma.hideSnow();
		SDL_BlitSurface(frame.get(), nullptr, canvas, &dst);
		plasma.draw(page);
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		if (controls.hasInput() || controls.wasCursorReleased()) break;
		const unsigned int deadline = start + (tick + 1) * 1000 / 70, now = SDL_GetTicks();
		if (now < deadline) SDL_Delay(deadline - now);
	}

	SDL_Rect dst = {(canvasW - SW) / 2 + 164, (canvasH - SH) / 2 + 50, 134, 110};
	plasma.hideSnow();
	SDL_BlitSurface(episodeScreens[b], nullptr, canvas, &dst);
	return toward(palette);
}


/**
 * Run the game joining menu.
 *
 * @return Error code
 */
int GameMenu::joinGame () {

	Game* game;
	int ret;

	ret = textInput("ip address:", netAddress, true);

	if (ret < 0) return ret;

	try {

		game = new ClientGame(netAddress);

	} catch (int e) {

		switch (e) {

			case E_N_SOCKET:

				if (message("SOCKET ERROR") == E_QUIT) return E_QUIT;

				break;

			case E_N_ADDRESS:

				if (message("INVALID ADDRESS") == E_QUIT) return E_QUIT;

				break;

			case E_N_CONNECT:

				if (message("COULD NOT CONNECT") == E_QUIT) return E_QUIT;

				break;

			case E_TIMEOUT:

				if (message("OPERATION TIMED OUT") == E_QUIT) return E_QUIT;

				break;

			case E_DATA:

				if (message("INCORRECT DATA\nRECEIVED") == E_QUIT) return E_QUIT;

				break;

			case E_VERSION:

				if (message("WRONG SERVER VERSION") == E_QUIT) return E_QUIT;

				break;

			case E_RETURN:
			case E_QUIT:

				break;

			default:

				if (message("COULD NOT COMPLETE CONNECTION") == E_QUIT) return E_QUIT;

				break;

		}

		return e;

	}


	// Play the level(s)

	ret = game->play();

	delete game;

	if (ret != E_QUIT) playMusic("MENUSNG.PSM");

	switch (ret) {

		case E_QUIT:

			return E_QUIT;

		case E_FILE:

			return message("FILE NOT FOUND");

		case E_N_DISCONNECT:

			return message("DISCONNECTED");

	}

	return E_NONE;

}


/**
 * Run the new game menu.
 *
 * @return Error code
 */
int GameMenu::newGame () {

	GameModeType mode = M_SINGLE;

#if defined(USE_SOCKETS) || defined(USE_SDL_NET)
	const char *modes[6] = {"new single player game", "new co-op game", "new battle", "new team battle", "new race",
		"join game"};
	int option = 0;

	while (true) {

		video.setPalette(menuPalette);

		int ret = generic("NEW GAME", modes, 6, option);

		if (ret < 0) return (ret == E_QUIT)? E_QUIT: E_NONE;

		if (option == 5) {

			if (joinGame() == E_QUIT) return E_QUIT;

			continue;

		}

		ret = chooseDifficulty();

		if (ret == E_QUIT) return E_QUIT;

		if (ret >= 0) {

			mode = static_cast<GameModeType>(option);

			break;

		}

	}
#else
	const int ret = chooseDifficulty();

	if (ret < 0) return (ret == E_QUIT)? E_QUIT: E_NONE;
#endif

	return newGameEpisode(mode);

}
