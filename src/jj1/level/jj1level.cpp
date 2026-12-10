
/**
 *
 * @file jj1level.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created level.c
 * - 1st January 2006: Created events.c from parts of level.c
 * - 22nd July 2008: Created levelload.c from parts of level.c
 * - 3rd February 2009: Renamed level.c to level.cpp
 * - 5th February 2009: Added parts of events.cpp and level.cpp to player.cpp
 * - 9th March 2009: Created game.cpp from parts of menu.cpp and level.cpp
 * - 18th July 2009: Created demolevel.cpp from parts of level.cpp and
 *                 levelload.cpp
 * - 19th July 2009: Created levelframe.cpp from parts of level.cpp
 * - 19th July 2009: Added parts of levelload.cpp to level.cpp
 * - 30th March 2010: Created baselevel.cpp from parts of level.cpp and
 *                  levelframe.cpp
 * - 29th June 2010: Created jj2level.cpp from parts of level.cpp
 * - 1st August 2012: Renamed level.cpp to jj1level.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 * Copyright (c) 2015-2024 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the creating, playing and freeing of levels.
 *
 */


#include "jj1level.h"
#include "jj1levelplayer.h"
#include "jj1levelview.h"
#include "jj1/jj1episodeutils.h"
#include "jj1/save/jj1save.h"
#include "jj1/scene/jj1scene.h"

#include "debug.h"
#include "game/game.h"
#include "game/gamemode.h"
#include "io/controls.h"
#include "io/file.h"
#include "io/gfx/font.h"
#include "io/gfx/video.h"
#include "io/log.h"
#include "io/network.h"
#include "io/sound.h"
#include "loop.h"
#include "player/player.h"
#include "setup.h"
#include "util.h"

#include <cctype>
#include <cstring>
#include <string>


namespace {

constexpr int START_FADE = 0x1F; ///< Passes
constexpr int NO_LEVEL = 99; ///< Next level and world after the last level of an episode
constexpr int FINAL_WORLD = 18; ///< Where the story ends

/// Words which, typed while the level is paused, have an effect. The order is that of jj1::Cheat.
const char* const cheats[] = {"GUNHED", "BOUF", "SABLE", "CSTRIKE", "DARCY", "DOOM", "KEN", "HOOKER", "MARK", "BAD",
	"LAMER", "HOCUS", "CHECK", "ARJAN", "GREETZ", "TIM"};

} // namespace


/**
 * Base constructor, for levels outside of the game.
 *
 * @param owner The current game
 * @param newSim The simulation to use
 */
JJ1Level::JJ1Level (Game* owner, std::unique_ptr<jj1::Sim> newSim) :
	Level(owner), ownSim(std::move(newSim)), sim(*ownSim) {

	sim.setOutput(this);

}


/**
 * Create a JJ1 level.
 *
 * @param owner The current game
 * @param fileName Name of the file containing the level data.
 * @param multi Whether or not the level will be multi-player
 */
JJ1Level::JJ1Level (Game* owner, const char* fileName, bool multi) : Level(owner), sim(owner->getSim()) {

	sim.setOutput(this);

	multiplayer = multi;
	sim.difficulty = +owner->getDifficulty();

	int ret = load(fileName);

	if (ret < 0) {

		sim.setOutput(nullptr);

		throw ret;

	}

	createLevelPlayers(LT_JJ1, nullptr, nullptr, false, sim.level.startX / 8, sim.level.startY / 32);

	if (multiplayer) sharedMap.assign(sim.map, sim.map + (jj1::MAP_COLS * jj1::MAP_ROWS));

}


/**
 * Delete the JJ1 level.
 */
JJ1Level::~JJ1Level () {

	sim.setOutput(nullptr);

	loadSounds("SOUNDS.000");

	video.setTitle(nullptr);

}


/**
 * Load a level.
 *
 * @param fileName Name of the file containing the level data
 *
 * @return Error code
 */
int JJ1Level::load (const char* fileName) {

	try {

		font = std::make_unique<Font>(false);

		showTitle(fileName);

		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

		int ret = sim.startLevel(fileName, strcmp(fileName, LEVEL_FILE)? PATH_TYPE_GAME: PATH_TYPE_TEMP);

		if (ret < 0) return ret;

		view = std::make_unique<JJ1LevelView>(sim);

	} catch (int e) {

		return e;

	}

	// Each episode has sounds of its own

	std::unique_ptr<char[]> soundsName(createFileName("SOUNDS", worldToEpisode(sim.level.world)));

	loadSounds(soundsName.get());

	for (int i = 0; i < 32; i++) resampleSound(i, sim.level.sounds[i].c_str(), sim.level.soundRates[i]);

	return E_NONE;

}


/**
 * Show which level is being loaded.
 *
 * @param fileName Name of the file containing the level data
 */
void JJ1Level::showTitle (const char* fileName) {

	static const char* const numbers[] = {"ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN"};

	std::string title;

	if (!strcmp(fileName, LEVEL_FILE)) {

		title = "DOWNLOADED LEVEL";

	} else {

		const char* extension = fileName + strlen(fileName) - 3;
		const int number = fileName[5] - '0';
		const int world = atoi(extension);

		title = "CUSTOM";

		std::unique_ptr<char[]> planetFileName(createFileName("PLANET", extension));

		try {

			File file(planetFileName.get(), PATH_TYPE_GAME);

			file.seek(2, true);

			std::unique_ptr<char[]> name(file.loadTerminatedString());

			title = name.get();

		} catch (int e) {

			// The level is not one of the game's

		}

		for (char& c: title) c = toupper(c);

		// The levels of Holiday Hare are in worlds of their own

		if (world == 50) title = (number == 0)? title + " LEVEL ONE": "SECRET LEVEL";
		else if (world == 51) title += " LEVEL TWO";
		else if (world == 52) title += " LEVEL THREE";
		else if (title.compare(0, 4, "BOSS") == 0) title = "BOSS LEVEL";
		else {

			title += " LEVEL ";
			if ((number >= 0) && (number < 7)) title += numbers[number];

		}

	}

	video.setPalette(menuPalette);
	video.clearScreen(0);
	fontmn2->showStringCentered(("LOADING " + title).c_str());

	std::unique_ptr<char[]> windowTitle(createString(title.c_str()));
	camelcaseString(windowTitle.get());
	video.setTitle(windowTitle.get());

}


// What the simulation wants to be heard and seen

void JJ1Level::playSound (int sound) {

	::playSound(static_cast<SE::Type>(sound));

}


void JJ1Level::playSound (int sound, int column) {

	::playSound(static_cast<SE::Type>(sound), (column > 0x52)? 127: ((column < 0)? -127: (column - 0x29) * 3));

}


void JJ1Level::setFastMusic (bool fast) {

	setMusicTempo(fast? MusicTempo::FAST: MusicTempo::NORMAL);

}


void JJ1Level::fadeTo (int fadeSteps, int red, int green, int blue) {

	view->fadeTo(fadeSteps, red, green, blue);

}


void JJ1Level::fadeIn (int fadeSteps) {

	view->fadeIn(fadeSteps);

}


void JJ1Level::fadeBright (int fadeSteps) {

	view->fadeBright(fadeSteps);

}


/**
 * Save the game.
 *
 * @param slot Where to save
 *
 * @return Success
 */
bool JJ1Level::handleSave (int slot) {

	JJ1Save save(setup.characterName, sim.level.world, sim.level.number, game->getDifficulty());

	return save.save(slot);

}


/**
 * Interpret data received from client/server
 *
 * @param buffer Received data
 */
void JJ1Level::receive (unsigned char* buffer) {

	switch (buffer[1]) {

		case MT_L_GRID:

			{

				const int index = (buffer[2] * jj1::MAP_ROWS) + (buffer[3] % jj1::MAP_ROWS);
				uint16_t tile = sim.map[index];

				if (buffer[4] == 0) tile = (tile & 0xFF00) | buffer[5];
				else if (buffer[4] == 2) tile = (tile & 0x80FF) | ((buffer[5] & 0x7F) << 8);

				sim.receiveTile(index, tile);
				if (!sharedMap.empty()) sharedMap[index] = tile;

			}

			break;

		case MT_L_STAGE:

			stage = static_cast<LevelStage>(buffer[2]);
			if (stage == LS_END) sim.finishLevel();

			break;

	}

}


/**
 * Exchange what has happened in this pass with other players.
 */
void JJ1Level::passMultiplayer () {

	sim.lives = 3;

	localPlayer->getJJ1LevelPlayer()->update(sim);

	// Other players and their shots

	for (int i = 0; i < nPlayers; i++) {

		if (players + i == localPlayer) continue;

		const bool harmless = (game->getMode()->getMode() == M_COOP) || (game->getMode()->getMode() == M_RACE) ||
			(players[i].getTeam() == localPlayer->getTeam());

		const bool wasAlive = (sim.deathTimer == 0) && (sim.energy > 0);

		JJ1LevelPlayer* levelPlayer = players[i].getJJ1LevelPlayer();

		view->setPlayerColours(i, levelPlayer->getColours());
		levelPlayer->pass(sim, i, harmless);

		if (wasAlive && (sim.energy <= 0)) localPlayer->kill(players + i);

	}

	// Changes of the map

	for (int i = 0; i < static_cast<int>(sharedMap.size()); i++) {

		const uint16_t changed = sharedMap[i] ^ sim.map[i];

		// Private copies of blocks are not for other players

		if (!changed || ((sim.map[i] & 0xFF) >= jj1::SAVED_BLOCKS) || ((sharedMap[i] & 0xFF) >= jj1::SAVED_BLOCKS)) continue;

		unsigned char buffer[MTL_L_GRID] = {MTL_L_GRID, MT_L_GRID};

		buffer[2] = i / jj1::MAP_ROWS;
		buffer[3] = i % jj1::MAP_ROWS;

		if (changed & 0xFF) {

			buffer[4] = 0; // Tile
			buffer[5] = sim.map[i] & 0xFF;
			game->send(buffer);

		}

		if (changed & 0x7F00) {

			buffer[4] = 2; // Event
			buffer[5] = (sim.map[i] >> 8) & 0x7F;
			game->send(buffer);

		}

		sharedMap[i] = sim.map[i];

	}

	// The end of the level

	if ((sim.cameraMode != jj1::CAMERA_FOLLOW) && (stage != LS_END)) {

		if (localPlayer->endOfLevel(sim.playerX >> 5, sim.playerY >> 5)) setStage(LS_END);
		else sim.restartLevel();

	}

}


/**
 * Determine how many passes are due.
 *
 * @return Number of passes
 */
int JJ1Level::getPasses () const {

	if (paused) return 0;

	const double rate = jj1::PASS_RATE / (setup.slowMotion? 2000.0: 1000.0);

	return static_cast<int>(ticks * rate) - static_cast<int>(steps);

}


/**
 * Get the player's input.
 *
 * @return Input for one pass
 */
jj1::Controls JJ1Level::getControls () {

	jj1::Controls input;

	input.up = controls.getState(C_UP);
	input.down = controls.getState(C_DOWN);
	input.left = controls.getState(C_LEFT);
	input.right = controls.getState(C_RIGHT);
	input.fire = controls.getState(C_FIRE);
	input.jump = controls.getState(C_JUMP) || controls.getState(C_SWIM);
	input.swapWeapon = controls.release(C_CHANGE);

	for (int i = 0; i < 5; i++)
		if (controls.release(C_BLASTER + i)) input.weaponKey = i + 1;

	return input;

}


#if OJ_DEBUG

/**
 * Apply cheats from the debug menu.
 */
void JJ1Level::applyDebugCheats () {

	static const struct { int flag; jj1::Cheat cheat; } single[] = {
		{DC_AIRBOARD, jj1::CHEAT_BOARD}, {DC_BIRD, jj1::CHEAT_BIRD}, {DC_LEVELSKIP, jj1::CHEAT_SKIP_LEVEL},
		{DC_BONUS, jj1::CHEAT_BONUS}, {DC_KILL, jj1::CHEAT_DIE}};

	for (const auto& entry: single) {

		if (debug::cheatFlags & entry.flag) sim.cheat(entry.cheat);
		debug::cheatFlags &= ~entry.flag;

	}

	if (debug::cheatFlags & DC_INVINCIBLE) sim.energy = sim.maxEnergy;
	if (debug::cheatFlags & DC_RUNNING) sim.speedBoost = jj1::SPEED_FOREVER;

	if (debug::cheatFlags & DC_AMMO)
		for (int i = jj1::WEAPON_TOASTER; i <= jj1::WEAPON_TNT; i++) sim.ammo[i] = 99;

}

#endif


/**
 * Wait, and let the player type cheats.
 *
 * @return Error code
 */
int JJ1Level::askCheat () {

	std::string word;
	bool armed = false;

	pauseMusic(true);

	int ret = E_NONE;

	while (true) {

		const int key = ::loop(TYPING_LOOP);

		if (key == E_QUIT) {

			ret = E_QUIT;

			break;

		}

		const bool leave = controls.release(C_PAUSE) | controls.release(C_ESCAPE) | controls.release(C_ENTER);

		if (key > 0) {

			// Typing has to be announced by the backspace key

			if (key == SDLK_BACKSPACE) armed = true;
			else if (!armed || (key == SDLK_ESCAPE) || (key == SDLK_RETURN) || (key == SDLK_SPACE)) break;
			else if ((key >= 'a') && (key <= 'z')) word += static_cast<char>(toupper(key));

			if (word.length() > 10) break;

			int number = 0;

			while ((number < 16) && (word != cheats[number])) number++;

			if (number < 16) {

				sim.cheat(static_cast<jj1::Cheat>(number));

				break;

			}

		} else if (leave) break;

		view->draw();
		font->showString("pause", (canvasW >> 1) - (font->getStringWidth("pause") >> 1), 30);

	}

	// What has been typed is not meant for the game

	controls.loop();

	for (int i = 0; i < CONTROLS; i++) controls.release(i);

	pauseMusic(false);

	tickOffset = globalTicks - ticks;

	return ret;

}


/**
 * Begin to play.
 */
void JJ1Level::start () {

	ticks = prevTicks = steps = 0;
	tickOffset = globalTicks;

	playMusic(sim.level.music.c_str());

	// The approach to a planet ends in white

	const int brightness = (!multiplayer && sim.newWorld)? 0x3F: 0;

	view->fadeFrom(START_FADE, brightness, brightness, brightness);

}


/**
 * Advance by one pass.
 *
 * @param input The player's input
 */
void JJ1Level::pass (const jj1::Controls& input) {

	sim.pass(input);

	if (multiplayer) passMultiplayer();

	view->pass();

	if (sim.isEnding()) fadeVolumes(2, 4);

}


/**
 * Show the rest of the final fade, and end the sound.
 *
 * @return Error code
 */
int JJ1Level::fadeOut () {

	while (view->isFading()) {

		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

		timeCalcs();

		for (int passes = getPasses(); passes > 0; passes--) {

			view->pass();
			fadeVolumes(4, 4);
			steps++;

		}

		view->draw();

	}

	stopMusic();
	stopSounds();

	return E_NONE;

}


/**
 * Play the bonus stage the player has earned.
 *
 * @return Error code
 */
int JJ1Level::playBonus () {

	// Each episode has got three of them

	if (sim.bonusMap < 0) sim.bonusMap = worldToEpisode(sim.level.world) * 3;

	std::unique_ptr<char[]> fileName(createFileName("BONUSMAP", sim.bonusMap));

	const int ret = game->playLevel(fileName.get());

	// Not all versions of the game have all stages
	if (ret == E_FILE) return LOST;

	if (ret != WON) return ret;

	sim.lives++;
	sim.bonusMap++;

	localPlayer->getJJ1LevelPlayer()->update(sim);

	return (playScene("BONUS.0SC") == E_QUIT)? E_QUIT: WON;

}


/**
 * The player has no lives left.
 *
 * @return Error code, LOST if the player would like to play the level again
 */
int JJ1Level::gameOver () {

	const int ret = playScene("CONTINUE.0SC");

	if (ret == E_QUIT) return E_QUIT;

	if (ret == JJ1_SCENE_YES) {

		sim.resetPlayer();

		// The game ends if the player has no lives
		localPlayer->getJJ1LevelPlayer()->update(sim);

		return LOST;

	}

	return (playScene("DEAD.0SC") == E_QUIT)? E_QUIT: E_NONE;

}


/**
 * The player has completed the final level of an episode.
 *
 * @return Error code
 */
int JJ1Level::playEnding () {

	// The end scenes of episodes are those of their final levels. This is the end of the story.

	if ((sim.result != jj1::RESULT_DONE) || (sim.level.world != FINAL_WORLD)) return E_NONE;

	if (sim.cheated && (playScene("CHEAT.0SC") == E_QUIT)) return E_QUIT;
	if (playScene("ENDE1.0SC") == E_QUIT) return E_QUIT;

	const bool registered = File::exists("LEVEL0.004", PATH_TYPE_GAME) || File::exists("LEVEL0.010", PATH_TYPE_GAME);

	return (!registered && (playScene("ORDER.0SC") == E_QUIT))? E_QUIT: E_NONE;

}


/**
 * The level has been left, go on to the next one.
 *
 * @return Error code, WON if there is another level, LOST if this level is to be played again
 */
int JJ1Level::finish () {

	stopMusic();

	if ((sim.result == jj1::RESULT_NONE) && !multiplayer) return gameOver();

	if ((sim.result == jj1::RESULT_DONE) || (sim.result == jj1::RESULT_BONUS)) {

		if (!sim.level.endScene.empty() && (playScene(sim.level.endScene.c_str()) == E_QUIT)) return E_QUIT;

	}

	if ((sim.result == jj1::RESULT_BONUS) && !multiplayer) {

		const int ret = playBonus();

		if (ret < 0) return ret;

	}

	if ((sim.nextLevel == NO_LEVEL) && (sim.nextWorld == NO_LEVEL)) {

		if (multiplayer) return game->setLevel(nullptr);

		return playEnding();

	}

	// Planets found by other ways than the usual one are not approached

	if ((sim.result == jj1::RESULT_SECRET) || (sim.result == jj1::RESULT_SKIPPED)) sim.lastWorld = sim.nextWorld;

	std::unique_ptr<char[]> fileName(createFileName("LEVEL", sim.nextLevel, sim.nextWorld));

	const int ret = game->setLevel(fileName.get());

	return (ret < 0)? ret: WON;

}


/**
 * Play the level.
 *
 * @return Error code
 */
int JJ1Level::play () {

	bool pmessage = false, pmenu = false;
	int option = 0;

	start();

	while (!sim.isOver()) {

		// Menus return to this palette
		memcpy(palette, view->getPalette(), sizeof(palette));

		int ret = loop(pmenu, option, pmessage);

		if (ret == E_QUIT) return E_QUIT;

		if (ret < 0) {

			view->fadeTo((ret == E_RETURN)? 0xF: 7, 0, 0, 0);
			paused = false;

			return (fadeOut() == E_QUIT)? E_QUIT: ret;

		}

		if (pmessage) {

			pmessage = paused = false;

			if (!multiplayer && !pmenu && (askCheat() == E_QUIT)) return E_QUIT;

		}

#if OJ_DEBUG
		if (!multiplayer) applyDebugCheats();
#endif

		for (int passes = getPasses(); (passes > 0) && !sim.isOver(); passes--) {

			pass(getControls());
			steps++;

		}

		localPlayer->getJJ1LevelPlayer()->update(sim);

		view->draw();

		drawOverlay(LEVEL_BLACK, pmenu, option, 15, 47, -16);

	}

	if (fadeOut() == E_QUIT) return E_QUIT;

	return finish();

}
