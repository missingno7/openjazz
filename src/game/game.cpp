
/**
 *
 * @file game.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created level.c and menu.c
 * - 3rd of February 2009: Renamed level.c to level.cpp and menu.c to menu.cpp
 * - 9th March 2009: Created game.cpp from parts of menu.cpp and level.cpp
 * - 3rd June 2009: Created network.cpp from parts of game.cpp
 * - 18th July 2009: Created servergame.cpp from parts of game.cpp
 * - 18th July 2009: Created clientgame.cpp from parts of game.cpp
 * - 3rd October 2010: Created localgame.cpp from parts of game.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#include "game.h"
#include "gamemode.h"

#include "io/file.h"
#include "io/gfx/video.h"
#include "io/sound.h"
#include "jj1/bonuslevel/jj1bonuslevel.h"
#include "jj1/level/jj1level.h"
#include "jj1/planet/jj1planet.h"
#ifdef ENABLE_JJ2
#include "jj2/level/jj2level.h"
#endif
#include "jj1/jj1episodeutils.h"
#include "jj1/save/jj1save.h"
#include "menu/jj1menu.h"
#include "player/player.h"
#include "util.h"
#include "io/log.h"

#include <string.h>


/**
 * Create base game
 */
Game::Game () {

	levelFile = NULL;
	levelType = LT_JJ1;

	players = NULL;
	baseLevel = NULL;

	mode = NULL;
	// Default difficulty setting
	difficulty = difficultyType::Normal;
	sendTime = checkTime = 0;
	checkX = checkY = 0;

}


/**
 * Destroy game
 */
Game::~Game () {

	if (levelFile) delete[] levelFile;

	if (players) delete[] players;
	localPlayer = NULL;

}


/**
 * Check the if a file name corresponds to a type
 *
 * @param fileName The name of the file
 * @param type The type identifier in lower case characters
 * @param typeLength The length of the type identifier string
 *
 * @return Whether or not the file name corresponds to the type
 */
bool Game::isFileType (const char *fileName, const char *type, int typeLength) {

	int i;

	for (i = 0; i < typeLength; i++) {

		if ((fileName[i] != type[i]) && (fileName[i] != type[i] - 32)) return false;

	}

	return true;
}


/**
 * Create a new game mode
 *
 * @param modeType The mode to create
 *
 * @return The new game mode (NULL on failure)
 */
GameMode* Game::createMode (GameModeType modeType) {

	switch (modeType) {

		case M_SINGLE:

			return new SingleGameMode();

		case M_COOP:

			return new CoopGameMode();

		case M_BATTLE:

			return new BattleGameMode();

		case M_TEAMBATTLE:

			return new TeamBattleGameMode();

		case M_RACE:

			return new RaceGameMode();

	}

	return NULL;

}


/**
 * Get the game's mode
 *
 * @return The game's mode
 */
GameMode* Game::getMode () {

	return mode;

}


/**
 * Get the simulation of the game's JJ1 levels
 *
 * @return The simulation
 */
jj1::Sim& Game::getSim () {

	if (!sim) {

		sim = std::make_unique<jj1::Sim>();
		sim->newGame();

	}

	return *sim;

}


/**
 * Get what is to be saved. As in the original, a saved game restarts its level with nothing collected.
 *
 * @param title Title of the saved game
 *
 * @return The saved game
 */
JJ1Save Game::getSave (const char* title) {

	const jj1::Sim& state = getSim();
	JJ1Save save;

	strncpy(save.name, title, sizeof(save.name) - 1);
	save.valid = true;
	save.level = state.level.number;
	save.planet = state.level.world;
	save.difficulty = difficulty;
	save.startX = state.level.startX;
	save.startY = state.level.startY;
	save.episode = episode;
	save.bonusMapNo = (state.bonusMap < 0)? worldToEpisode(state.level.world) * 3: state.bonusMap;
	save.worldCount = state.worldCount;
	save.cheated = state.cheated;

	return save;

}


/**
 * Determine whether or not a saved game can be continued.
 *
 * @param save The saved game
 *
 * @return Whether or not the files it needs are there
 */
bool Game::canLoad (const JJ1Save& save) {

	if (!save.valid || (save.planet > 999) || (save.level > 9) || (+save.difficulty > 3)) return false;

	std::unique_ptr<char[]> levelName(createFileName("LEVEL", 0, save.planet));
	std::unique_ptr<char[]> spritesName(createFileName("SPRITES", save.planet));

	return File::exists(levelName.get(), PATH_TYPE_GAME) && File::exists(spritesName.get(), PATH_TYPE_GAME);

}


/**
 * Get the game's difficulty
 *
 * @return The game's difficulty
 */
difficultyType Game::getDifficulty () {

	return difficulty;

}


/**
 * Set the game's difficulty
 */
void Game::setDifficulty (difficultyType diff) {

	difficulty = diff;

}


/**
 * Play a level.
 *
 * @return Error code
 */
int Game::playLevel (char* fileName, bool intro, bool checkpoint) {

#ifndef ENABLE_JJ2
	(void)checkpoint;
#endif

	bool multiplayer;
	int ret;

	multiplayer = (mode->getMode() != M_SINGLE);

	if (isFileType(fileName, "macro", 5) && (levelType == LT_JJ1)) {

		// Load and play the level

		try {

			baseLevel = level = new JJ1DemoLevel(this, fileName);

		} catch (int e) {

			return e;

		}

		ret = level->play();

		delete level;
		baseLevel = level = NULL;

	} else if (levelType == LT_JJ1BONUS) {

		JJ1BonusLevel *bonus;

		try {

			baseLevel = bonus = new JJ1BonusLevel(this, fileName);

		} catch (int e) {

			return e;

		}

		ret = bonus->play();

		delete bonus;
		baseLevel = NULL;

#ifdef ENABLE_JJ2

	} else if (levelType == LT_JJ2) {

		try {

			baseLevel = jj2Level = new JJ2Level(this, fileName, checkpoint, multiplayer);

		} catch (int e) {

			return e;

		}

		ret = jj2Level->play();

		delete jj2Level;
		baseLevel = jj2Level = NULL;

#endif

	} else {

		try {

			baseLevel = level = new JJ1Level(this, fileName, multiplayer);

		} catch (int e) {

			return e;

		}

		if (intro && level->isWorldNew()) {

			JJ1Planet *planet;
			char *planetFileName = NULL;

			planetFileName = createFileName("PLANET", level->getWorld());

			try {

				planet = new JJ1Planet(planetFileName);

			} catch (int e) {

				planet = NULL;

			}

			delete[] planetFileName;

			if (planet) {

				if (planet->play() == E_QUIT) {

					delete planet;
					delete level;

					return E_QUIT;

				}

				delete planet;

			}

		}

		ret = level->play();

		delete level;
		baseLevel = level = NULL;

	}

	return ret;

}


/**
 * Determine the type of the specified level file.
 *
 * @return Level type
 */
LevelType Game::getLevelType (const char* fileName) {

#ifdef ENABLE_JJ2
	int length = strlen(fileName);
	if ((length > 4) && isFileType(fileName + length - 4, ".j2l", 4)) return LT_JJ2;
#endif
	if (isFileType(fileName, "bonusmap", 8)) return LT_JJ1BONUS;

	if (isFileType(fileName, "macro", 5)) {

		try {

			File file(fileName, PATH_TYPE_GAME);

			if (file.loadShort() != jj1::NO_BONUS) return LT_JJ1BONUS;

		} catch (int e) {

			// The file will be missed when it is to be played

		}

	}

	return LT_JJ1;

}


/**
 * Play a level.
 *
 * @return Error code
 */
int Game::playLevel (char* fileName) {

	const LevelType oldLevelType = levelType;

	levelType = getLevelType(fileName);

	const int ret = playLevel(fileName, false, false);

	levelType = oldLevelType;

	return ret;

}


/**
 * Play bonus stages only, one after another. Stages that have not been won are repeated.
 *
 * @param mapNo Number of the first one
 *
 * @return Error code
 */
int Game::playBonusLevels (int mapNo) {

	constexpr int LAST_MAP = 60;

	int stages = 0, gems = 0, time = 0;

	while (mapNo <= LAST_MAP) {

		std::unique_ptr<char[]> fileName(createFileName("BONUSMAP", mapNo));

		// The numbers are not contiguous

		if (!File::exists(fileName.get(), PATH_TYPE_GAME)) {

			mapNo++;

			continue;

		}

		try {

			JJ1BonusLevel bonus(this, fileName.get());

			baseLevel = &bonus;
			const int ret = bonus.play();
			baseLevel = nullptr;

			if (ret == E_QUIT) return E_QUIT;
			if (ret < 0) break;

			if (ret == WON) {

				stages++;
				gems += bonus.getGems();
				time += bonus.getTimeLeft();
				mapNo++;

			}

		} catch (int e) {

			LOG_ERROR("Cannot play bonus stage %d", mapNo);

			break;

		}

	}

	return jj1menu::bonusStats(stages, gems, time);

}


/**
 * Play the game
 *
 * @return Error code
 */
int Game::play () {

	bool multiplayer = (mode->getMode() != M_SINGLE);
	bool checkpoint = false;

	if (levelType == LT_JJ1BONUS) return playBonusLevels(atoi(strrchr(levelFile, '.') + 1));

	// Play the level(s)
	while (true) {

		if (!levelFile) return E_NONE;

		sendTime = checkTime = 0;

		// Load and play the level

		int ret = playLevel(levelFile, !multiplayer, checkpoint);

		if (ret <= 0) return ret;

		if (ret == WON) {

			// Won the level

			// Do not use old level's checkpoint coordinates
			checkpoint = false;

		} else {

			// Lost the level

			if (!localPlayer->getLives()) return E_NONE;

			// Use checkpoint coordinates
			checkpoint = true;

		}

	}

	return E_NONE;

}


/**
 * Move the viewport towards the exit sign
 *
 * @param change Distance to move
 */
void Game::view (int change) {

	if (TTOF(checkX) > viewX + (canvasW << 9) + change) viewX += change;
	else if (TTOF(checkX) < viewX + (canvasW << 9) - change) viewX -= change;

	if (TTOF(checkY) > viewY + (canvasH << 9) + change) viewY += change;
	else if (TTOF(checkY) < viewY + (canvasH << 9) - change) viewY -= change;

}


/**
 * Make a player restart the level from the beginning/last checkpoint
 *
 * @param player Player to reset
 */
void Game::resetPlayer (Player *player) {

	player->reset(checkX, checkY);

}


/**
 * Remove a player who has left. The players after them move up.
 *
 * @param number Number of the player
 */
void Game::removePlayer (int number) {

	nPlayers--;

	players[number].deinit();

	for (int i = number; i < nPlayers; i++) players[i].takeOver(players[i + 1]);

	if (localPlayer && (localPlayer > players + number)) localPlayer--;

}


/**
 * Create a level player, unless no level has started yet. Levels create level
 * players for everyone when they start.
 *
 * @param player Player for which to create the level player
 */
void Game::addLevelPlayer (Player *player) {

	if (level) {

		player->createLevelPlayer(levelType, NULL, NULL, checkX, checkY);

#ifdef ENABLE_JJ2

	} else if (jj2Level) {

		Anim* pAnims[JJ2PANIMS];
		Anim* pFlippedAnims[JJ2PANIMS];

		for (int count = 0; count < JJ2PANIMS; count++) {

			pAnims[count] = jj2Level->getPlayerAnim(0, count, false);
			pFlippedAnims[count] = jj2Level->getPlayerAnim(0, count, true);

		}

		player->createLevelPlayer(levelType, pAnims, pFlippedAnims, checkX, checkY);

#endif

	}

}
