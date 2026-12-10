/** @file jj1levelpalette.cpp
 * Part of OpenJazz, licensed under the GNU GPL version 2 or later.
 */
#include "jj1levelpalette.h"
#include "jj1/sim/jj1sim.h"
#include "io/file.h"
#include <algorithm>

JJ1LevelPalette::JJ1LevelPalette (const jj1::Sim& simulation): sim(simulation) {}

void JJ1LevelPalette::load (File& file) {
	// File expands DAC colours to eight bits; retain the exact original values for arithmetic.
	SDL_Color colours[256] = {};
	file.loadPalette(colours);
	for (int i = 0; i < 256; i++) base[i] = {{uint8_t(colours[i].r >> 2), uint8_t(colours[i].g >> 2), uint8_t(colours[i].b >> 2)}};
	for (int part = 0; part < 2; part++) {
		file.loadPalette(colours);
		for (int i = 0; i < 256; i++) sky[part * 256 + i] = {{uint8_t(colours[i].r >> 2), uint8_t(colours[i].g >> 2), uint8_t(colours[i].b >> 2)}};
	}
	sky[255] = sky[256];
	sky[511] = sky[0];
	std::copy_n(sky.begin(), 256, sky.begin() + 512);
	level = base;
	if (sim.level.hasWater()) {
		const int row = std::max(0, int(sim.level.waterLevel) - 167) / 3;
		// LOADER repeats part 1 in the middle branch; this is intentional.
		if (row > 511) {
			level[127] = sky[512 + row - 511];
			std::fill(sky.begin() + 512 + row - 511, sky.end(), level[127]);
		} else if (row > 255) {
			level[127] = sky[256 + row - 255];
			std::fill(sky.begin() + 256, sky.begin() + 512, level[127]);
		} else {
			level[127] = sky[row];
			std::fill(sky.begin() + row, sky.end(), level[127]);
		}
		for (int i = 0; i < 128; i++) {
			const int r = base[i][0], g = base[i][1], b = base[i][2];
			int rr = r / 2, gg = g / 2 + 8, bb = b - b / 4;
			switch (sim.level.theme) {
				case 4: rr = r / 4; gg = g / 2 + 30; bb = b / 2 + 10; break;
				case 5: rr = 23 - r / 4; gg = 43 - g / 2; bb = 33 - b / 2; break;
				case 6: rr = r * 3 / 4 + 15; gg = g * 2 / 3; bb = b * 3 / 4 + 15; break;
				case 7: rr = r + r / 4; gg = g + g / 4; bb = b / 4; break;
			}
			level[i + 128] = {{uint8_t(std::min(rr, 63)), uint8_t(std::min(gg, 63)), uint8_t(std::min(bb, 63))}};
		}
		if (sim.level.theme == 11) level[255] = {{0, 0, 63}};
	}
	current = level;
	// StartLevel animates once in the full gradient redraw, then once explicitly.
	if (!sim.level.hasWater() || sim.scrollY < std::max(0, int(sim.level.waterLevel) - 167)) animate();
	animate();
	shown = current;
	if (sim.level.theme == 11 && sim.scrollY >= sim.waterLevel) {
		const int depth = sim.scrollY - sim.waterLevel;
		shown[255] = {{0, 0, uint8_t(63 * (depth > 510? 0: 255 - depth / 2) >> 8)}};
	}
	updateDisplay();
}

void JJ1LevelPalette::animate () {
	const int theme = sim.level.theme;
	if (theme == 2) {
		const int row = std::max(0, int(sim.scrollY) - 10);
		for (int i = 0; i < 100; i++) current[156 + ((row / 2 + i) % 100)] = sky[std::min(row / 3 + i, 767)];
	} else if ((theme == 11) && (sim.scrollY >= sim.waterLevel)) {
		const int depth = sim.scrollY - sim.waterLevel;
		const int light = depth > 510? 0: 255 - depth / 2;
		for (int i = 128; i < 240; i++)
			for (int c = 0; c < 3; c++) current[i][c] = level[i][c] * light >> 8;
		// The original sends FFh to the DAC but stores its blue in FadeWork instead
		// of CurPal: a fade therefore uses the un-darkened FFh from LevelPal.
	} else if (theme == 8) {
		for (int n = 0; n < 8; n++)
			for (int m = 0; m < 8; m++) current[128 + (((n + (sim.scrollY >> 2)) & 7) * 8) + ((m + (sim.scrollX >> 2)) & 7)] = base[128 + m + n * 8];
	} else if (theme == 9) {
		for (int i = 0; i < 32; i++) current[128 + (((sim.scrollX >> 1) + i + sim.scrollY) & 31)] = base[128 + i];
	}
	if ((theme >= 8) && (theme <= 10)) {
		const int first = theme == 8? 192: theme == 9? 160: 128;
		for (int ring = first; ring <= 192; ring += 32)
			for (int i = 0; i < 32; i++) current[ring + i] = base[ring + ((sim.tick + i) & 31)];
	}
	if (sim.frameParity) {
		cycle = (cycle + 1) & 7;
		for (int bank = 0; bank < 2; bank++) {
			if (bank && (!sim.level.hasWater() || (sim.scrollY + 167 < sim.waterLevel))) continue;
			const int offset = bank * 128;
			for (int i = 0; i < 4; i++) current[offset + 112 + i] = level[offset + 112 + ((cycle + 4 - i) & 3)];
			for (int i = 0; i < 8; i++) current[offset + 116 + i] = level[offset + 116 + ((i - cycle - 1) & 7)];
			for (int i = 0; i < 3; i++) current[offset + 124 + i] = level[offset + 124 + ((cycle + 3 - i) % 3)];
		}
	}
}

void JJ1LevelPalette::fadeTo (int steps, int red, int green, int blue) {
	flash.fill({{uint8_t(std::max(0, std::min(red, 63))), uint8_t(std::max(0, std::min(green, 63))), uint8_t(std::max(0, std::min(blue, 63)))}});
	fadeStep = 0;
	fadeSteps = std::max(1, steps);
	fading = true;
	fadingIn = false;
}

void JJ1LevelPalette::fadeIn (int steps) {
	if (previousRespawn && !sim.respawnTimer) flash.fill({{0, 0, 0}});
	fadeStep = 0;
	fadeSteps = std::max(1, steps);
	fading = fadingIn = true;
}

void JJ1LevelPalette::fadeFrom (int steps, int red, int green, int blue) {
	fadeTo(steps, red, green, blue);
	fadeIn(steps);
	shown = flash;
	updateDisplay();
}

void JJ1LevelPalette::fadeBright (int steps) {
	flash = current;
	for (auto& colour: flash) {
		colour[0] = std::min(63, 2 * (colour[0] + 15));
		colour[1] /= 2;
		colour[2] /= 2;
	}
	fadeStep = 0;
	fadeSteps = std::max(1, steps);
	fading = true;
	fadingIn = false;
}

void JJ1LevelPalette::pass () {
	animate();
	if (fading) {
		const int factor = ((256 / fadeSteps) * fadeStep) & 255;
		const Palette& start = fadingIn? flash: current;
		const Palette& target = fadingIn? current: flash;
		for (int i = 0; i < 256; i++) for (int c = 0; c < 3; c++) {
			const int delta = int(target[i][c]) - start[i][c];
			// VGA subtracts the truncated absolute product: rounding is towards Start.
			shown[i][c] = start[i][c] + (delta < 0? -((-delta * factor) >> 8): (delta * factor) >> 8);
		}
		if (++fadeStep > fadeSteps) {
			fading = false;
			current = target;
		}
	} else {
		// Palette animation writes only its own ranges to the DAC after a fade.
		// Non-animated colours keep the last StepFade result until another fade starts.
		const int theme = sim.level.theme;
		for (int i = 0; i < 256; i++) {
			const bool themeColour = (theme == 2 && i >= 156) ||
				(theme == 8 && i >= 128 && i < 224) ||
				((theme == 9 || theme == 10) && i >= 128 && i < 224) ||
				(theme == 11 && sim.scrollY >= sim.waterLevel && ((i >= 128 && i < 240) || i == 255));
			const bool ring = sim.frameParity && ((i >= 112 && i < 127) ||
				(sim.level.hasWater() && sim.scrollY + 167 >= sim.waterLevel && i >= 240 && i < 255));
			if (themeColour || ring) shown[i] = current[i];
		}
		if (theme == 11 && sim.scrollY >= sim.waterLevel) {
			const int depth = sim.scrollY - sim.waterLevel;
			shown[255] = {{0, 0, uint8_t(63 * (depth > 510? 0: 255 - depth / 2) >> 8)}};
		}
	}
	previousRespawn = sim.respawnTimer;
	updateDisplay();
}

void JJ1LevelPalette::updateDisplay () {
	for (int i = 0; i < 256; i++) {
		display[i].r = (shown[i][0] << 2) + (shown[i][0] >> 4);
		display[i].g = (shown[i][1] << 2) + (shown[i][1] >> 4);
		display[i].b = (shown[i][2] << 2) + (shown[i][2] >> 4);
#if OJ_SDL2 || OJ_SDL3
		display[i].a = 255;
#endif
	}
}
