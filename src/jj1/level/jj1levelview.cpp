
/**
 *
 * @file jj1levelview.cpp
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
 * What a JJ1 level looks like.
 *
 */

#include "jj1levelview.h"

#include "debug.h"
#include "io/file.h"
#include "io/gfx/video.h"
#include "setup.h"
#include "util.h"

#include <algorithm>
#include <cstdlib>
#include <memory>


using jj1::DrawItem;
using jj1::MAP_COLS;
using jj1::MAP_ROWS;


namespace {

constexpr int TILE = 32; ///< Size of tiles in pixels
constexpr int LEVEL_WIDTH = MAP_COLS * TILE;
constexpr int LEVEL_HEIGHT = MAP_ROWS * TILE;

constexpr int BACKGROUND_WIDTH = (jj1::VIEW_COLS + 1) * 4;
constexpr int BACKGROUND_HEIGHT = jj1::VIEW_ROWS;

constexpr int BLOCK_GROUPS = 4; ///< Groups of blocks in a BLOCKS file
constexpr int GROUP_BLOCKS = 60;

constexpr uint8_t BLACK = 31;
constexpr uint8_t BLOCK_KEY = 127; ///< Transparent pixel in blocks, shows the sky
constexpr uint8_t WATER = 128; ///< Set in colours which are seen through water
constexpr int SKY_FIRST = 156; ///< First colour of the sky
constexpr int SKY_COLOURS = 100;


/**
 * Find a character in the font.
 *
 * @param character The character
 *
 * @return Index of the glyph, -1 if there is none
 */
int getGlyph (unsigned char character) {

	if ((character >= 'a') && (character <= 'z')) return character - 'a';
	if ((character >= 'A') && (character <= 'Z')) return character - 'A';
	if ((character >= '0') && (character <= '9')) return character - '0' + 26;

	return (character == '%')? 36: -1;

}


/**
 * Find the tile at a position in the level.
 */
int getCell (int x, int y) {

	return ((x / TILE) * MAP_ROWS) + (y / TILE);

}

} // namespace


/**
 * Load the pictures of a level that is about to start.
 *
 * @param levelSim Simulation of the level
 */
JJ1LevelView::JJ1LevelView (const jj1::Sim& levelSim) : sim(levelSim), palette(sim), panel(sim),
	blocks(BLOCK_GROUPS * GROUP_BLOCKS), background(BACKGROUND_WIDTH * BACKGROUND_HEIGHT), backgroundX(0),
	backgroundY(0), drawnWater(sim.waterLevel), scrollX(sim.scrollX), scrollY(sim.scrollY), respawnTimer(0), flashTimer(0),
	pixels(nullptr), pitch(0), width(0), height(0), originX(0), originY(0), classicX(0), classicY(0) {

	loadBlocks();
	loadGlyphs();
	updateBackground(true);

}


/**
 * Load the palette and the pictures of the tiles.
 */
void JJ1LevelView::loadBlocks () {

	std::string fileName("BLOCKS." + sim.level.tileSet);

	if (sim.level.tileSet == "999") {

		std::unique_ptr<char[]> worldFileName(createFileName("BLOCKS", sim.level.world));
		fileName = worldFileName.get();

	}

	File file(fileName.c_str(), PATH_TYPE_GAME);

	palette.load(file);

	for (Block& block: blocks) block.fill(BLOCK_KEY);

	for (int i = 0; i < BLOCK_GROUPS; i++) {

		// Groups begin with "ok", empty ones with two spaces

		const int marker = file.loadShort();

		if (marker == 0x2020) continue;
		if (marker != 0x6B6F) throw E_FILE;

		for (int j = 0; j < GROUP_BLOCKS; j++) {

			std::unique_ptr<unsigned char[]> data(file.loadRLE(TILE * TILE));
			std::copy_n(data.get(), TILE * TILE, blocks[(i * GROUP_BLOCKS) + j].begin());

		}

	}

}


/**
 * Load the on-screen message font. Unlike Font, this keeps it as it is in the file, since the original aligns text to
 * columns of four pixels.
 */
void JJ1LevelView::loadGlyphs () {

	File file("FONTS.000", PATH_TYPE_GAME);

	glyphs.resize(file.loadShort(256));

	if (glyphs.size() <= 36) throw E_FILE;

	for (jj1::SpriteFrame& glyph: glyphs) {

		glyph.cols = file.loadShort(jj1::VIEW_COLS);
		glyph.rows = file.loadShort(200);
		glyph.pixelRows = glyph.rows;
		file.loadShort();
		file.loadShort();

		const int size = glyph.cols * glyph.rows;
		std::unique_ptr<unsigned char[]> data(file.loadBlock(size * 4));

		glyph.pixels.resize(size * 4);

		for (int i = 0; i < size; i++)
			for (int j = 0; j < 4; j++) glyph.pixels[(i * 4) + j] = data[(j * size) + i];

	}

}


/**
 * Choose the colours of another player.
 *
 * @param number Number of the player
 * @param colours For each of the usual colours, which colour to use instead
 */
void JJ1LevelView::setPlayerColours (int number, const std::array<uint8_t, 256>& colours) {

	while (static_cast<int>(playerColours.size()) <= number) playerColours.push_back(colours);

	playerColours[number] = colours;

}


/**
 * Follow a pass of the simulation. Must be called after each of them.
 */
void JJ1LevelView::pass () {

	palette.pass();
	panel.pass();

	const bool jumped = (abs(sim.scrollX - scrollX) > 32) || (abs(sim.scrollY - scrollY) > 32);

	updateBackground((respawnTimer && !sim.respawnTimer) || ((flashTimer == 1) && jumped));

	scrollX = sim.scrollX;
	scrollY = sim.scrollY;
	respawnTimer = sim.respawnTimer;
	flashTimer = sim.flashTimer;

}


/**
 * Determine a pixel of the background.
 *
 * @param x X-coordinate in the level
 * @param y Y-coordinate in the level
 * @param redraw Whether the original would be drawing the whole view, and not just what has come into view
 * @param changed Whether the original would be drawing this tile because it has changed
 *
 * @return Colour
 */
uint8_t JJ1LevelView::getBackground (int x, int y, bool redraw, bool changed) const {

	if ((x < 0) || (x >= LEVEL_WIDTH) || (y < 0) || (y >= LEVEL_HEIGHT)) return BLACK;

	const jj1::LevelData& level = sim.level;
	const uint16_t tile = sim.map[getCell(x, y)];

	uint8_t colour = blocks[sim.blockPicture[tile & 0xFF]][((y % TILE) * TILE) + (x % TILE)];

	if (colour == BLOCK_KEY) {

		const bool moving = (level.theme >= jj1::THEME_PATTERN) && (level.theme <= jj1::THEME_CYCLING);
		const bool dark = (tile & 0x8000) && (level.theme != jj1::THEME_PLAIN) && (redraw || !moving);
		const bool sky = (level.theme == jj1::THEME_SKY) ||
			(redraw && level.hasWater() && (sim.scrollY < level.getSkyRows()) && (y < level.getSkyRows()));

		if (changed || dark) colour = BLACK;
		else if (sky) colour = SKY_FIRST + ((y / 2) % SKY_COLOURS);

	}

	return colour;

}


/**
 * Move the background with the view.
 *
 * @param redraw Whether the original would be drawing the whole view
 */
void JJ1LevelView::updateBackground (bool redraw) {

	const std::vector<uint8_t> old(background);

	const int left = sim.scrollCol * 4;
	const int top = sim.scrollY;
	// The map is restored when the player has died, but that remains unseen at first

	const bool restored = sim.respawnTimer && !respawnTimer;

	// When the water rises, the row of its surface stays dry

	const bool rising = (sim.waterLevel < drawnWater);
	const int waterTop = rising? sim.waterLevel + 1: drawnWater;
	const int waterBottom = rising? drawnWater + 1: sim.waterLevel;

	for (int row = 0; row < BACKGROUND_HEIGHT; row++) {

		for (int col = 0; col < BACKGROUND_WIDTH; col++) {

			const int x = left + col;
			const int y = top + row;
			const int oldCol = x - backgroundX;
			const int oldRow = y - backgroundY;
			const bool visible = !redraw && (oldCol >= 0) && (oldCol < BACKGROUND_WIDTH) && (oldRow >= 0) &&
				(oldRow < BACKGROUND_HEIGHT);

			bool changed = false;

			if (!redraw && !restored && (x >= 0) && (x < LEVEL_WIDTH) && (y >= 0) && (y < LEVEL_HEIGHT)) {

				const int cell = getCell(x, y);

				changed = (drawnBlocks[drawnMap[cell] & 0xFF] != sim.blockPicture[sim.map[cell] & 0xFF]);

			}

			uint8_t colour;

			if (visible && !changed) {

				colour = old[(oldRow * BACKGROUND_WIDTH) + oldCol];

			} else {

				colour = getBackground(x, y, redraw, changed);

				// The water moves later. In rows that come into view, its surface is still dry.

				const bool newRow = !redraw && ((oldRow < 0) || (oldRow >= BACKGROUND_HEIGHT));

				if (sim.level.hasWater() && (y >= (newRow? drawnWater + 1: drawnWater))) colour |= WATER;

			}

			if (sim.level.hasWater() && (y >= waterTop) && (y < waterBottom))
				colour = rising? colour | WATER: colour & ~WATER;

			background[(row * BACKGROUND_WIDTH) + col] = colour;

		}

	}

	backgroundX = left;
	backgroundY = top;
	drawnWater = sim.waterLevel;
	drawnMap.assign(sim.map, sim.map + (MAP_COLS * MAP_ROWS));
	std::copy_n(sim.blockPicture, drawnBlocks.size(), drawnBlocks.begin());

}


/**
 * Draw the background. Where the canvas shows more than the original, it is drawn as it would look on scrolling there.
 */
void JJ1LevelView::drawBackground () {

	for (int y = 0; y < height; y++) {

		const int row = originY + y - backgroundY;
		const bool rowVisible = (row >= 0) && (row < BACKGROUND_HEIGHT);

		for (int x = 0; x < width; x++) {

			const int col = originX + x - backgroundX;

			pixels[(y * pitch) + x] = (rowVisible && (col >= 0) && (col < BACKGROUND_WIDTH))?
				background[(row * BACKGROUND_WIDTH) + col]: getBackground(originX + x, originY + y, false, false);

		}

	}

}


/**
 * Draw a sprite or a character.
 *
 * @param picture What to draw
 * @param x X-coordinate of the left edge
 * @param y Y-coordinate of the top edge
 * @param shift Additional distance to the right
 * @param attr DrawItem attributes, the colour
 * @param player Number of the player whose colours to use, plus 1
 */
void JJ1LevelView::drawPicture (const jj1::SpriteFrame& picture, int x, int y, int shift, int attr, int player) {

	const int cols = picture.cols * 4;
	const int colour = attr & ~DrawItem::IN_FRONT;

	// The additional row of masked sprites only shows if the sprite is drawn as it is

	const bool clipped = (y < 0) || (y + picture.rows >= jj1::VIEW_ROWS + 12) || (x < -8) || (x + cols >= width + 8);

	// Columns outside the view are left out even if the shift would bring a part of them into it

	const int left = std::max((std::max(0, -x) / 4) * 4, -x - shift);

	const int rows = (colour || clipped)? std::min<int>(picture.rows, picture.pixelRows): picture.pixelRows;
	const uint8_t* map = (player && (player <= static_cast<int>(playerColours.size())))? playerColours[player - 1].data(): nullptr;
	const bool shaded = (colour == DrawItem::FLASH) && (picture.pixelRows == picture.rows);

	for (int row = std::max(0, -y); row < std::min(rows, height - y); row++) {

		const uint8_t* from = &picture.pixels[row * cols];
		uint8_t* to = pixels + ((y + row) * pitch) + x + shift;

		for (int col = left; col < std::min(cols, width - x - shift); col++) {

			if (from[col] == jj1::SPRITE_KEY) continue;

			if (shaded) to[col] = 32 + (from[col] & 15);
			else if (colour) to[col] = colour;
			else to[col] = map? map[from[col]]: from[col];

		}

	}

}


/**
 * Draw the sun, which is behind the level.
 *
 * @param x X-coordinate of the left edge
 * @param y Y-coordinate of the top edge
 * @param block What to draw
 */
void JJ1LevelView::drawSkyOrb (int x, int y, const Block& block) {

	for (int row = std::max(0, -y); row < std::min(28, height - y); row++) {

		for (int col = std::max(0, -x); col < std::min(TILE, width - x); col++) {

			const uint8_t colour = block[(row * TILE) + col];
			uint8_t& pixel = pixels[((y + row) * pitch) + x + col];

			if ((colour != BLOCK_KEY) && (pixel >= BLOCK_KEY)) pixel = colour;

		}

	}

}


/**
 * Draw the reflection of what is above a tile.
 *
 * @param x X-coordinate of the left edge
 * @param y Y-coordinate of the top edge
 * @param colour First colour of the reflection
 */
void JJ1LevelView::drawReflection (int x, int y, int colour) {

	const int top = std::max(0, y);

	for (int row = top; row < std::min(y + 16, height); row++) {

		const int from = top - ((row - top) * 3);

		if (from < 0) break;

		for (int col = std::max(0, x); col < std::min(x + TILE, width); col++)
			pixels[(row * pitch) + col] = colour + (pixels[(from * pitch) + col] & 15);

	}

}


/**
 * Draw an item of the simulation's drawing queue.
 *
 * @param item What to draw
 */
void JJ1LevelView::drawItem (const DrawItem& item) {

	const int x = (item.x * 4) - originX;
	const int y = item.y - originY;

	switch (item.type) {

		case DrawItem::SPRITE:

			if ((item.sprite >= 0) && (item.sprite < jj1::SPRITES)) {

				// Masked sprites are always aligned to columns

				const jj1::SpriteFrame& sprite = sim.level.sprites[item.sprite];
				const bool masked = (sprite.pixelRows != sprite.rows);

				drawPicture(sprite, x, y, masked? 0: item.shift, item.attr, item.player);

			}

			break;

		case DrawItem::SKY_ORB:

			if (item.sprite < static_cast<int>(blocks.size())) drawSkyOrb(x + item.shift, y, blocks[item.sprite]);

			break;

		case DrawItem::MIRROR_A:

			drawReflection(x, y, 32);

			break;

		case DrawItem::MIRROR_B:

			drawReflection(x, y, 48);

			break;

	}

}


/**
 * Draw the foreground tiles that cover a sprite.
 *
 * @param item The sprite
 */
void JJ1LevelView::drawForeground (const DrawItem& item) {

	if ((item.type != DrawItem::SPRITE) || (item.sprite < 0) || (item.sprite >= jj1::SPRITES)) return;

	const jj1::SpriteFrame& sprite = sim.level.sprites[item.sprite];
	const bool masked = (sprite.pixelRows != sprite.rows);
	const int cols = sprite.cols + ((item.shift && !masked)? 1: 0);

	const int left = std::max(std::max(0, originX), item.x * 4);
	const int right = std::min(std::min(LEVEL_WIDTH, originX + width), (item.x + cols) * 4);
	const int top = std::max<int>(std::max(0, originY), item.y);
	const int bottom = std::min(std::min(LEVEL_HEIGHT, originY + height), item.y + sprite.rows);

	for (int y = top; y < bottom; y++) {

		for (int x = left; x < right; x++) {

			const uint16_t tile = sim.map[getCell(x, y)];
			const int event = (tile >> 8) & 0x7F;
			const int kind = sim.events[event].kind;

			const int block = (event == jj1::EVENT_FRONT_FLIP)? sim.events[event].par[sim.frameParity? 0: 1]: tile & 0xFF;
			const uint8_t colour = blocks[sim.blockPicture[block]][((y % TILE) * TILE) + (x % TILE)];
			uint8_t& pixel = pixels[((y - originY) * pitch) + x - originX];

			if ((event == jj1::EVENT_FRONT_OPAQUE) || (kind == jj1::KIND_TUBE_CLOSED)) pixel = colour;
			else if (kind == jj1::KIND_XRAY) pixel &= 0x8F;
			else if (colour == BLOCK_KEY) continue;
			else if ((event == jj1::EVENT_FRONT_KEYED) || (event == jj1::EVENT_FRONT_FLIP) ||
				(kind == jj1::KIND_TUBE_OPEN)) pixel = colour;
			else if (kind == jj1::KIND_MERGE_TILE) pixel = (colour < 128)? colour: 128 + (pixel & 15);

		}

	}

}


/**
 * Recolour everything that is under water.
 */
void JJ1LevelView::drawWater () {

	// The background already has the right colours at the surface

	for (int y = std::max(0, sim.waterLevel + 1 - originY); y < height; y++)
		for (int x = 0; x < width; x++) pixels[(y * pitch) + x] |= WATER;

}


/**
 * Draw text.
 *
 * @param text What to draw
 * @param x X-coordinate within the area that the original shows
 * @param y Y-coordinate within the area that the original shows
 * @param alignment What the X-coordinate refers to
 */
void JJ1LevelView::drawText (const std::string& text, int x, int y, Alignment alignment) {

	constexpr int SPACE = 4;

	int cols = 0;

	for (unsigned char character: text) {

		const int glyph = getGlyph(character);

		cols += (glyph < 0)? SPACE: glyphs[glyph].cols;

	}

	int left = classicX;

	if (alignment == CENTRE) left += ((jj1::VIEW_COLS / 2) - (cols / 2)) * 4;
	else left += (((sim.scrollX + x) >> 2) - sim.scrollCol) * 4;

	if (alignment == RIGHT) left -= cols * 4;

	for (unsigned char character: text) {

		const int glyph = getGlyph(character);

		if (glyph >= 0) drawPicture(glyphs[glyph], left, classicY + y, 0, 0);

		left += ((glyph < 0)? SPACE: glyphs[glyph].cols) * 4;

	}

}


/**
 * Draw the list of bonuses.
 *
 * @param captions Whether to draw the captions, or the numbers
 */
void JJ1LevelView::drawTally (bool captions) {

	if (captions) {

		drawText("Time", 10, 40, LEFT);
		drawText("enemies", 10, 60, LEFT);
		drawText("items", 10, 80, LEFT);
		drawText("perfect", 10, 100, LEFT);
		drawText("score", 10, 140, LEFT);

	} else {

		const bool done = (sim.cameraMode == jj1::CAMERA_DONE);

		drawText(std::to_string(done? 0: sim.timeBonus), 286, 44, RIGHT);
		drawText(std::to_string(sim.enemyPercent) + "%", 310, 64, RIGHT);
		drawText(std::to_string(sim.itemPercent) + "%", 310, 84, RIGHT);
		drawText(std::to_string(done? 0: sim.perfectBonus), 286, 104, RIGHT);
		drawText(std::to_string(sim.score) + (sim.score? "0": ""), 286, 144, RIGHT);

	}

}


/**
 * Draw the energy bar of a boss.
 */
void JJ1LevelView::drawBossEnergy () {

	uint8_t colour = 32;

	for (int i = 0; i < jj1::ACTORS; i++) {

		if (sim.actorUsed[i] && (sim.actors[i].modifier == jj1::MOD_BOSS) && (sim.actorHitTimer[i] > 1)) colour = 0;

	}

	const int bottom = classicY + 140;

	for (int y = std::max(0, bottom - sim.bossEnergy); y < bottom; y++)
		std::fill_n(pixels + (y * pitch) + classicX + 280, 12, colour);

}


#if OJ_DEBUG
/**
 * Mark what has been selected in the debug menu.
 */
void JJ1LevelView::drawDebugInfo () {

	for (int y = std::max(0, -originY); y < height; y++) {

		for (int x = std::max(0, -originX); x < width; x++) {

			const int levelX = originX + x;
			const int levelY = originY + y;

			if ((levelX >= LEVEL_WIDTH) || (levelY >= LEVEL_HEIGHT)) continue;

			const uint16_t tile = sim.map[getCell(levelX, levelY)];
			uint8_t& pixel = pixels[(y * pitch) + x];

			// Leave part of the pixels as they are

			const bool dotted = ((levelX + levelY) % 2) == 0;
			const bool edge = ((levelX % TILE) == 0) || ((levelY % TILE) == 0);

			const bool solid = (sim.blockMask[tile & 0xFF][(levelY % TILE) / 4] >> ((levelX % TILE) / 4)) & 1;
			const bool player = (levelX >= sim.playerX) && (levelX < sim.playerX + TILE) &&
				(levelY >= sim.playerY) && (levelY < sim.playerY + TILE);

			if ((debug::showFlags & DS_TILEMASK) && solid && dotted) pixel = 88;
			if ((debug::showFlags & DS_EVENTS) && (tile & 0x7F00) && edge) pixel = 95;
			if ((debug::showFlags & DS_PLAYERAREA) && player && dotted) pixel = 32;

		}

	}

}


#endif
/**
 * Draw the level.
 */
void JJ1LevelView::draw () {

	video.changePalette(const_cast<SDL_Color*>(palette.getColours()), 0, 256);

	// The level is also visible beside or behind some kinds of panel

	const bool behind = (setup.hudStyle == hudType::Modern) || ((setup.hudStyle == hudType::Classic) && (canvasW > SW));

	width = canvasW;
	height = behind? canvasH: canvasH - JJ1LevelPanel::HEIGHT;

	// Larger canvases show more of the level around the area that the original shows

	originX = sim.scrollX;
	originY = sim.scrollY;

	if (width > SW)
		originX = std::max(0, std::min(LEVEL_WIDTH - width, sim.scrollX - ((width - SW) / 2)));
	if (canvasH > SH)
		originY = std::max(0, std::min(LEVEL_HEIGHT - height, sim.scrollY - ((height - jj1::VIEW_ROWS) / 2)));

	classicX = sim.scrollX - originX;
	classicY = sim.scrollY - originY;

	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);

	pixels = static_cast<uint8_t*>(canvas->pixels);
	pitch = canvas->pitch;

	drawBackground();

	for (const DrawItem& item: sim.drawQueue) if (!(item.attr & DrawItem::IN_FRONT)) drawItem(item);
	for (const DrawItem& item: sim.drawQueue) if (item.attr & DrawItem::IN_FRONT) drawItem(item);
	for (const DrawItem& item: sim.drawQueue) if (!(item.attr & DrawItem::IN_FRONT)) drawForeground(item);

	// Some of the text is affected by the water

	const bool tally = (sim.cameraMode >= jj1::CAMERA_TALLY);
	const bool done = (sim.cameraMode == jj1::CAMERA_DONE);

	if (tally && !done) drawTally(false);
	else if (!tally && sim.isMacroPlaying()) drawText("DEMO", 0, 10, CENTRE);
	else if (!tally && (sim.messageY > -20)) drawText(sim.message, 0, sim.messageY, CENTRE);

	if (sim.bossEnergy > 0) drawBossEnergy();
	if (sim.level.hasWater()) drawWater();
	if (tally) drawTally(true);
	if (done) drawTally(false);

#if OJ_DEBUG
	drawDebugInfo();
#endif

	panel.draw(pixels + ((canvasH - JJ1LevelPanel::HEIGHT) * pitch), pitch, canvasW);

	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);

}

