/**
 *
 * @file jj1menu.cpp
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
 * What JJ1 menus are made of, and the screens for high scores and bonus statistics.
 *
 */

#include "jj1menu.h"
#include "menu.h"
#include "io/controls.h"
#include "io/file.h"
#include "io/gfx/font.h"
#include "io/sound.h"
#include "jj1/jj1episodeutils.h"
#include "loop.h"
#include "plasma.h"
#include "io/log.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace {
	std::string encode (const char* text, bool capitals) {
		std::string result;
		const char* punctuation = ",.?-+=!#%&();:'\"";
		for (; *text; text++) {
			unsigned char c = *text;
			if (c >= 'a' && c <= 'z') c = capitals? c - 'a' + 1: c - 'a' + 27;
			else if (c >= 'A' && c <= 'Z') c = c - 'A' + 1;
			else if (c >= '0' && c <= '9') c = c - '0' + 53;
			else {
				const char* found = std::strchr(punctuation, c);
				c = found? 101 + (found - punctuation): 127;
			}
			result += static_cast<char>(c);
		}
		return result;
	}

	struct HiScore {
		char name[8] = {};
		int32_t score = 10000;
	};

	void loadScores (HiScore (&scores)[10]) {
		const char* defaults[] = {"ARJAN", "CLIFF", "NICK", "ROBERT", "TIM", "MARK", "NIGEL", "MIKE", "CRAIG", "JAMES"};
		for (int i = 0; i < 10; i++) std::strcpy(scores[i].name, defaults[i]);
		try {
			File file("HISCORES", PATH_TYPE_CONFIG | PATH_TYPE_GAME);
			if (file.getSize() != 120) return;
			HiScore loaded[10];
			for (auto& row : loaded) {
				const unsigned int length = file.loadChar();
				if (length > 7 || file.read(row.name, 1, 7) != 7) return;
				row.name[length] = 0;
				row.score = file.loadInt();
			}
			std::copy(std::begin(loaded), std::end(loaded), std::begin(scores));
		} catch (int) {
			// An absent or damaged table uses the original defaults.
		}
	}

	bool saveScores (const HiScore (&scores)[10]) {
		try {
			File file("HISCORES", PATH_TYPE_CONFIG, true);
			for (const auto& row : scores) {
				file.storeChar(std::strlen(row.name));
				file.storeData(row.name, 7);
				file.storeInt(row.score);
			}
			return true;
		} catch (int) {
			LOG_ERROR("Could not write HISCORES");
			return false;
		}
	}

	std::string scoreText (int32_t score) {
		std::string result = score < 0? "HACKED": std::to_string(score);
		const int length = result.size();
		if (length > 6) result = result.substr(0, length - 6) + "." + result.substr(length - 6, 2) + " MIL";
		else if (length > 3) result.insert(length - 3, ".");
		return result;
	}

	void drawScores (const HiScore (&scores)[10]) {
		using namespace jj1menu;
		panel(20, 15, 300, 190);
		text("high scores", 38, 16, 0, false);
		text("name", 94, 37, 8, false);
		text("episode", 28, 37, 8, false);
		text("score", 245, 37, 8, false);
		const int ox = (canvasW - SW) / 2, oy = (canvasH - SH) / 2;
		video.drawRect(ox + 24, oy + 57, 270, 1, 0xF1);
		video.drawRect(ox + 92, oy + 36, 1, 151, 0xF1);
		video.drawRect(ox + 198, oy + 36, 1, 151, 0xF1);
		for (int i = 0; i < 10; i++) {
			text(episodeTag(i), 54 - textWidth(episodeTag(i)) / 2, 60 + i * 12);
			text(scores[i].name, 94, 60 + i * 12);
			const auto score = scoreText(scores[i].score);
			text(score.c_str(), 292 - textWidth(score.c_str()), 60 + i * 12);
		}
	}
}

/// Menu samples have their own playback rates in the original.
void jj1menu::prepareSounds () {
	resampleSound(SE::JUMPA - 1, "JUMPA11", 13000);
	resampleSound(SE::ORB - 1, "ORB10S", 10000);
}

bool jj1menu::accept () {
	const bool space = controls.releaseKey(SDLK_SPACE);
	return controls.release(C_ENTER) || space;
}

void jj1menu::bevel (int x, int y, int width, int height, int light, int dark) {
	x += (canvasW - SW) / 2;
	y += (canvasH - SH) / 2;
	video.drawRect(x, y, width, 1, light);
	video.drawRect(x, y, 1, height, light);
	video.drawRect(x, y + height - 1, width, 1, dark);
	video.drawRect(x + width - 1, y, 1, height, dark);
}

void jj1menu::menuBox (int left, int top, int right, int bottom) {
	const int ox = (canvasW - SW) / 2, oy = (canvasH - SH) / 2;
	video.drawRect(ox + left, oy + top, right - left + 1, bottom - top + 1, 0x15);
	video.drawRect(ox + left + 4, oy + top + 21, right - left - 7, bottom - top - 24, 0x10);
	bevel(left + 4, top + 21, right - left - 7, bottom - top - 24, 0x1C, 0x24);
	bevel(left, top - 1, right - left + 2, bottom - top + 2, 0x24, 0x1C);
}

void jj1menu::panel (int left, int top, int right, int bottom) {
	const int ox = (canvasW - SW) / 2, oy = (canvasH - SH) / 2;
	// The title bar and border are the picture mapped to half brightness.
	unsigned char map[256];
	SDL_Color* palette = video.getPalette();
	for (int i = 0; i < 256; i++) {
		int nearest = 0, distance = 0x7FFFFFFF;
		for (int j = 0; j < 256; j++) {
			int r = palette[i].r / 2 - palette[j].r;
			int g = palette[i].g / 2 - palette[j].g;
			int b = palette[i].b / 2 - palette[j].b;
			const int d = r*r + g*g + b*b;
			if (d < distance) { distance = d; nearest = j; }
		}
		map[i] = i < 16? 0x22: nearest;
	}
	if (SDL_MUSTLOCK(canvas)) SDL_LockSurface(canvas);
	auto* pixels = static_cast<unsigned char*>(canvas->pixels);
	for (int y = top; y <= bottom; y++)
		for (int x = left; x <= right; x++) {
			auto& pixel = pixels[(oy + y) * canvas->pitch + ox + x];
			pixel = map[pixel];
		}
	if (SDL_MUSTLOCK(canvas)) SDL_UnlockSurface(canvas);
	video.drawRect(ox + left + 4, oy + top + 21, right - left - 7, bottom - top - 24, 0x10);
	bevel(left + 4, top + 21, right - left - 7, bottom - top - 24, 0xF1, 0xF2);
	bevel(left, top - 1, right - left + 2, bottom - top + 2, 0xF2, 0xF1);
}

int jj1menu::textWidth (const char* string, bool capitals) {
	const auto encoded = encode(string, capitals);
	return fontmn2->getSceneStringWidth(reinterpret_cast<const unsigned char*>(encoded.c_str()));
}

/// Write text in whatever colours the font has been given.
int jj1menu::glyphs (const char* string, int x, int y, bool capitals) {
	const auto encoded = encode(string, capitals);
	return fontmn2->showSceneString(reinterpret_cast<const unsigned char*>(encoded.c_str()),
		x + (canvasW - SW) / 2, y + (canvasH - SH) / 2, canvas) - (canvasW - SW) / 2;
}

int jj1menu::text (const char* string, int x, int y, int add, bool capitals) {
	fontmn2->mapPalette(0, 256, add, 256);
	const int end = glyphs(string, x, y, capitals);
	fontmn2->restorePalette();
	return end;
}

int jj1menu::fade (SDL_Color* palette, bool in, int steps) {
	SDL_Color work[256];
	for (int frame = 0; frame <= steps; frame++) {
		const int factor = (255 / steps) * (in? frame: steps - frame);
		for (int i = 0; i < 256; i++) {
			work[i] = palette[i];
			work[i].r = ((palette[i].r >> 2) * factor >> 8) << 2;
			work[i].g = ((palette[i].g >> 2) * factor >> 8) << 2;
			work[i].b = ((palette[i].b >> 2) * factor >> 8) << 2;
		}
		// changePalette copies the colours; setPalette would retain this stack array.
		video.changePalette(work, 0, 256);
		const unsigned int deadline = SDL_GetTicks() + 1000 / 70;
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		const unsigned int now = SDL_GetTicks();
		if (now < deadline) SDL_Delay(deadline - now);
	}
	return E_NONE;
}

/// Copy what is in the middle of the canvas.
jj1menu::SurfacePtr jj1menu::capture () {
	SurfacePtr picture(video.createSurface(nullptr, SW, SH));
	SDL_Rect source = {(canvasW - SW) / 2, (canvasH - SH) / 2, SW, SH};
	SDL_BlitSurface(canvas, &source, picture.get(), nullptr);
	return picture;
}

int jj1menu::highScores (Plasma& plasma, std::string& playerName, int episode, int score) {
	HiScore scores[10];
	loadScores(scores);
	bool entering = episode >= 0 && episode < 10 && score > scores[episode].score;
	std::string name = playerName.substr(0, 7);
	if (entering) {
		scores[episode].score = score;
		std::strcpy(scores[episode].name, name.c_str());
	}
	unsigned int until = globalTicks + 10000;
	plasma.hideSnow();
	drawScores(scores);
	const int ox = (canvasW - SW) / 2, oy = (canvasH - SH) / 2;
	SurfacePtr picture = capture();
	while (true) {
		plasma.hideSnow();
		if (entering) {
			video.drawRect(ox + 94, oy + 60 + episode * 12, 104, 10, 0x10);
			const int end = text(name.c_str(), 94, 60 + episode * 12, 8);
			if ((globalTicks / 210) & 1)
				video.drawRect(ox + end + 1, oy + 60 + episode * 12, 9, 10, 0xF6);
		}
		plasma.draw(picture.get());
		const int key = ::loop(entering? TYPING_LOOP: NORMAL_LOOP);
		if (key == E_QUIT) return E_QUIT;
		if (entering) {
			if (key > 0) playSound(SE::CUSTOM_27);
			if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
				playerName = name;
				std::strcpy(scores[episode].name, name.c_str());
				if (!saveScores(scores)) return E_FILE;
				entering = false;
				until = globalTicks + 30000;
				video.drawRect(ox + 94, oy + 60 + episode * 12, 104, 10, 0x10);
				text(name.c_str(), 94, 60 + episode * 12);
			} else if (key == SDLK_ESCAPE) break;
			else if (key == SDLK_BACKSPACE && !name.empty()) name.pop_back();
			else if (key >= 32 && key < 127 && name.size() < 7) {
				char c = key;
				if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
				if (c == ' ' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) name += c;
			}
		} else if (controls.hasInput() || controls.wasCursorReleased() || globalTicks >= until) break;
		SDL_Delay(1000 / 70);
	}
	return E_NONE;
}

int jj1menu::bonusStats (int finished, int gems, int time) {
	video.setPalette(menuPalette);
	video.clearScreen(0);
	panel(40, 40, 280, 160);
	bevel(54, 70, 212, 60, 0xF2, 0xF1);
	text("bonus round statistics", 58, 41, 0, false);
	text("stages finished", 72, 74);
	text(std::to_string(finished).c_str(), 220, 74);
	text("total gems", 72, 90);
	text(std::to_string(gems).c_str(), 220, 90);
	text("avg time", 72, 106);
	const int average = finished? time / finished: 0;
	char value[16];
	std::snprintf(value, sizeof(value), "%d:%02d", average / 60, average % 60);
	text(value, 220, 106);
	text("press any key to continue", 56, 140, 8);
	while (true) {
		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;
		if (controls.hasInput() || controls.wasCursorReleased()) break;
		SDL_Delay(1000 / 70);
	}
	return fade(menuPalette, false, 15);
}
