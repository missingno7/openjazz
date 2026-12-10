
/**
 *
 * @file jj1sim.cpp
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
 * The frame of the level simulation: starting a level, the order of a pass, camera, level end and panel.
 *
 */


#include "jj1sim.h"

#include "io/log.h"
#include "util.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>


namespace jj1 {

namespace {

// The clock of 70 Hz, relative to passes
constexpr uint32_t CLOCK_STEP = 70 * 800 * 527;
constexpr uint32_t CLOCK_SECOND = 25175000;
constexpr int      TICKS_PER_SECOND = 69; ///< Of the level time

constexpr int MAX_TIME = 599;
constexpr int SCROLL_MAX_Y = 0x759;
constexpr int SCROLL_MAX_COL = 0x7AB;
constexpr int PLAYER_VIEW_X = 0x92; ///< Where the camera keeps the player
constexpr int PLAYER_VIEW_Y = 0x4E;

// Tiles around the view in which events are started
constexpr int WINDOW_LEFT = 4, WINDOW_RIGHT = 12, WINDOW_TOP = 2, WINDOW_BOTTOM = 8;


int approach (int value, int target, int step) {

	if (value < target) return std::min(value + step, target);

	return std::max(value - step, target);

}


int limit (int value, int max) {

	return std::max(-max, std::min(value, max));

}

} // namespace


Sim::Sim () {

	memset(map, 0, sizeof(map));
	memset(blockMask, 0, sizeof(blockMask));
	memset(blockPicture, 0, sizeof(blockPicture));
	memset(events, 0, sizeof(events));
	memset(spawned, 0, sizeof(spawned));
	memset(heroAnims, 0, sizeof(heroAnims));
	memset(actors, 0, sizeof(actors));
	memset(actorUsed, 0, sizeof(actorUsed));
	memset(actorHitTimer, 0, sizeof(actorHitTimer));
	memset(shots, 0, sizeof(shots));
	memset(effects, 0, sizeof(effects));
	memset(sparks, 0, sizeof(sparks));
	memset(sparkles, 0, sizeof(sparkles));
	memset(bridges, 0, sizeof(bridges));
	memset(birds, 0, sizeof(birds));
	memset(heroTrail, 0, sizeof(heroTrail));

}


/**
 * Generate a random number, like Borland Pascal.
 *
 * @param range Number of possible results
 *
 * @return Random number from 0 to range - 1
 */
int Sim::random (int range) {

	randomSeed = (randomSeed * 0x08088405u) + 1;

	return static_cast<int>((static_cast<uint64_t>(randomSeed) * static_cast<uint16_t>(range)) >> 32);

}


/**
 * Set the state of the player at the start of a game.
 */
void Sim::newGame () {

	worldCount = 0;
	lastWorld = NO_WORLD;
	bonusMap = -1;
	resetPlayer();

}


/**
 * Take everything from the player, at the beginning of a game or when continuing after its end.
 */
void Sim::resetPlayer () {

	cheated = false;
	memset(ammo, 0, sizeof(ammo));
	fastFire = false;
	fireInterval = 10;
	weapon = WEAPON_BLASTER;
	score = 0;
	lives = 3;
	energy = maxEnergy = 32;
	speedBoost = 0;
	singleShield = false;
	shieldHits = 0;
	for (Bird& bird: birds) bird.state = 0;
	flyMode = FLY_NONE;

}


/**
 * Load and start a level.
 *
 * @param fileName Name of the level file
 * @param pathType Where to look for it
 *
 * @return Error code
 */
int Sim::startLevel (const char* fileName, int pathType) {

	int error = level.load(fileName, pathType, difficulty);

	if (error < 0) return error;

	std::copy(level.map.begin(), level.map.end(), map);

	// Plain backgrounds have no areas without sky
	if (level.theme == THEME_PLAIN)
		for (uint16_t& tile: map) tile &= 0x7FFF;

	memcpy(blockMask, level.blockMask, sizeof(blockMask));
	memcpy(events, level.events, sizeof(events));
	memcpy(heroAnims, level.heroAnims[0], sizeof(heroAnims));

	for (int i = 0; i < 256; i++) blockPicture[i] = (i < SAVED_BLOCKS)? i: 0;

	memset(actorUsed, 0, sizeof(actorUsed));
	memset(spawned, 0, sizeof(spawned));
	memset(shots, 0, sizeof(shots));
	memset(sparks, 0, sizeof(sparks));
	memset(effects, 0, sizeof(effects));
	memset(savedBlockUsed, 0, sizeof(savedBlockUsed));
	drawQueue.clear();

	newWorld = (level.world != lastWorld);
	if (newWorld) worldCount++;
	lastWorld = level.world;

	nextLevel = level.nextLevel;
	nextWorld = level.nextWorld;
	jumpPower = savedJumpPower = level.jumpPower;
	waterLevel = waterBase = waterTarget = level.waterLevel;

	// Player

	playerCol = level.startX;
	playerX = playerCol * 4;
	playerY = level.startY;
	speedX = speedY = 0;
	jumpSpeed = 0;
	facingRight = true;
	deathTimer = 0;
	energy = 32;
	invincibleTime = 0;
	speedBoost = 0;
	flyMode = FLY_NONE;
	singleShield = false;
	idleTimer = 0;
	hurt = false;
	knockedBack = false;
	onBridge = false;
	lastShotTick = 0;
	for (Bird& bird: birds) bird.shotTick = 0;
	enemyInRange = false;

	// Camera

	scrollCol = level.startX;
	scrollX = scrollCol * 4;
	scrollY = std::max(level.startY - PLAYER_VIEW_Y, 0);
	ringPos = RING_FIRST;
	cameraMode = CAMERA_FOLLOW;
	lookCounter = 0;
	shakeX = shakeY = 0;
	scrollHistory[0] = scrollHistory[1] = 0;
	scrollHistoryPos = 0;

	checkpointX = playerX;
	checkpointY = playerY;
	checkpointCamX = scrollX;
	checkpointCamY = scrollY;

	// Level

	result = RESULT_NONE;
	levelEndTimer = 0;
	bonusWarp = false;
	itemsCollected = 0;
	enemiesKilled = 0;
	timeBonus = 0;
	tick = 0;
	respawnTimer = 0;
	flashTimer = 0;
	warping = false;

	switch (difficulty) {

		case EASY:

			maxSpeedX = 8;
			maxSpeedY = 7;
			maxEnergy = 32;
			timeLimit = 600;

			break;

		case NORMAL:

			maxSpeedX = 10;
			maxSpeedY = 8;
			maxEnergy = 24;
			timeLimit = 480;

			break;

		default:

			maxSpeedX = 12;
			maxSpeedY = 8;
			maxEnergy = 16;
			timeLimit = (difficulty == HARD)? 360: 240;

			break;

	}

	timeLeft = timeLimit;
	energy = std::min(energy, maxEnergy);

	panel = Panel();
	panel.score = score;
	panel.ammo = weapon? ammo[weapon]: 0;
	panel.icon = weapon;
	panel.iconRows = Panel::ICON_ROWS;
	updateEnergyBar();

	if (!macro) showMessage("GET READY");

	initTileWindow();
	randomSeed = 0;

	return E_NONE;

}


/**
 * Play recorded input in the next level.
 *
 * @param data The recording. It must be kept until it has been played
 * @param length Length of the recording
 * @param initialX Horizontal direction (-1, 0 or 1) pressed before the start of the recording
 */
void Sim::startMacro (const uint8_t* data, int length, int initialX) {

	macro = data;
	macroLength = length;
	macroPos = 0;
	padX = initialX;
	padY = 0;
	padFire = padJump = padSwap = false;

}


/**
 * End the level, soon.
 *
 * @param newResult How the level ends
 * @param timer New value of levelEndTimer
 */
void Sim::endLevel (LevelResult newResult, int timer) {

	result = newResult;
	levelEndTimer = timer;

}


/**
 * Advance the simulation by one pass.
 *
 * @param controls Input
 */
void Sim::pass (const Controls& controls) {

	keys = controls;
	drawQueue.clear();

	updateClock();

	// The first part of the pass

	updateTimers();
	updateWater();
	probeSurroundings();
	handleInput();
	handleIdling();
	applyWind();
	moveX();
	moveY();
	playerCol = static_cast<uint16_t>(playerX) >> 2;
	updateActors();
	chooseHeroAnim();
	ridePlatform();
	updateCamera();

	// This is the moment at which the original shows another page of video memory

	frameParity ^= 1;
	scroll();
	playerCol = static_cast<uint16_t>(playerX) >> 2;
	windowCol = scrollCol >> 3;
	windowRow = static_cast<uint16_t>(scrollY) >> 5;
	tick++;
	gravityTick = (tick & 3)? 0: 1;
	if (levelEndTimer > 0) levelEndTimer++;

	// The second part

	updateTileWindow();
	updateHero();
	if ((cameraMode < CAMERA_TALLY) && (deathTimer == 0)) collideWithActors();
	updateShots();
	updateSparks();
	updateEffects();
	updatePanel();
	updatePresentation();

}


/**
 * Advance the timer of 70 Hz, and count the level time down.
 */
void Sim::updateClock () {

	clockFraction += CLOCK_STEP;

	while (clockFraction >= CLOCK_SECOND) {

		clockFraction -= CLOCK_SECOND;
		clock++;
		subSecond--;

		if (subSecond <= 0) {

			timeLeft--;
			subSecond = TICKS_PER_SECOND;

		}

	}

}


/**
 * Return the player to the game after a death, or a warp.
 */
void Sim::updateTimers () {

	if (respawnTimer > 0) {

		respawnTimer--;

		if (respawnTimer == 0) {

			playerX = checkpointX;
			playerCol = static_cast<uint16_t>(playerX) >> 2;
			playerY = checkpointY;
			scrollX = checkpointCamX;
			scrollCol = scrollX >> 2;
			scrollY = checkpointCamY;
			shakeX = shakeY = 0;
			initTileWindow();
			output->fadeIn(0x1F);
			timeLeft = timeLimit;
			invincibleTime = 0x78;
			hurtTimer = 0x79;

		}

	} else if (flashTimer > 0) {

		flashTimer--;

		if (flashTimer == 0) {

			if (warping) {

				playerX = warpX;
				playerCol = static_cast<uint16_t>(playerX) >> 2;
				playerY = warpY;
				scrollX = playerX - PLAYER_VIEW_X;
				scrollCol = scrollX >> 2;
				scrollY = playerY - PLAYER_VIEW_Y;
				initTileWindow();
				warping = false;
				invincibleTime = 0x78;
				hurtTimer = 0x79;

			}

			output->fadeIn(0x1F);

		}

	}

}


/**
 * Raise or lower the water.
 */
void Sim::updateWater () {

	waterBase = approach(waterBase, waterTarget, 2);

}


/**
 * Decide how far to scroll the view.
 */
void Sim::updateCamera () {

	if ((shakeFrames > 0) && ((tick & 3) == 0)) {

		shakeFrames--;
		shakeX = random(20) - 10;
		shakeY = random(20) - 10;

	}

	if (cameraMode == CAMERA_FOLLOW) {

		// Horizontally, keep the player in the middle

		int target = static_cast<uint16_t>(scrollX + PLAYER_VIEW_X);

		scrollRequestX = playerX - target + shakeX;

		if (playerX == target) scrollRequestX = speedX + shakeX;
		else if (playerX < target) scrollRequestX = std::max(scrollRequestX, static_cast<int16_t>(-maxSpeedX));
		else scrollRequestX = std::min(scrollRequestX, maxSpeedX);

		// Vertically, keep the player in a zone of 3 pixels

		target = scrollY + PLAYER_VIEW_Y - lookOffset;
		if (level.kind == 3) target += 0x1E;
		else if (level.kind > 3) target += 0x32;

		if (playerY < target) {

			if (playerY >= 0) scrollRequestY = playerY - target + shakeY;
			scrollRequestY = std::max(scrollRequestY, static_cast<int16_t>(-maxSpeedY));

		} else if (playerY > target + 2) {

			scrollRequestY = playerY - (target + 2) + shakeY;
			scrollRequestY = std::min(scrollRequestY, maxSpeedY);

		} else scrollRequestY = speedY + shakeY;

		shakeX = approach(shakeX, 0, 1);
		shakeY = approach(shakeY, 0, 1);

		// Smooth the vertical movement

		scrollHistory[scrollHistoryPos] = scrollRequestY;
		scrollRequestY = ((scrollRequestY / 2) + scrollHistory[0] + scrollHistory[1]) / 2;
		scrollHistory[scrollHistoryPos] = scrollRequestY;
		scrollHistoryPos ^= 1;

	} else {

		lookOffset = 0;
		lookCounter = 0;
		scrollRequestX = 0;
		scrollRequestY = 0;

		if (cameraMode == CAMERA_GLIDE) {

			int distanceX = cameraTargetX - scrollX;
			int distanceY = cameraTargetY - scrollY;

			if (abs(distanceX) > 1) scrollRequestX = limit(distanceX, 2);
			if (abs(distanceY) > 1) scrollRequestY = limit(distanceY, 2);
			if ((abs(distanceX) <= 1) && (abs(distanceY) <= 1)) cameraMode = CAMERA_TALLY;

		}

	}

}


/**
 * Scroll the view.
 *
 * The original scrolls by moving its display start through a ring of three pages of video memory, of which every other
 * frame shows one. When it wraps around the end of a page, the game toggles frameParity another time, and things that
 * happen in every second frame get out of step. So the position in video memory is part of the rules.
 */
void Sim::scroll () {

	int wrapped = 0;

	scrollDX = scrollRequestX;
	scrollDY = scrollRequestY;

	while ((scrollRequestY > 0) && (scrollY < SCROLL_MAX_Y)) {

		scrollY++;
		scrollRequestY--;
		ringPos += RING_ROW;

		if (ringPos > RING_LAST) {

			ringPos -= RING_SIZE;
			wrapped = 1;

		}

	}

	while ((scrollRequestY < 0) && (scrollY > 0)) {

		scrollY--;
		scrollRequestY++;
		ringPos -= RING_ROW;

		if (ringPos < RING_FIRST) {

			ringPos += RING_SIZE;
			wrapped = 1;

		}

	}

	while ((scrollRequestX < 0) && (scrollX > 0)) {

		if ((scrollX & 3) == 0) {

			scrollCol--;
			ringPos--;

			if (ringPos < RING_FIRST) {

				ringPos += RING_SIZE;
				wrapped ^= 1;

			}

		}

		scrollX--;
		scrollRequestX++;

	}

	while ((scrollRequestX > 0) && (scrollCol < SCROLL_MAX_COL)) {

		if ((scrollX & 3) == 3) {

			scrollCol++;
			ringPos++;

			if (ringPos > RING_LAST) {

				ringPos -= RING_SIZE;
				wrapped ^= 1;

			}

		}

		scrollX++;
		scrollRequestX--;

	}

	scrollDX -= scrollRequestX;
	scrollDY -= scrollRequestY;

	frameParity ^= wrapped;

}


/**
 * Start the events in and around the view.
 */
void Sim::initTileWindow () {

	windowCol = windowPrevCol = scrollCol >> 3;
	windowRow = windowPrevRow = static_cast<uint16_t>(scrollY) >> 5;

	for (int col = windowCol - WINDOW_LEFT; col <= windowCol + WINDOW_RIGHT; col++)
		for (int row = windowRow - WINDOW_TOP; row <= windowRow + WINDOW_BOTTOM; row++)
			activateTile(col, row);

}


/**
 * Start the events in tiles that have come near the view. Also, hurt a player touching spikes.
 */
void Sim::updateTileWindow () {

	if ((invincibleTime == 0) && (playerY > 0)) {

		const int left = (playerX + 10) >> 5, right = (playerX + 20) >> 5;
		const int top = playerY >> 5, bottom = (playerY + 27) >> 5;

		if ((eventAt(left, top) == EVENT_SPIKES) || (eventAt(right, top) == EVENT_SPIKES) ||
			(eventAt(right, bottom) == EVENT_SPIKES) || (eventAt(left, bottom) == EVENT_SPIKES)) hurtHero();

	}

	if (windowCol != windowPrevCol) {

		if (scrollDX != 0)
			for (int row = windowRow - WINDOW_TOP; row <= windowRow + WINDOW_BOTTOM; row++)
				activateTile((scrollDX < 0)? windowCol - WINDOW_LEFT: windowCol + WINDOW_RIGHT, row);

		windowPrevCol = windowCol;

	}

	if (windowRow != windowPrevRow) {

		if (scrollDY != 0)
			for (int col = windowCol - WINDOW_LEFT; col <= windowCol + WINDOW_RIGHT; col++)
				activateTile(col, (scrollDY < 0)? windowRow - WINDOW_TOP: windowRow + WINDOW_BOTTOM);

		windowPrevRow = windowRow;

	}

}


/**
 * Start a tile's event, if it has one to be started.
 *
 * @param col Column of tiles
 * @param row Row of tiles
 */
void Sim::activateTile (int col, int row) {

	if ((col < 0) || (col >= MAP_COLS) || (row < 0) || (row >= MAP_ROWS)) return;

	int eventNo = eventAt(col, row);

	if ((eventNo == 0) || (eventNo >= EVENT_ONE_WAY)) return;

	const EventDef& event = events[eventNo];

	bool wanted = event.difficulty <= difficulty;

	if ((event.difficulty == 3) && (difficulty == EASY)) wanted = true;
	if ((event.difficulty == 4) && (difficulty == NORMAL)) wanted = true;
	if ((event.difficulty == 5) && (difficulty < HARD)) wanted = true;

	if (!wanted) return;

	switch (event.kind) {

		case KIND_WIND_ZONE:
		case KIND_TUBE_OPEN:
		case KIND_TUBE_CLOSED:
		case KIND_XRAY:
		case KIND_MERGE_TILE:

			return; // The tile itself acts

	}

	if (spawned[cell(col, row)]) return;

	int number = std::find(actorUsed, actorUsed + ACTORS, false) - actorUsed;

	if (number >= ACTORS) return;

	int slot = 0;

	if (event.kind == KIND_SCENERY) {

		slot = std::find(savedBlockUsed, savedBlockUsed + 16, false) - savedBlockUsed;

		// The original corrupts memory at this point, but no level has so many destructible tiles in a place
		if (slot >= 16) return;

	}

	spawned[cell(col, row)] = 1;
	actorUsed[number] = true;

	Actor& actor = actors[number];

	static_cast<EventDef&>(actor) = event;
	actor.startX = col;
	actor.startY = row;
	actor.orgX = col << 3;
	actor.orgY = row << 5;
	actor.x = actor.orgX;
	actor.y = actor.orgY;

	const AnimDef& anim = level.anims[actor.walkL % ANIMS];

	if (event.kind == KIND_SCENERY) {

		// Give the tile a block of its own

		uint16_t& tile = map[cell(col, row)];

		savedBlockUsed[slot] = true;
		actor.block.slot = slot;
		actor.block.ownTile = tile & 0xFF;
		blockPicture[SAVED_BLOCKS + slot] = blockPicture[actor.block.ownTile];
		memcpy(blockMask[SAVED_BLOCKS + slot], blockMask[actor.block.ownTile], 8);
		tile = (tile & 0xFF00) | (SAVED_BLOCKS + slot);

	} else if (event.kind == KIND_BRIDGE) {

		actor.y += 32 - anim.footOffset;
		startBridge(actor);

	} else {

		platformActor = number;
		actor.animFrame = random(31); // Not wrapped to the length of the animation yet
		actor.y += 32 - anim.footOffset;

	}

}


/**
 * Complete the level: calculate the bonuses and begin the final camera movement.
 *
 * @param camX Horizontal position of the final view
 * @param camY Vertical position of the final view
 */
void Sim::startLevelEnd (int camX, int camY) {

	cameraTargetX = std::max(camX, 0);
	cameraTargetY = std::max(camY, 0);
	cameraMode = CAMERA_GLIDE;
	tallyTicks = 0;
	enemyPercentShown = itemPercentShown = 0;

	int enemies = level.enemies[std::min<int>(difficulty, HARD)];

	// The products wrap before division, unsigned for enemies and signed for items.
	enemyPercent = (enemies > 0)? static_cast<uint16_t>(enemiesKilled * 100) / enemies: 0;
	itemPercent = (level.items > 0)? static_cast<int16_t>(itemsCollected * 100) / level.items: 0;

	perfectBonus = 0;

	for (int16_t* percent: {&enemyPercent, &itemPercent}) {

		if (*percent >= 100) {

			*percent = 100;
			perfectBonus += 1000;

		}

	}

	timeBonus = (timeLeft > 540)? 1000: (timeLeft / 60) * 100;

}


/**
 * Show a message for a second.
 */
void Sim::showMessage (const char* text) {

	message = text;
	messageY = 0x53;
	messageTimer = 0x1E;

}


/**
 * Move or hide the message.
 */
void Sim::updateMessage () {

	if (macro || (messageY <= -20) || (messageTimer == 0xFF)) return;

	messageTimer -= frameParity;
	if (messageTimer < 0) messageY += messageTimer;
	if (messageY < -19) messageY = -20;

}


/**
 * Count bonuses.
 */
void Sim::updateTally () {

	bool changed = false;

	tallyTicks++;
	tallyPhase++;

	if (tallyPhase <= 2) return;

	tallyPhase = 0;

	for (int16_t* bonus: {&timeBonus, &perfectBonus}) {

		if (*bonus > 0) {

			int step = (*bonus > 50)? 10: 1;

			*bonus -= step;
			score += step;
			changed = true;

		}

	}

	if (enemyPercentShown < enemyPercent) {

		enemyPercentShown += (enemyPercent - 5 > enemyPercentShown)? 5: 1;
		changed = true;

	}

	if (itemPercentShown < itemPercent) {

		itemPercentShown += (itemPercent - 5 > itemPercentShown)? 5: 1;
		changed = true;

	}

	if (changed) {

		output->playSound(level.soundTally);

	} else if (tallyTicks > 0xB4) {

		output->playSound(bonusWarp? level.soundBonusWarp: level.soundLevelDone);
		cameraMode = CAMERA_DONE;
		endLevel(bonusWarp? RESULT_BONUS: RESULT_DONE, 0x28);
		output->fadeTo(0x1F, 0, 0, 0);

	}

}


/**
 * Skip the rest of the tally.
 */
void Sim::finishTally () {

	score += std::max<int>(timeBonus, 0) + std::max<int>(perfectBonus, 0);
	timeBonus = std::min<int>(timeBonus, 0);
	perfectBonus = 0;
	enemyPercentShown = std::max(enemyPercentShown, enemyPercent);
	itemPercentShown = std::max(itemPercentShown, itemPercent);

	cameraMode = CAMERA_DONE;
	endLevel(bonusWarp? RESULT_BONUS: RESULT_DONE, 0x28);
	if (bonusWarp) output->playSound(level.soundBonusWarp);
	output->fadeTo(0x1F, 0, 0, 0);
	output->playSound(level.soundLevelDone);

}


/**
 * Make the numbers shown in the panel follow the real ones.
 */
void Sim::updatePanel () {

	if ((cameraMode == CAMERA_FOLLOW) && (respawnTimer == 0) && (timeLeft > MAX_TIME)) timeLeft = MAX_TIME;

	if (panel.score > score) {

		// Overshoots, then counts up again
		panel.score -= (panel.score + 10 > score)? 10: 1;

	} else if (frameParity && (panel.score < score)) {

		panel.score += (panel.score + 50 < score)? 50: 1;

	}

	if (weapon == WEAPON_BLASTER) {

		panel.ammo = 0;

	} else {

		ammo[weapon] = std::min<int>(ammo[weapon], 999);
		panel.ammo = approach(panel.ammo, ammo[weapon], 2);

	}

	// The weapon's picture slides in. If there is no other weapon to change to, it sparkles instead.

	if (panel.icon > 0xF1) {

		panel.icon--;

		if ((panel.iconRows < Panel::ICON_ROWS) || (panel.icon <= 0xF1)) {

			panel.icon = weapon;
			panel.iconRows = Panel::ICON_ROWS;

		} else {

			panel.sparkleA = random(0x3F80);
			panel.sparkleB = random(0x4E20);

		}

	} else if (panel.iconRows == -1) {

		panel.sparkleA = random(0x3F80);
		panel.sparkleB = random(0x4E20);
		panel.icon = 0xFF;
		panel.iconRows = 30;

	} else if (panel.icon != weapon) {

		panel.icon = weapon;
		panel.iconRows = 0;

	} else if (panel.iconRows < Panel::ICON_ROWS) {

		panel.iconRows++;

	}

	if (frameParity) updateEnergyBar();

}


/**
 * Make the energy bar follow the player's energy.
 */
void Sim::updateEnergyBar () {

	static constexpr int lengths[3][5] = {{0x0A, 0x14, 0x25, 0x32, 0x3F}, {0x0F, 0x1F, 0x2F, 0x3F}, {0x15, 0x2A, 0x3F}};
	static constexpr int colours[] = {0x18, 0x11, 0x50, 0x20};

	const int row = std::min<int>(difficulty, HARD);
	const int full = maxEnergy / 8;
	int length = 0;

	panel.energyColour = 0;

	if (energy >= 0) {

		int units = std::min(energy / 8, full);

		length = lengths[row][units];
		panel.energyColour = units? colours[full - units]: 0x20 + (tick & 0xF);

	}

	panel.energy = approach(panel.energy, length, 1);

}


/**
 * Update what does not affect the game, or not much: sparkles, the birds, the boss' energy bar, messages and waves.
 */
void Sim::updatePresentation () {

	if (level.kind == 1)
		drawQueue.push_back({static_cast<int16_t>(scrollCol + 0x40), static_cast<int16_t>(scrollY + 0x14),
			static_cast<int16_t>(level.skyOrb + (scrollX & 3)), 0, 0, DrawItem::SKY_ORB, 0});

	updateSparkles();

	for (int i = 0; i < BIRDS; i++) if (birds[i].state != 0) updateBird(i);

	if (bossEnergy > 0) {

		if ((bossBarFrame == 0) && (actorHitTimer[bossActor] > 1)) bossBarFrame = 1;

		queueAnim(level.bossBarAnim, scrollCol + 0x46, scrollY + 0x8C - bossEnergy, bossBarFrame, scrollX & 3,
			DrawItem::IN_FRONT);

		if (bossBarFrame > 0) {

			bossBarFrame++;
			if (bossBarFrame > level.anims[level.bossBarAnim % ANIMS].count) bossBarFrame = 0;

		}

	}

	if (cameraMode == CAMERA_TALLY) updateTally();
	else updateMessage();

	if (level.hasWater()) waterLevel = waterBase + sinMul(15, tick << 3) + 16;

}


/**
 * Apply a cheat.
 */
void Sim::cheat (Cheat number) {

	cheated = true;

	switch (number) {

		case CHEAT_GUNS:

			fireInterval = 6;
			fastFire = true;
			ammo[WEAPON_TOASTER] = ammo[WEAPON_ROCKET] = ammo[WEAPON_LAUNCHER] = 100;
			ammo[WEAPON_TNT] = 5;
			weapon = WEAPON_TOASTER;
			showMessage("BIG GUN");
			output->fadeTo(0xF, 0, 0x3F, 0);
			flashTimer = 0xF;

			break;

		case CHEAT_INVINCIBLE:

			energy = maxEnergy;
			hurtTimer = 0;

			if (invincibleTime == 0) {

				invincibleTime = 0x1770;
				output->fadeTo(0xF, 0, 0x3F, 0);
				flashTimer = 0xF;

			} else invincibleTime = 0;

			break;

		case CHEAT_SPEED:

			if (speedBoost == 0) {

				output->fadeTo(0xF, 0, 0x3F, 0x3F);
				flashTimer = 0xF;
				speedBoost = SPEED_FOREVER;

			} else speedBoost = 0;

			output->setFastMusic(speedBoost != 0);

			break;

		case CHEAT_BOARD:

			if (flyMode == FLY_BOARD) {

				dropBoard();

			} else {

				output->fadeTo(0xF, 0, 0x3F, 0);
				flashTimer = 0xF;
				if (flyMode == FLY_NONE) flyMode = FLY_BOARD;

			}

			break;

		case CHEAT_SHIELD:

			if (singleShield) {

				shieldHits = 4;
				singleShield = false;

			} else if (shieldHits > 0) shieldHits = 0;
			else singleShield = true;

			break;

		case CHEAT_HARD_ENEMIES:

			output->fadeTo(0x1F, 0x3F, 0, 0);
			flashTimer = 0x1F;

			for (int i = 1; i < EVENTS - 1; i++) {

				events[i].moveDelay = 0;
				if (events[i].hitPoints > 0) events[i].hitPoints += 10;

			}

			break;

		case CHEAT_BONUS:

			output->playSound(level.soundBonusWarp);
			bonusWarp = true;
			output->fadeTo(0xF, 0x3F, 0x3F, 0);
			flashTimer = 0xA;

			break;

		case CHEAT_DIE:

			lives++;
			die();

			break;

		case CHEAT_BIRD:

			if (Bird* bird = newBird()) {

				bird->trailPos = 0;

				for (int i = 0; i < TRAIL; i++)
					bird->trail[i] = {playerX, static_cast<int16_t>(playerY + ((TRAIL - 1 - i) * 2))};

			} else for (Bird& other: birds) other.state = 0;

			break;

		case CHEAT_SKIP_LEVEL:

			if (levelEndTimer == 0) {

				endLevel(RESULT_SKIPPED, 0x32);
				output->fadeTo(0xF, 0, 0, 0);

			}

			break;

		case CHEAT_WARP:

			for (int i = 1; i <= 1001; i++) {

				warpX = random(0xFF);
				warpY = random(0x3C);

				if (eventAt(warpX, warpY) == 1) {

					// The last two attempts stop the search without warping.
					if (i < 1000) {

						warpX <<= 5;
						warpY <<= 5;
						warping = true;
						showMessage("ABRACADABRA");
						flashTimer = 0xF;
						output->fadeTo(0xF, 0, 0x3F, 0x3F);

					}

					break;

				}

			}

			break;

		case CHEAT_QUAKE:

			showMessage("HAHAHA");
			shakeFrames = 1000;
			score += 10000;

			break;

		case CHEAT_JUMP:

			showMessage("AWESOME");
			jumpPower--;

			break;

	}

}

/**
 * Another player has completed the level.
 */
void Sim::finishLevel () {

	if ((cameraMode == CAMERA_FOLLOW) && (levelEndTimer == 0)) startLevelEnd(scrollX, scrollY);

}


/**
 * Return to the start of the level.
 */
void Sim::restartLevel () {

	cameraMode = CAMERA_FOLLOW;
	checkpointX = level.startX * 4;
	checkpointY = level.startY;
	checkpointCamX = checkpointX;
	checkpointCamY = std::max(level.startY - PLAYER_VIEW_Y, 0);
	respawnTimer = 1;

}


/**
 * Hurt the player if hit by another player's shot.
 *
 * @param spriteNo The shot's sprite
 * @param x X-coordinate, in columns
 * @param y Y-coordinate
 */
void Sim::hitByShot (int spriteNo, int x, int y) {

	if ((spriteNo >= 0) && (spriteNo < SPRITES) && spriteHitsHero(spriteNo, x, y)) hurtHero();

}


/**
 * Change the map, as another player has done in their level.
 *
 * @param index Place in the map
 * @param tile New tile
 */
void Sim::receiveTile (int index, uint16_t tile) {

	map[index] = tile;

	// The event's actor is gone, too

	if (tile & 0x7F00) return;

	for (Actor& actor: actors)
		if (cell(actor.startX, actor.startY) == index) actorUsed[slot(actor)] = false;

}


/**
 * Draw another player.
 *
 * @param number Number of the player
 * @param x X-coordinate, in pixels
 * @param y Y-coordinate
 * @param anim Animation
 * @param frame Frame
 */
void Sim::drawPlayer (int number, int x, int y, int anim, int frame) {

	const size_t first = drawQueue.size();

	queueAnim(anim % ANIMS, x >> 2, y, frame, x & 3, 0);

	for (size_t i = first; i < drawQueue.size(); i++) drawQueue[i].player = number + 1;

}


/**
 * Draw another player's shot.
 *
 * @param spriteNo Sprite
 * @param x X-coordinate, in columns
 * @param y Y-coordinate
 */
void Sim::drawShot (int spriteNo, int x, int y) {

	queueSprite(spriteNo % SPRITES, x, y, 0, 0);

}

} // namespace jj1
