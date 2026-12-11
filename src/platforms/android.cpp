
/**
 *
 * @file android.cpp
 *
 * Part of the OpenJazz project
 *
 * @par Licence:
 * Copyright (c) 2015-2024 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */

#include "android.h"

#ifdef __ANDROID__

#include <string>

#include "SDL_wrapper.h"
#include "io/file.h"
#include "util.h"

void AndroidPlatform::AddGamePaths() {
	const char* pref = SDL_GetPrefPath("eu.alister", "openjazz");
	if(pref) {
		gamePaths.add(createString(pref), PATH_TYPE_CONFIG|PATH_TYPE_TEMP);
	}

	const char* storage = SDL_GetAndroidExternalStoragePath();
	if(storage) {
		gamePaths.add(createString(storage), PATH_TYPE_SYSTEM|PATH_TYPE_GAME);
	}
}

void AndroidPlatform::ErrorNoDatafiles() {
	const char* storage = SDL_GetAndroidExternalStoragePath();
	std::string error = "Unable to find game data files. Please copy them to:\n\n";
	error += storage? storage: "the storage of this app";

	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenJazz", error.c_str(), nullptr);
}

#endif
