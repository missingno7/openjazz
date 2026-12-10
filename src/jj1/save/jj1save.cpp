
/**
 *
 * @file jj1save.cpp
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with savegames.
 *
 */

#include "jj1save.h"
#include "io/file.h"
#include "util.h"
#include "io/log.h"

#include <cstdint>
#include <cstring>
#include <ctime>

namespace {
	/// Borland System.Random uses the entire 32-bit product.
	unsigned int randomValue (uint32_t& seed, unsigned int range) {
		seed = seed * 0x08088405u + 1;
		return static_cast<unsigned int>((static_cast<uint64_t>(seed) * range) >> 32);
	}

	bool titleCharacter (unsigned char c) {
		return c == ' ' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
	}
}

bool JJ1Save::read (File& file) {

	valid = false;
	if (file.getSize() < 43) return false;
	file.seek(0, true);
	if (file.read(name, 1, 16) != 16) return false;
	name[16] = '\0';
	for (int i = 0; i < 16; i++)
		if (!titleCharacter(name[i])) return false;
	if (file.loadChar() != 0x1A) return false;

	uint32_t seed = static_cast<uint32_t>(file.loadInt());
	const int offset = 21 + randomValue(seed, 2000);
	if (offset + 22 > file.getSize()) return false;
	file.seek(offset, true);
	seed = static_cast<uint32_t>(file.loadInt());
	int words[8];
	for (int& word : words) word = file.loadShort() ^ randomValue(seed, 256);
	level = words[0];
	planet = words[1];
	difficulty = static_cast<difficultyType>(words[2]);
	startX = words[3];
	startY = words[4];
	episode = words[5];
	worldCount = words[6];
	bonusMapNo = words[7];
	cheated = file.loadShort();
	valid = true;
	return true;
}

void JJ1Save::write (File& file, uint32_t seed) const {

	for (int i = 0; i < 16; i++) {
		unsigned char c = i < static_cast<int>(std::strlen(name))? name[i]: ' ';
		if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
		file.storeChar(titleCharacter(c)? c: ' ');
	}
	file.storeChar(0x1A);
	file.storeInt(seed);
	int count = randomValue(seed, 2000);
	for (int i = 0; i < count; i++) file.storeChar(randomValue(seed, 256));
	file.storeInt(seed);
	const int words[8] = {level, planet, static_cast<int>(+difficulty), startX, startY, episode, worldCount, bonusMapNo};
	for (int word : words) file.storeShort(word ^ randomValue(seed, 256));
	file.storeShort(cheated);
	count = randomValue(seed, 1000);
	for (int i = 0; i < count; i++) file.storeChar(randomValue(seed, 256));
	const char greeting[34] = "try figure diz out! greetz, arjan";
	file.storeData(greeting, sizeof(greeting));
}

bool JJ1Save::load (int slot) {

	valid = false;
	if (slot < 0 || slot > 3) return false;
	char fileName[] = "SAVE.0";
	fileName[5] += slot;
	try {
		File file(fileName, PATH_TYPE_CONFIG | PATH_TYPE_GAME);
		return read(file);
	} catch (int) {
		return false;
	}
}

bool JJ1Save::save (int slot) const {

	if (!valid || slot < 0 || slot > 3) return false;
	char fileName[] = "SAVE.0";
	fileName[5] += slot;
	try {
		File file(fileName, PATH_TYPE_CONFIG, true);
		write(file, static_cast<uint32_t>(std::time(nullptr)));
		return true;
	} catch (int) {
		LOG_ERROR("Could not write %s", fileName);
		return false;
	}
}
