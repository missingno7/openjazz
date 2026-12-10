
/**
 *
 * @file jj1save.h
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2015-2026 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef OJ_JJ1SAVE_H
#define OJ_JJ1SAVE_H

#include "types.h"

#include <cstdint>


class File;

/// The on-disk SAVE.n record. Session state belongs to Game and Sim.
struct JJ1Save {
	char name[17] = {};
	bool valid = false;
	int level = 0;
	int planet = 0;
	difficultyType difficulty = difficultyType::Normal;
	int startX = 0, startY = 0;
	int episode = 0;
	int worldCount = 0;
	int bonusMapNo = 0;
	unsigned short cheated = 0;

	bool read (File& file);
	void write (File& file, uint32_t seed) const;
	bool load (int slot);
	bool save (int slot) const;

	const char* getName () const { return valid? name: "empty"; }
};

#endif
