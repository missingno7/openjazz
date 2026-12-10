
/**
 *
 * @file jj1levelplayer.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created level.c
 * - 1st January 2006: Created events.c from parts of level.c
 * - 3rd February 2009: Renamed events.c to events.cpp and level.c to level.cpp,
 *                    created player.cpp
 * - 5th February 2009: Added parts of events.cpp and level.cpp to player.cpp
 * - 24th June 2010: Created levelplayer.cpp from parts of player.cpp
 * - 29th June 2010: Created jj2levelplayer.cpp from parts of levelplayer.cpp
 * - 1st August 2012: Renamed levelplayer.cpp to jj1levelplayer.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2013 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the creation and destruction of players in levels, and their
 * interactions with other level objects.
 *
 */


#include "jj1levelplayer.h"

#include "game/game.h"
#include "player/player.h"

#include <algorithm>


/**
 * Create a JJ1 level player.
 *
 * @param parent Corresponding game player
 */
JJ1LevelPlayer::JJ1LevelPlayer (Player* parent): anim(0), frame(0), shots() {

	player = parent;
	x = y = dx = dy = 0;

}


/**
 * Take over the state of the simulation of the local player's level.
 *
 * @param sim The simulation
 */
void JJ1LevelPlayer::update (const jj1::Sim& sim) {

	x = ITOF(sim.playerX);
	y = ITOF(sim.playerY);
	anim = sim.heroAnim;
	frame = sim.playerFrame;

	int count = 0;

	for (Shot& shot: shots) shot.sprite = 0;

	for (const jj1::Shot& shot: sim.shots) {

		if ((shot.sprite != 0) && (shot.tag & jj1::Shot::PLAYER) && (count < SHOTS))
			shots[count++] = {shot.x, shot.y, shot.sprite};

	}

	player->score = sim.score * 10;
	player->lives = std::max<int>(sim.lives, 0);

}


/**
 * Make another player appear in the local player's level.
 *
 * @param sim Simulation of the local player's level
 * @param number Number of the player
 * @param harmless Whether or not the player's shots have no effect
 */
void JJ1LevelPlayer::pass (jj1::Sim& sim, int number, bool harmless) {

	sim.drawPlayer(number, FTOI(x), FTOI(y), anim, frame);

	for (const Shot& shot: shots) {

		if (shot.sprite == 0) continue;

		sim.drawShot(shot.sprite, shot.x, shot.y);
		if (!harmless) sim.hitByShot(shot.sprite, shot.x, shot.y);

	}

}


/**
 * Get the colours chosen by the player.
 *
 * @return For each of the usual colours, which colour to use instead
 */
std::array<uint8_t, 256> JJ1LevelPlayer::getColours () const {

	/// First colours of the ranges to choose from, see PlayerColour
	static const int choices[] = {0, 16, 23, 32, 48, 64, 75, 80, 88, 96, 104, 112, 116, 124, 256};

	/// Fur, bandana, gun and wristband in the player's sprites
	static const struct { int first, length; } parts[PCOLOURS] = {{48, 16}, {32, 16}, {23, 9}, {88, 8}};

	std::array<uint8_t, 256> colours;

	for (int i = 0; i < 256; i++) colours[i] = i;

	for (int i = 0; i < PCOLOURS; i++) {

		const int choice = std::min<int>(player->getCols()[i], PC_LEVEL5);
		const int first = choices[choice];
		const int length = choices[choice + 1] - first;

		for (int j = 0; j < parts[i].length; j++)
			colours[parts[i].first + j] = first + ((j * length) / parts[i].length);

	}

	return colours;

}


/**
 * Set the player's position.
 *
 * @param startX Grid x-coordinate
 * @param startY Grid y-coordinate
 */
void JJ1LevelPlayer::reset (int startX, int startY) {

	x = TTOF(startX);
	y = TTOF(startY);

}


/**
 * Get the number of birds. The simulation takes care of them.
 *
 * @return 0
 */
int JJ1LevelPlayer::countBirds () {

	return 0;

}


/**
 * Copy data to be sent to clients/server
 *
 * @param buffer The buffer
 */
void JJ1LevelPlayer::send (unsigned char *buffer) {

	buffer[29] = anim;
	buffer[30] = frame >> 8;
	buffer[31] = frame & 255;
	buffer[37] = x >> 24;
	buffer[38] = (x >> 16) & 255;
	buffer[39] = (x >> 8) & 255;
	buffer[40] = x & 255;
	buffer[41] = y >> 24;
	buffer[42] = (y >> 16) & 255;
	buffer[43] = (y >> 8) & 255;
	buffer[44] = y & 255;

	unsigned char* data = buffer + MTL_P_TEMP_BASE;

	for (const Shot& shot: shots) {

		*data++ = (shot.x >> 8) & 255;
		*data++ = shot.x & 255;
		*data++ = (shot.y >> 8) & 255;
		*data++ = shot.y & 255;
		*data++ = shot.sprite;

	}

}


/**
 * Adjust player data based on the contents of a given buffer.
 *
 * @param buffer The buffer
 */
void JJ1LevelPlayer::receive (unsigned char *buffer) {

	if (buffer[1] != MT_P_TEMP) return;

	anim = buffer[29];
	frame = (buffer[30] << 8) + buffer[31];
	x = (buffer[37] << 24) + (buffer[38] << 16) + (buffer[39] << 8) + buffer[40];
	y = (buffer[41] << 24) + (buffer[42] << 16) + (buffer[43] << 8) + buffer[44];

	const unsigned char* data = buffer + MTL_P_TEMP_BASE;

	for (Shot& shot: shots) {

		shot.x = static_cast<int16_t>((data[0] << 8) + data[1]);
		shot.y = static_cast<int16_t>((data[2] << 8) + data[3]);
		shot.sprite = data[4];
		data += 5;

	}

}
