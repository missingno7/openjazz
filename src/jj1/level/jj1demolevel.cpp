
/**
 *
 * @file jj1demolevel.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created level.c
 * - 22nd July 2008: Created levelload.c from parts of level.c
 * - 3rd February 2009: Renamed level.c to level.cpp and levelload.c to
 *                    levelload.cpp
 * - 18th July 2009: Created demolevel.cpp from parts of level.cpp and
 *                 levelload.cpp
 * - 1st August 2012: Renamed demolevel.cpp to jj1demolevel.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the loading and playing of demo levels.
 *
 */


#include "jj1level.h"
#include "jj1levelview.h"

#include "io/controls.h"
#include "io/file.h"
#include "io/gfx/font.h"
#include "io/gfx/video.h"
#include "loop.h"
#include "util.h"


namespace {

constexpr int MACRO_LENGTH = 1024;

/// What the original's random number generator is left with by its menu
constexpr uint32_t DEMO_SEED = 0xF2DB0F9D;

} // namespace


/**
 * Create a JJ1 demo.
 *
 * @param owner The current game
 * @param fileName Name of the file containing the macro data.
 */
JJ1DemoLevel::JJ1DemoLevel (Game* owner, const char* fileName) :
	JJ1Level(owner, std::make_unique<jj1::Sim>()) {

	File file(fileName, PATH_TYPE_GAME);

	// Check this is a normal level
	if (file.loadShort() != jj1::NO_BONUS) throw E_DEMOTYPE;

	// Level file to load
	const int number = file.loadShort(9);
	const int world = file.loadShort(999);
	std::unique_ptr<char[]> levelFile(createFileName("LEVEL", number, world));

	file.loadShort(); // Difficulty, ignored by the original

	macro.reset(file.loadBlock(MACRO_LENGTH));

	sim.newGame();
	sim.difficulty = jj1::NORMAL;
	sim.randomSeed = DEMO_SEED;
	sim.startMacro(macro.get(), MACRO_LENGTH, 0);

	const int ret = load(levelFile.get());

	if (ret < 0) throw ret;

}


/**
 * Play the demo.
 *
 * @return Error code
 */
int JJ1DemoLevel::play () {

	start();

	while (!sim.isOver()) {

		const int key = ::loop(TYPING_LOOP);

		if (key == E_QUIT) return E_QUIT;

		// Any key ends the demo

		if ((key > 0) || controls.release(C_ESCAPE) || controls.release(C_ENTER) || controls.release(C_FIRE) ||
			controls.wasCursorReleased()) return E_NONE;

		timeCalcs();

		for (int passes = getPasses(); (passes > 0) && !sim.isOver(); passes--) {

			pass(jj1::Controls());
			steps++;

		}

		view->draw();

	}

	return fadeOut();

}
