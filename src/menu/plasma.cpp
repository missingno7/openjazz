
/**
 *
 * @file plasma.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd June 2010: Created plasma.cpp
 *
 * @par Licence:
 * Copyright (c) 2010 Alireza Nejati
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Cool plasma effects for the main menu.
 *
 */

#include "plasma.h"

#include "io/gfx/video.h"
#include "loop.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace {
	constexpr unsigned int seedMultiplier = 0x08088405u;
	constexpr unsigned char noSavedPixel = 0xEF;
	constexpr unsigned char snowColour = 0xF7;

	unsigned char readPixel(SDL_Surface* surface, int x, int y) {
		const unsigned char* pixels = static_cast<const unsigned char*>(surface->pixels);
		return pixels[y * surface->pitch + x];
	}

	void writePixel(SDL_Surface* surface, int x, int y, unsigned char colour) {
		unsigned char* pixels = static_cast<unsigned char*>(surface->pixels);
		pixels[y * surface->pitch + x] = colour;
	}

	int clampColumn(int x) {
		return x < 0 ? 0 : (x > 319 ? 319 : x);
	}

	int sineMul16(int phase) {
		// SinMul(16, phase) uses the original signed 16-bit sine table.
		return static_cast<int>(std::floor(std::lround(std::sin(phase * 2.0 * 3.14159265358979323846 / 1024) * 32767) * 32.0 / 65536));
	}
}

Plasma::Plasma() : randomSeed(static_cast<unsigned int>(std::time(nullptr))),
	frame(0), lastTick(~0u), snowing(false), hidden(false) {
	reset(false);
}

unsigned int Plasma::randomValue(unsigned int limit) {
	randomSeed = randomSeed * seedMultiplier + 1;
	return static_cast<unsigned int>((static_cast<std::uint64_t>(randomSeed) * limit) >> 32);
}

void Plasma::seedDrop(int index, bool nearTop) {
	Drop& drop = drops[index];
	drop.y = static_cast<int>(randomValue(nearTop ? 10 : 190));
	drop.baseX = static_cast<int>(randomValue(nearTop ? 256 : 255));
	drop.state = static_cast<std::uint16_t>(randomValue(0x1000));
	drop.saved = noSavedPixel;
}

/// Start anew.
/// @param snow Whether or not snow is falling
void Plasma::reset(bool snow) {
	snowing = snow;
	hidden = false;
	frame = 0;
	lastTick = ~0u;
	const unsigned int textureOffset = randomValue(128);
	std::array<std::int16_t, 1024> sinTable;
	for (int i = 0; i < 1024; ++i)
		sinTable[i] = static_cast<std::int16_t>(std::lround(std::sin(2.0 * 3.14159265358979323846 * i / 1024.0) * 32767.0));

	for (int y = -128; y < 128; ++y) {
		const int rowTerm = sinTable[(y * 16 + 256) & 1023];
		const int absY = std::abs(y) >> 1;
		for (int x = -128; x < 128; ++x) {
			const int absX = std::abs(x) >> 1;
			const int sum = sinTable[(absX * absY) & 1023] + rowTerm + sinTable[(x * 16) & 1023];
			const std::int16_t wrapped = static_cast<std::int16_t>(static_cast<std::uint16_t>(sum));
			const int offset = (textureOffset + (x + 128) * 256 + (y + 128)) & 0xFFFF;
			texture[offset] = static_cast<unsigned char>(wrapped / 4096);
		}
	}

	if (snowing)
		for (int i = 0; i < 512; ++i) seedDrop(i, false);
}

/// Draw the next frame, at most one per tick, where the picture on the canvas has one of the first 16 colours.
/// @param picture The picture on the canvas, on which snow settles
/// @param normal Another picture on which snow settles
/// @param highlighted Another picture on which snow settles
void Plasma::draw(SDL_Surface* picture, SDL_Surface* normal, SDL_Surface* highlighted) {
	const unsigned int tick = static_cast<unsigned int>((static_cast<std::uint64_t>(globalTicks) * 70) / 1000);
	if (tick == lastTick && !hidden) return;
	lastTick = tick;
	hidden = false;

	const int xOffset = (canvasW - SW) / 2, yOffset = (canvasH - SH) / 2;
	const double f = static_cast<double>(frame);
	const int x1 = static_cast<int>(std::lround(48.0 + 48.0 * std::cos(f / 256.0)));
	const int y1 = static_cast<int>(std::lround(48.0 + 47.0 * std::sin(f / 192.0)));
	const int x2 = static_cast<int>(std::lround(48.0 + 48.0 * std::sin(f / 144.0)));
	const int y2 = static_cast<int>(std::lround(48.0 + 47.0 * std::cos(f / 128.0)));

	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);
	unsigned char* pixels = static_cast<unsigned char*>(canvas->pixels);
	for (int row = 0; row < 100; ++row) {
		const int screenY = yOffset + 2 * row + (frame & 1);
		unsigned char* line = pixels + screenY * canvas->pitch + xOffset;
		for (int pair = 0; pair < 160; ++pair) {
			const int sourceY = 2 * row + (frame & 1);
			const unsigned char* mask = static_cast<const unsigned char*>(picture->pixels) + sourceY * picture->pitch;
			const unsigned int oldPair = mask[pair * 2] | (static_cast<unsigned int>(mask[pair * 2 + 1]) << 8);
			if (oldPair > 0x0F0F) continue;

			const int source1 = ((y1 + row) * 256 + x1 + pair) & 0xFFFF;
			const int source2 = ((y2 + row) * 256 + x2 + pair) & 0xFFFF;
			const unsigned char colour = static_cast<unsigned char>((texture[source1] + texture[source2]) & 15);
			line[pair * 2] = colour;
			line[pair * 2 + 1] = colour;
		}
	}
	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);

	++frame;
	if (snowing) stepDrops(picture, normal, highlighted);
}

/// Take falling snow off the canvas, so that something else can be drawn. The next frame shows it again.
void Plasma::hideSnow() {
	if (!snowing) return;
	const int xOffset = (canvasW - SW) / 2, yOffset = (canvasH - SH) / 2;
	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);
	for (Drop& drop : drops) {
		const bool sliding = &drop < &drops[256] && drop.state >= 0x4000;
		const int x = sliding? drop.state & 0x3FFF:
			clampColumn(drop.baseX + (drop.baseX >> 2) + sineMul16(drop.state & 0x3FF));
		if (drop.saved != noSavedPixel && readPixel(canvas, xOffset + x, yOffset + drop.y) == snowColour)
			writePixel(canvas, xOffset + x, yOffset + drop.y, drop.saved);
		drop.saved = noSavedPixel;
	}
	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);
	hidden = true;
}

void Plasma::stepDrops(SDL_Surface* picture, SDL_Surface* normal, SDL_Surface* highlighted) {
	const int xOffset = (canvasW - SW) / 2, yOffset = (canvasH - SH) / 2;
	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);

	auto splat = [&](int x, int y) {
		if (readPixel(canvas, xOffset + x, yOffset + y) >= 0x10) return;
		writePixel(canvas, xOffset + x, yOffset + y, snowColour);
		for (SDL_Surface* surface : {picture, normal, highlighted})
			if (surface) writePixel(surface, x, y, snowColour);
	};

	for (int i = 0; i < 512; ++i) {
		Drop& drop = drops[i];
		int y = drop.y;
		const std::uint16_t state = drop.state;

		if (i < 256 && state >= 0x4000) {
			int x = state & 0x3FFF;
			const int pos = y * 320 + x;
			if (pos >= 0xF8BE || y > 198 || x > 319) {
				seedDrop(i, true);
				continue;
			}
			if (drop.saved != noSavedPixel && readPixel(canvas, xOffset + x, yOffset + y) == snowColour)
				writePixel(canvas, xOffset + x, yOffset + y, drop.saved);

			if (readPixel(canvas, xOffset + x, yOffset + y + 1) < 0x10) {
				++y;
			} else if (x > 0 && readPixel(canvas, xOffset + x - 1, yOffset + y + 1) < 0x10) {
				--x;
				++y;
			} else if (x < 319 && readPixel(canvas, xOffset + x + 1, yOffset + y + 1) < 0x10) {
				++x;
				++y;
			} else {
				splat(x, y);
				seedDrop(i, true);
				continue;
			}

			if (y == 199) {
				splat(x, y);
				seedDrop(i, true);
				continue;
			}
			drop.saved = readPixel(canvas, xOffset + x, yOffset + y);
			writePixel(canvas, xOffset + x, yOffset + y, snowColour);
			drop.state = static_cast<std::uint16_t>(x + 0x4000);
			drop.y = y;
			continue;
		}

		const int x = drop.baseX + (drop.baseX >> 2);
		const int phase = state & 0x3FF;
		const int amplitude = ((state >> 10) & 0xF) - 8;
		const int currentX = clampColumn(x + sineMul16(phase));
		const int pos = y * 320 + currentX;
		if (pos < 0xF9FF && drop.saved != noSavedPixel &&
			readPixel(canvas, xOffset + currentX, yOffset + y) == snowColour)
			writePixel(canvas, xOffset + currentX, yOffset + y, drop.saved);

		drop.state = static_cast<std::uint16_t>(((phase + amplitude) & 0x3FF) + ((amplitude + 8) << 10));
		const int nextX = clampColumn(x + sineMul16(drop.state & 0x3FF));
		y += i > 255 ? 2 : 1;
		const int nextPos = y * 320 + nextX;
		if (y > 199) {
			seedDrop(i, true);
			continue;
		}
		if (nextPos < 0xF9FF) {
			const unsigned char below = readPixel(canvas, xOffset + nextX, yOffset + y);
			if (i < 256 && below > 15) {
				drop.state = static_cast<std::uint16_t>(nextX + 0x4000);
			} else {
				drop.saved = below;
				writePixel(canvas, xOffset + nextX, yOffset + y, snowColour);
			}
		}
		drop.y = y;
	}

	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);
}
