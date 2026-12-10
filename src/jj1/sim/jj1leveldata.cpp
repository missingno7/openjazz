
/**
 *
 * @file jj1leveldata.cpp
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
 * Loads JJ1 level and sprite files.
 *
 */


#include "jj1leveldata.h"

#include "io/file.h"
#include "io/log.h"
#include "util.h"

#include <algorithm>
#include <cstring>
#include <memory>


namespace jj1 {

namespace {

constexpr uint16_t NO_FRAME = 0xFFFF; ///< No sprite in this file
constexpr uint16_t UNMASKED = 0xFFFF; ///< Sprite without a mask
constexpr uint8_t  OTHER_FILE = 0xFF; ///< Sprite offsets that mean the main sprite file's version is not wanted
constexpr int      HEADER_SIZE = 39;
constexpr int      DEFAULT_FOOT = 31;
constexpr int      UNLIMITED = 100; ///< Enemy count if the file's is negative
constexpr int      NO_WATER = 0x8A6; ///< Water line below any level


int16_t loadSigned (File& file) {

	return static_cast<int16_t>(file.loadShort());

}


/**
 * Load a block of RLE compressed data.
 */
void loadRLE (File& file, void* destination, int length) {

	std::unique_ptr<unsigned char[]> buffer(file.loadRLE(length));

	memcpy(destination, buffer.get(), length);

}


void loadRLE (File& file, uint16_t* destination, int count) {

	std::unique_ptr<unsigned char[]> buffer(file.loadRLE(count * 2));

	for (int i = 0; i < count; i++)
		destination[i] = buffer[i * 2] | (buffer[(i * 2) + 1] << 8);

}


/**
 * Load a fixed-size field containing a length and a string.
 */
std::string loadName (File& file, int size) {

	std::unique_ptr<unsigned char[]> buffer(file.loadBlock(size));
	int length = std::min<int>(buffer[0], size - 1);

	return std::string(reinterpret_cast<char*>(buffer.get()) + 1, length);

}


/**
 * Load the sprite at the current position in the file.
 *
 * @param sprite Sprite to receive the picture
 * @param cols Width, already loaded
 * @param skip Whether to ignore the picture
 */
void loadSprite (File& file, SpriteFrame& sprite, uint16_t cols, bool skip) {

	uint16_t rows = file.loadShort();
	uint16_t size = file.loadShort();
	uint16_t rowTableSize = file.loadShort();
	uint16_t planeSize = file.loadShort();

	// The size counts in collisions, even if the picture is ignored
	sprite.cols = cols;
	sprite.rows = rows;

	if (planeSize == UNMASKED) {

		// Four planes of every fourth pixel

		if (skip) {

			file.seek(size * 4, false);

			return;

		}

		std::unique_ptr<unsigned char[]> planes(file.loadBlock(size * 4));

		sprite.pixelRows = rows;
		sprite.pixels.assign(cols * 4 * rows, SPRITE_KEY);

		for (int i = 0; i < std::min(cols * rows, +size); i++)
			for (int plane = 0; plane < 4; plane++)
				sprite.pixels[(i * 4) + plane] = planes[(plane * size) + i];

		return;

	}

	file.seek(rowTableSize, false);

	if (skip) {

		file.seek(size + (planeSize * 4), false);

		return;

	}

	// A mask for each group of four pixels, then planes containing only groups that are not completely transparent

	std::unique_ptr<unsigned char[]> mask(file.loadBlock(size));
	std::unique_ptr<unsigned char[]> planes(file.loadBlock(planeSize * 4));
	int source = 0;

	sprite.pixelRows = cols? size / cols: 0;
	sprite.pixels.assign(size * 4, SPRITE_KEY);

	for (int i = 0; i < size; i++) {

		if (!mask[i]) continue;

		if (source >= planeSize) break;

		for (int plane = 0; plane < 4; plane++)
			if (mask[i] & (1 << plane)) sprite.pixels[(i * 4) + plane] = planes[(plane * planeSize) + source];

		source++;

	}

}

} // namespace


/**
 * Load the sprites used by the level: those common to all levels, replaced or supplemented by those of its world.
 */
void LevelData::loadSprites () {

	File common("MAINCHAR.000", PATH_TYPE_GAME);
	std::unique_ptr<char[]> fileName(createFileName("SPRITES", world));
	File special(fileName.get(), PATH_TYPE_GAME);

	for (SpriteFrame& sprite: sprites) sprite = SpriteFrame();

	int count = std::min<int>(special.loadShort(), SPRITES);

	for (int i = 0; i < count; i++) sprites[i].offsetX = special.loadChar();
	for (int i = 0; i < count; i++) sprites[i].offsetY = special.loadChar();

	int commonCount = std::min<int>(common.loadShort(), SPRITES);

	for (int i = 0; i < commonCount; i++) {

		uint16_t cols = common.loadShort();

		if (cols != NO_FRAME)
			loadSprite(common, sprites[i], cols,
				(sprites[i].offsetX == OTHER_FILE) && (sprites[i].offsetY == OTHER_FILE));

	}

	for (int i = 0; i < count; i++) {

		uint16_t cols = special.loadShort();

		if (cols != NO_FRAME) loadSprite(special, sprites[i], cols, false);

	}

	sprites[BLANK_SPRITE] = SpriteFrame();
	sprites[BLANK_SPRITE].cols = 8;
	sprites[BLANK_SPRITE].rows = 32;

	// Adjust the animations to the available sprites

	for (int i = 0; i < BLOCK_ANIM; i++) {

		AnimDef& anim = anims[i];

		for (int j = 0; j < AnimDef::FRAMES; j++) {

			if (anim.frames[j] > count) {

				anim.frames[j] = NO_SPRITE;

			} else {

				anim.offsetX[j] += sprites[anim.frames[j]].offsetX;
				anim.offsetY[j] += sprites[anim.frames[j]].offsetY;

			}

		}

	}

}


/**
 * Correct the animations.
 */
void LevelData::prepareAnims () {

	AnimDef& block = anims[BLOCK_ANIM];

	memset(&block, 0, sizeof(AnimDef));
	block.count = 1;
	block.frames[0] = block.frames[2] = BLANK_SPRITE;

	for (int i = 0; i < BLOCK_ANIM; i++) {

		AnimDef& anim = anims[i];

		if (anim.footOffset == 0) anim.footOffset = DEFAULT_FOOT;
		if (anim.count > AnimDef::FRAMES) anim.count = AnimDef::FRAMES;
		if (anim.next >= BLOCK_ANIM) anim.next = 0;

	}

}


/**
 * Adjust the events to the difficulty and set their initial state.
 */
void LevelData::prepareEvents (int difficulty) {

	for (int i = 1; i < EVENTS - 1; i++) {

		EventDef& event = events[i];

		if ((event.modifier == MOD_BOSS) && (difficulty >= 1) && (difficulty <= 3))
			event.hitPoints += 10 + (difficulty * 10);

		if ((event.modifier != MOD_WIND) && (event.kind != KIND_TUBE_OPEN) && (event.kind != KIND_TUBE_CLOSED) &&
			(event.facing == 0)) event.facing = -1;

		if ((difficulty == 3) && (event.modifier == MOD_ENEMY) && (event.hitPoints > 0)) event.hitPoints++;

		event.animFrame = event.animTimer = event.moveTimer = 0;
		event.eventNo = i;
		if (event.inFront) event.inFront = 0x80;

		if (event.kind == KIND_SCENERY) event.walkL = event.walkR = BLOCK_ANIM;

		// Springs can be touched even in frames that are not visible
		if ((event.kind == KIND_SPRING) && (event.modifier == MOD_SPRING))
			for (int j = 0; j < AnimDef::FRAMES; j++)
				for (uint8_t animNo: {event.walkL, event.walkR})
					if ((animNo < ANIMS) && (anims[animNo].frames[j] == NO_SPRITE))
						anims[animNo].frames[j] = BLANK_SPRITE;

	}

}


/**
 * Load a level and its sprites.
 *
 * @param newWorld World number
 * @param newLevel Level number
 * @param difficulty Difficulty (0 - 3)
 *
 * @return Error code
 */
int LevelData::load (int newWorld, int newLevel, int difficulty) {

	std::unique_ptr<char[]> fileName(createFileName("LEVEL", newLevel, newWorld));

	try {

		File file(fileName.get(), PATH_TYPE_GAME);

		world = newWorld;
		number = newLevel;

		file.seek(HEADER_SIZE, true);

		loadRLE(file, map.data(), MAP_COLS * MAP_ROWS);
		loadRLE(file, blockFlags.data(), 256);
		loadRLE(file, blockMask, 2048);
		memset(blockMask[254], 0, 8);
		memset(blockMask[255], 0xFF, 8);
		loadRLE(file, paths[0], PATHS * PATH_POINTS);
		memset(events, 0, sizeof(events));
		loadRLE(file, events, sizeof(EventDef) * (EVENTS - 1));
		file.skipRLE(); // Event names
		loadRLE(file, anims, sizeof(AnimDef) * BLOCK_ANIM);
		file.skipRLE(); // Animation names

		file.seek(0x99, false);

		for (uint16_t& rate: soundRates) rate = file.loadShort();
		for (std::string& sound: sounds) sound = loadName(file, 9);

		music = loadName(file, 13);
		introScene = loadName(file, 13);
		endScene = loadName(file, 13);

		file.seek(0x27, false);

		startX = file.loadShort() * 8;
		startY = file.loadShort() * 32;
		nextLevel = file.loadChar();
		nextWorld = file.loadChar();
		jumpPower = loadSigned(file);
		file.loadShort(); // Time limit, replaced by the difficulty's
		waterLevel = loadSigned(file);
		idleLimit = file.loadShort();
		birdShot = file.loadChar();

		if (waterLevel > 0x7FF) waterLevel = NO_WATER;

		loadRLE(file, heroAnims[0], 4 * HERO_ANIMS);

		sparkAnim = file.loadChar();
		bossBarAnim = file.loadChar();
		file.seek(2, false);

		loadRLE(file, shotTypes, sizeof(shotTypes));
		file.skipRLE(); // Shot names

		// Turn gravity values into class bits
		for (ShotType& type: shotTypes)
			for (uint8_t& mode: type.mode)
				if (mode != 4) mode = (mode & 3) << 6;

		theme = file.loadChar();
		kind = file.loadChar();
		skyOrb = file.loadChar();
		deathFade = file.loadChar();
		soundJump = file.loadChar();
		soundHurt = file.loadChar();
		soundBored = file.loadChar();
		file.loadChar();
		soundPush = file.loadChar();
		soundTally = file.loadChar();
		soundLevelDone = file.loadChar();
		file.loadChar();
		soundBirdLost = file.loadChar();
		soundBonusWarp = file.loadChar();
		file.seek(2, false);
		specialShot = file.loadChar() % SHOT_TYPES;
		shieldAnim = file.loadChar();
		boardAnimL = file.loadChar();
		boardAnimR = file.loadChar();
		birdAnimL = file.loadChar();
		birdAnimR = file.loadChar();
		file.loadChar();
		slideMode = file.loadChar();
		singleShieldAnim = file.loadChar();

		birdShot %= SHOT_TYPES;

		file.skipRLE(); // Editor data

		file.seek(5, false); // Unused, and a checksum

		for (int& total: enemies) {

			total = loadSigned(file);
			if (total < 0) total = UNLIMITED;

		}

		items = loadSigned(file);
		tileSet = loadName(file, 6);
		if (tileSet == "9.999") tileSet = "999"; // The world's own

		// Plain backgrounds have no areas without sky
		if (theme == 0)
			for (uint16_t& tile: map) tile &= 0x7FFF;

		prepareAnims();
		loadSprites();
		prepareEvents(difficulty);

	} catch (int e) {

		return e;

	}

	return E_NONE;

}

} // namespace jj1
