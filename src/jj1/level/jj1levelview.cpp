/** @file jj1levelview.cpp
 * Part of OpenJazz, licensed under the GNU GPL version 2 or later.
 * RenderFrame, BACKGRND, and PANEL from DOS JJ1 1.3, using indexed software pixels.
 */
#include "jj1levelview.h"
#include "io/file.h"
#include "io/gfx/video.h"
#include "setup.h"
#include "util.h"
#include <algorithm>
#include <memory>
#include <cstdio>

namespace {
int glyphIndex (unsigned char c) {
	if (c >= 'a' && c <= 'z') return c - 'a';
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= '0' && c <= '9') return c - '0' + 26;
	return c == '%'? 36: -1;
}
}

JJ1LevelView::JJ1LevelView (const jj1::Sim& simulation): sim(simulation), palette(sim) {
	std::string name;
	if (sim.level.tileSet == "999") {
		std::unique_ptr<char[]> filename(createFileName("BLOCKS", sim.level.world));
		name = filename.get();
	} else name = "BLOCKS." + sim.level.tileSet;
	File file(name.c_str(), PATH_TYPE_GAME);
	palette.load(file);
	for (auto& block: blocks) block.fill(127);
	for (int group = 0; group < 4; group++) {
		const int a = file.loadChar(), b = file.loadChar();
		if ((a == 'o') && (b == 'k')) {
			for (int i = 0; i < 60; i++) {
				std::unique_ptr<uint8_t[]> data(file.loadRLE(1024));
				std::copy_n(data.get(), 1024, blocks[group * 60 + i].begin());
			}
		} else if ((a != ' ') || (b != ' ')) throw E_FILE;
	}
	File panelFile("PANEL.000", PATH_TYPE_GAME);
	std::unique_ptr<uint8_t[]> data(panelFile.loadRLE(46272));
	panelSource.assign(data.get(), data.get() + 46272);
	std::copy_n(data.get(), 320 * 32, panel.begin());
	std::fill(panel.begin() + 320 * 32, panel.end(), 31);
	for (int icon = 0; icon < 6; icon++) for (int y = 0; y < 26; y++) for (int x = 0; x < 64; x++)
		icons[icon][y * 64 + x] = data[55 * 320 + icon * 2048 + y * 64 + (x >> 2) + (x & 3) * 16];

	// FONTS.000 has column-sized glyphs. Keep these metrics: Font's extra spacing and
	// five-pixel spaces differ from the level's four-column spaces and quantised alignment.
	File fontFile("FONTS.000", PATH_TYPE_GAME);
	const int count = fontFile.loadShort();
	if (count > 128) throw E_DATA;
	glyphs.resize(count);
	for (auto& glyph: glyphs) {
		const int cols = fontFile.loadShort(), rows = fontFile.loadShort();
		const int size = fontFile.loadShort();
		fontFile.loadShort();
		if ((cols > 80) || (rows > 200) || (size != cols * rows)) throw E_DATA;
		glyph.cols = cols;
		glyph.rows = rows;
		glyph.pixelRows = rows;
		std::unique_ptr<uint8_t[]> planes(fontFile.loadBlock(size * 4));
		glyph.pixels.resize(size * 4);
		for (int i = 0; i < size; i++) for (int p = 0; p < 4; p++) glyph.pixels[i * 4 + p] = planes[p * size + i];
	}
	previousX = sim.scrollX;
	previousY = sim.scrollY;
	updateBackground(true);
	updatePanel(true);
}

JJ1LevelView::~JJ1LevelView () = default;
void JJ1LevelView::fadeTo (int steps, int red, int green, int blue) { palette.fadeTo(steps, red, green, blue); }
void JJ1LevelView::fadeIn (int steps) { palette.fadeIn(steps); }
void JJ1LevelView::fadeBright (int steps) { palette.fadeBright(steps); }
void JJ1LevelView::fadeFrom (int steps, int red, int green, int blue) { palette.fadeFrom(steps, red, green, blue); }
const SDL_Color* JJ1LevelView::getPalette () const { return palette.getPalette(); }

void JJ1LevelView::pass () {
	palette.pass();
	updatePanel(false);
	const bool redraw = (previousRespawn && !sim.respawnTimer) ||
		((previousFlash == 1) && (std::abs(int(sim.scrollX) - previousX) > 32 || std::abs(int(sim.scrollY) - previousY) > 32));
	updateBackground(redraw);
	previousX = sim.scrollX;
	previousY = sim.scrollY;
	previousRespawn = sim.respawnTimer;
	previousFlash = sim.flashTimer;
}

void JJ1LevelView::panelDigit (int offset, int digit) {
	const int x = (offset % 84) * 4, y = offset / 84;
	for (int row = 0; row < 7; row++)
		std::copy_n(panelSource.data() + (48 + row) * 320 + 8 + digit * 8, 8, panel.data() + (y + row) * 320 + x);
}

void JJ1LevelView::panelNumber (int offset, int digits, int32_t value) {
	char text[32];
	std::snprintf(text, sizeof(text), "%*ld", digits, static_cast<long>(value));
	for (int i = 0; i < digits; i++) {
		const int digit = text[i] >= '1' && text[i] <= '9'? text[i] - '0': 0;
		panelDigit(offset + i * 2, digit);
	}
}

void JJ1LevelView::updatePanel (bool initial) {
	if (initial || ((sim.cameraMode == jj1::CAMERA_FOLLOW) && !sim.respawnTimer)) {
		shownTime = std::max(0, std::min<int>(sim.timeLeft, 599));
		if (sim.timeLeft > 0) shownTenths = std::max(0, int(sim.subSecond) / 7);
	}
	panelNumber(0x213, 1, shownTime / 60);
	panelNumber(0x216, 2, shownTime % 60);
	if (!initial) panelNumber(0x21B, 1, shownTenths);
	panelNumber(0x1FD, 7, sim.panel.score);
	panelNumber(0x6AB, 2, std::max(0, int(sim.lives)));
	panelNumber(0x6BA, 2, sim.worldCount);
	panelNumber(0x6BF, 1, sim.level.number + 1);
	if (sim.weapon == jj1::WEAPON_BLASTER) {
		panelDigit(0x6C8, 10); panelDigit(0x6CA, 11);
		for (int y = 20; y < 27; y++) std::fill_n(panel.data() + y * 320 + 240, 8, 31);
	} else panelNumber(0x6C8, 3, sim.panel.ammo);

	const int icon = sim.panel.icon, rows = sim.panel.iconRows;
	if (icon > 0xF1) {
		// SparkleFill reads the constant 2 at panel byte 50h into all four latches.
		// Word stores select two successive columns; each seed controls two planes.
		for (int pair = 0; pair < 2; pair++) {
			uint16_t value = uint16_t((pair? sim.panel.sparkleB: sim.panel.sparkleA) + 256), step = value;
			for (int y = 0; y < 26; y++) {
				for (int col = 0; col < 16; col += 2) {
					for (int p = 0; p < 2; p++) for (int byte = 0; byte < 2; byte++)
						panel[(y + 3) * 320 + 248 + (col + byte) * 4 + pair * 2 + p] =
							(2 ^ (value >> (byte * 8))) & 15;
					if (col < 14) value += step;
				}
				step = uint16_t((step << 1) | (step >> 15));
			}
		}
	} else if (icon < 6) {
		if (initial || (previousIcon > 0xF1) || (rows >= 26)) {
			for (int y = 0; y < 26; y++) std::copy_n(icons[icon].data() + y * 64, 64, panel.data() + (y + 3) * 320 + 248);
		} else if ((rows > previousRows) && (rows > 0)) {
			// The simulation has already incremented the number of rows.
			for (int y = rows - 1; y > 0; y--) std::copy_n(panel.data() + (y + 2) * 320 + 248, 64, panel.data() + (y + 3) * 320 + 248);
			std::copy_n(icons[icon].data() + (26 - rows) * 64, 64, panel.data() + 3 * 320 + 248);
		}
	}
	previousIcon = icon;
	previousRows = rows;
	const int energy = std::max(0, int(sim.panel.energy));
	for (int y = 20; y < 27; y++) for (int x = 0; x < 64; x++)
		panel[y * 320 + 20 + x] = x < (energy? std::max(4, energy): 0)? sim.panel.energyColour: 31;
}

uint8_t JJ1LevelView::background (int x, int y, bool full, bool changed) const {
	if (x < 0 || x >= 8192 || y < 0 || y >= 2048) return 31;
	const uint16_t tile = sim.map[(x / 32) * jj1::MAP_ROWS + y / 32];
	int colour = blocks[sim.blockPicture[tile & 255]][(y & 31) * 32 + (x & 31)];
	if (colour == 127) {
		const bool black = changed || ((tile & 0x8000) && (sim.level.theme != 0) &&
			(full || sim.level.theme < 8 || sim.level.theme > 10));
		if (black) colour = 31;
		else if (sim.level.theme == 2) colour = 156 + ((y / 2) % 100);
		else if (full && sim.level.hasWater() && (sim.scrollY < std::max(0, int(sim.level.waterLevel) - 167)) &&
			y < std::max(0, int(sim.level.waterLevel) - 167))
			colour = 156 + ((y / 2) % 100);
	}
	if (sim.level.hasWater() && (y >= sim.waterLevel)) colour |= 128;
	return colour;
}

void JJ1LevelView::updateBackground (bool redraw) {
	const int left = sim.scrollCol * 4, top = sim.scrollY;
	// Retain the clean picture when scrolling. This preserves the original differences
	// between full redraws and incoming strips, without its planar ring or strip routines.
	const auto old = back;
	for (int y = 0; y < BACK_HEIGHT; y++) for (int x = 0; x < BACK_WIDTH; x++) {
		const int wx = left + x, wy = top + y;
		const int ox = wx - backX, oy = wy - backY;
		uint8_t value;
		const bool inside = wx >= 0 && wx < 8192 && wy >= 0 && wy < 2048;
		bool changed = false;
		if (inside && !redraw) {
			const int cell = (wx / 32) * jj1::MAP_ROWS + wy / 32;
			changed = previousPictures[previousMap[cell] & 255] != sim.blockPicture[sim.map[cell] & 255];
		}
		if (redraw || changed || ox < 0 || ox >= BACK_WIDTH || oy < 0 || oy >= BACK_HEIGHT)
			value = background(wx, wy, redraw, changed);
		else value = old[oy * BACK_WIDTH + ox];
		if (!redraw && sim.level.hasWater() && wy >= std::min(previousWater, int(sim.waterLevel)) && wy < std::max(previousWater, int(sim.waterLevel)))
			value = wy >= sim.waterLevel? value | 128: value & 127;
		back[y * BACK_WIDTH + x] = value;
	}
	backX = left; backY = top;
	previousWater = sim.waterLevel;
	std::copy_n(sim.map, previousMap.size(), previousMap.begin());
	std::copy_n(sim.blockPicture, previousPictures.size(), previousPictures.begin());
}

void JJ1LevelView::drawBackground () {
	for (int y = 0; y < viewHeight; y++) for (int x = 0; x < width; x++) {
		const int wx = originX + x, wy = originY + y;
		const int bx = wx - backX, by = wy - backY;
		pixels[y * pitch + x] = bx >= 0 && bx < BACK_WIDTH && by >= 0 && by < BACK_HEIGHT? back[by * BACK_WIDTH + bx]: background(wx, wy);
	}
}

void JJ1LevelView::drawPicture (const jj1::SpriteFrame& picture, int x, int y, int attr) {
	const int w = picture.cols * 4;
	// The fast latch picture includes its spare row. The clipped/coloured path uses
	// the collision height, as DrawEntry does; CPU pictures have no spare row.
	const bool fast = !(attr & 127) && y >= 0 && y + picture.rows < 179 && x >= -8 && x + w < width + 8;
	const int h = fast? picture.pixelRows: std::min(picture.pixelRows, int(picture.rows));
	const int colour = attr & 127;
	for (int row = std::max(0, -y); row < std::min(h, viewHeight - y); row++)
		for (int col = std::max(0, -x); col < std::min(w, width - x); col++) {
			int value = picture.pixels[row * w + col];
			if (value == jj1::SPRITE_KEY) continue;
			if (colour) value = colour == jj1::DrawItem::FLASH && picture.pixelRows == picture.rows? 32 + (value & 15): colour;
			pixels[(y + row) * pitch + x + col] = value;
		}
}

void JJ1LevelView::drawItem (const jj1::DrawItem& item) {
	const int x = item.x * 4 + item.shift - originX, y = item.y - originY;
	if (item.type == jj1::DrawItem::SPRITE) {
		if (item.sprite >= 0 && item.sprite < jj1::SPRITES) {
			const auto& sprite = sim.level.sprites[item.sprite];
			// Latch pictures are aligned to columns; only CPU pictures use the pixel shift.
			drawPicture(sprite, x - (sprite.pixelRows != sprite.rows? item.shift: 0), y, item.attr);
		}
	} else if (item.type == jj1::DrawItem::SKY_ORB) {
		for (int row = std::max(0, -y); row < std::min(28, viewHeight - y); row++)
			for (int col = std::max(0, -x); col < std::min(32, width - x); col++) {
				const int value = blocks[item.sprite & 255][row * 32 + col];
				uint8_t& dest = pixels[(y + row) * pitch + x + col];
				if ((value != 127) && (dest >= 127)) dest = value;
			}
	} else {
		const int top = std::max(0, y);
		for (int row = top; row < std::min(y + 16, viewHeight); row++) {
			const int source = top - (row - top) * 3;
			if (source < 0) continue;
			for (int col = std::max(0, x); col < std::min(x + 32, width); col++)
				pixels[row * pitch + col] = (pixels[source * pitch + col] & 15) + (item.type == jj1::DrawItem::MIRROR_A? 32: 48);
		}
	}
}

void JJ1LevelView::drawForeground (const jj1::DrawItem& item) {
	if ((item.type != jj1::DrawItem::SPRITE) || (item.sprite < 0) || (item.sprite >= jj1::SPRITES)) return;
	const auto& sprite = sim.level.sprites[item.sprite];
	// Foreground uses the saved span in whole four-pixel columns, including a shifted CPU sprite's spill.
	const int left = std::max(originX, int(item.x) * 4);
	const int right = std::min(originX + width, (int(item.x) + sprite.cols + ((item.shift && sprite.pixelRows == sprite.rows)? 1: 0)) * 4);
	const int top = std::max(originY, int(item.y));
	const int bottom = std::min(originY + viewHeight, int(item.y) + sprite.rows);
	if (left >= right || top >= bottom) return;
	for (int tx = std::max(0, left / 32); tx <= std::min(255, (right - 1) / 32); tx++)
		for (int ty = std::max(0, top / 32); ty <= std::min(63, (bottom - 1) / 32); ty++) {
			const uint16_t tile = sim.map[tx * jj1::MAP_ROWS + ty];
			const int event = (tile >> 8) & 127;
			const int kind = sim.events[event].kind;
			const bool keyed = event == jj1::EVENT_FRONT_KEYED || kind == jj1::KIND_TUBE_OPEN;
			const bool opaque = event == jj1::EVENT_FRONT_OPAQUE || kind == jj1::KIND_TUBE_CLOSED;
			const bool flip = event == jj1::EVENT_FRONT_FLIP;
			const bool xray = kind == jj1::KIND_XRAY, merge = kind == jj1::KIND_MERGE_TILE;
			if (!(keyed || opaque || flip || xray || merge)) continue;
			const int block = flip? sim.events[jj1::EVENT_FRONT_FLIP].par[sim.frameParity? 0: 1]: tile & 255;
			const auto& picture = blocks[sim.blockPicture[block]];
			for (int y = std::max(top, ty * 32); y < std::min(bottom, ty * 32 + 32); y++)
				for (int x = std::max(left, tx * 32); x < std::min(right, tx * 32 + 32); x++) {
					uint8_t& dest = pixels[(y - originY) * pitch + x - originX];
					const int value = picture[(y & 31) * 32 + (x & 31)];
					if (keyed) { if (value != 127) dest = value; }
					else if (opaque) dest = value;
					else if (flip) { if (value != 127) dest = value; }
					else if (xray) dest &= 143;
					else if (value != 127) dest = value < 128? value: 128 + (dest & 15);
				}
		}
}

void JJ1LevelView::rectangle (int x, int y, int w, int h, uint8_t colour) {
	for (int row = std::max(0, y); row < std::min(viewHeight, y + h); row++)
		if (x < width && x + w > 0) std::fill(pixels + row * pitch + std::max(0, x), pixels + row * pitch + std::min(width, x + w), colour);
}

void JJ1LevelView::drawText (const std::string& text, int x, int y, int alignment) {
	int columns = 0;
	for (unsigned char c: text) {
		const int index = glyphIndex(c);
		columns += index >= 0 && index < int(glyphs.size())? glyphs[index].cols: 4;
	}
	int pos;
	if (alignment == 0) pos = centreX + (40 - columns / 2) * 4;
	else {
		pos = centreX + (((int(sim.scrollX) + x) & ~3) - int(sim.scrollCol) * 4);
		if (alignment > 0) pos -= columns * 4;
	}
	for (unsigned char c: text) {
		const int index = glyphIndex(c);
		if (index >= 0 && index < int(glyphs.size())) {
			drawPicture(glyphs[index], pos, centreY + y);
			pos += glyphs[index].cols * 4;
		} else pos += 16;
	}
}

void JJ1LevelView::drawOverlays (bool afterWater) {
	if (sim.cameraMode >= jj1::CAMERA_TALLY) {
		const bool done = sim.cameraMode == jj1::CAMERA_DONE;
		if (afterWater) {
			drawText("Time ", 10, 40, -1);
			drawText("enemies", 10, 60, -1);
			drawText("items", 10, 80, -1);
			drawText("perfect", 10, 100, -1);
			drawText("score", 10, 140, -1);
		}
		if (afterWater != done) return;
		drawText(std::to_string(done? 0: sim.timeBonus), 286, 44, 1);
		// The original queues the final percentages even while its shown counters run up.
		drawText(std::to_string(sim.enemyPercent) + "%", 310, 64, 1);
		drawText(std::to_string(sim.itemPercent) + "%", 310, 84, 1);
		drawText(std::to_string(done? 0: sim.perfectBonus), 286, 104, 1);
		char score[32];
		std::snprintf(score, sizeof(score), sim.score? "%6ld0": "%ld", static_cast<long>(sim.score));
		drawText(score, 286, 144, 1);
	} else if (afterWater) return;
	else if (sim.isMacroPlaying()) drawText("DEMO", 0, 10, 0);
	else if (sim.messageY > -20) drawText(sim.message, 0, sim.messageY, 0);
}

void JJ1LevelView::drawPanel () {
	if (setup.hudStyle == hudType::Modern) {
		// The modern HUD leaves the level visible behind its counters.
		for (int y = 6; y < 27; y++) for (int x = 20; x < 248; x++) {
			const bool upper = y < 13 && ((x >= 20 && x < 76) || (x >= 108 && x < 116) ||
				(x >= 120 && x < 136) || (x >= 140 && x < 148));
			const bool lower = y >= 20 && ((x >= 20 && x < 84) || (x >= 108 && x < 124) ||
				(x >= 168 && x < 184) || (x >= 188 && x < 196) || x >= 224);
			if (upper || lower) pixels[(height - 33 + y) * pitch + x] = panel[y * 320 + x];
		}
		return;
	}
	const bool fps = setup.hudStyle == hudType::FPS && width != 320;
	const int offset = fps? (width - 320) / 2: 0;
	for (int y = 0; y < 33; y++) for (int x = 0; x < width; x++) {
		int value = -1;
		if (!fps) { if (x < 320) value = panel[y * 320 + x]; }
		else if (y == 32) value = 31;
		else if (x >= offset + 5 && x < offset + 317) value = panel[y * 320 + x - offset - 4];
		else if (x < offset + 5) {
			const int col = x & 31;
			value = panelSource[(y & 15) * 320 + 176 + (col < 16? col: 31 - col)];
		} else {
			const int row = y < 12? y: y < 24? y - 10: y - 16;
			value = panelSource[row * 320 + 199 + ((x - (width - 32)) % 32 + 32) % 32 % 9];
		}
		if (value >= 0) pixels[(height - 33 + y) * pitch + x] = value;
	}
}

void JJ1LevelView::draw () {
	if (!canvas) return;
	width = std::min(canvasW, canvas->w);
	height = std::min(canvasH, canvas->h);
	if (width < 320 || height < 200) return;
	viewHeight = (setup.hudStyle == hudType::Modern || (setup.hudStyle == hudType::Classic && width > 320))? height: height - 33;
	originX = std::max(0, std::min(8192 - std::min(width, 8192), int(sim.scrollX) - (width - 320) / 2));
	originY = std::max(0, std::min(2048 - std::min(viewHeight, 2048), int(sim.scrollY) - (viewHeight - 167) / 2));
	centreX = int(sim.scrollX) - originX;
	centreY = int(sim.scrollY) - originY;
	// At native size the simulated camera (including shake) is the display origin.
	if (width == 320) { originX = sim.scrollX; centreX = 0; }
	if (height == 200) { originY = sim.scrollY; centreY = 0; }
	if (SDL_MUSTLOCK(canvas)) {
#if OJ_SDL3
		if (!SDL_LockSurface(canvas)) throw E_VIDEO;
#else
		if (SDL_LockSurface(canvas) < 0) throw E_VIDEO;
#endif
	}
	pixels = static_cast<uint8_t*>(canvas->pixels);
	pitch = canvas->pitch;
	drawBackground();
	for (const auto& item: sim.drawQueue) if (!(item.attr & jj1::DrawItem::IN_FRONT)) drawItem(item);
	for (const auto& item: sim.drawQueue) if (item.attr & jj1::DrawItem::IN_FRONT) drawItem(item);
	for (const auto& item: sim.drawQueue) if (!(item.attr & jj1::DrawItem::IN_FRONT)) drawForeground(item);
	drawOverlays(false);
	if (sim.bossEnergy > 0) {
		bool hit = false;
		for (int i = 0; i < jj1::ACTORS; i++) if (sim.actorUsed[i] && sim.actors[i].modifier == jj1::MOD_BOSS && sim.actorHitTimer[i] > 1) hit = true;
		rectangle(centreX + 280, centreY + 140 - sim.bossEnergy, 12, sim.bossEnergy, hit? 0: 32);
	}
	if (sim.level.hasWater()) for (int y = std::max(0, int(sim.waterLevel) - originY); y < viewHeight; y++)
		for (int x = 0; x < width; x++) pixels[y * pitch + x] |= 128;
	drawOverlays(true);
	drawPanel();
	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);
	// setPalette clears/flips the display; changePalette updates it without touching the canvas.
	video.changePalette(const_cast<SDL_Color*>(getPalette()), 0, 256);
}
