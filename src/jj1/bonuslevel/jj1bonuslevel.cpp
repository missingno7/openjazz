/**
 *
 * @file jj1bonuslevel.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created bonus.c
 * - 3rd February 2009: Renamed bonus.c to bonus.cpp
 * - 1st August 2012: Renamed bonus.cpp to jj1bonuslevel.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the loading, running and freeing of bonus levels.
 *
 */


#include "jj1bonuslevel.h"
#include "jj1bonussim.h"
#include "jj1bonusview.h"

#include "game/game.h"
#include "io/controls.h"
#include "io/file.h"
#include "io/gfx/font.h"
#include "io/gfx/video.h"
#include "io/sound.h"
#include "loop.h"
#include "menu/menu.h"
#include "setup.h"

#include <cctype>
#include <cstdlib>
#include <cstring>


namespace {

constexpr int MACRO_LENGTH = 1024;

} // namespace


/**
 * Create a JJ1 bonus level.
 *
 * @param owner The current game
 * @param fileName Name of the file containing the level data, or of a recording
 */
JJ1BonusLevel::JJ1BonusLevel (Game* owner, const char* fileName) : Level(owner), demo(tolower(fileName[0]) == 'm') {

	if (demo) {

		File file(fileName, PATH_TYPE_GAME);
		const int mapNo = file.loadShort();

		// Other parts of the header are meant for levels
		file.seek(3 * 2);

		std::unique_ptr<unsigned char[]> macro(file.loadBlock(MACRO_LENGTH));

		showTitle(mapNo);
		sim = std::make_unique<jj1::BonusSim>(mapNo, +jj1::NORMAL);
		sim->startMacro(macro.get(), MACRO_LENGTH);

	} else {

		const int mapNo = atoi(strrchr(fileName, '.') + 1);

		showTitle(mapNo);
		sim = std::make_unique<jj1::BonusSim>(mapNo, +game->getDifficulty());

	}

	view = std::make_unique<JJ1BonusView>(*sim);
	sim->setOutput(this);

	loadSounds("SOUNDS.009");

	for (int i = 0; i < jj1::BonusSim::SOUNDS; i++) resampleSound(i, sim->sounds[i].c_str(), sim->soundRates[i]);

}


/**
 * Delete the JJ1 bonus level.
 */
JJ1BonusLevel::~JJ1BonusLevel () {

	loadSounds("SOUNDS.000");

	video.setTitle(nullptr);

}


/**
 * Show which level is being loaded.
 *
 * @param mapNo Number of the bonus stage
 */
void JJ1BonusLevel::showTitle (int mapNo) {

	static const char* const numbers[] = {"ONE", "TWO", "THREE"};

	const std::string title = std::string("LOADING BONUS LEVEL ") + numbers[mapNo % 3];

	video.setTitle("Bonus Level");

	video.setPalette(menuPalette);
	video.clearScreen(0);
	fontmn2->showStringCentered(title.c_str());

	::loop(NORMAL_LOOP);

}


/**
 * Process data received from server. Bonus levels have a single player.
 */
void JJ1BonusLevel::receive (unsigned char* /* buffer */) {

}


/**
 * Get the number of collected gems.
 *
 * @return Number of gems
 */
int JJ1BonusLevel::getGems () const {

	return sim->gems;

}


/**
 * Get the time that is left.
 *
 * @return Time, in seconds
 */
int JJ1BonusLevel::getTimeLeft () const {

	return sim->timeLeft;

}


// What the simulation wants to be heard and seen

void JJ1BonusLevel::playSound (int sound) {

	::playSound(static_cast<SE::Type>(sound));

}


void JJ1BonusLevel::fadeTo (int fadeSteps, int red, int green, int blue) {

	view->fadeTo(fadeSteps, red, green, blue);

}


/**
 * Determine how many passes are due.
 *
 * @return Number of passes
 */
int JJ1BonusLevel::getPasses () const {

	if (paused) return 0;

	const double rate = jj1::passRate(sim->difficulty) / (setup.slowMotion? 2000.0: 1000.0);

	return static_cast<int>(ticks * rate) - static_cast<int>(steps);

}


/**
 * Get the player's input.
 *
 * @return Input for one pass
 */
jj1::Controls JJ1BonusLevel::getControls () {

	jj1::Controls input;

	if (demo) return input;

	input.up = controls.getState(C_UP);
	input.down = controls.getState(C_DOWN);
	input.left = controls.getState(C_LEFT);
	input.right = controls.getState(C_RIGHT);
	input.fire = controls.getState(C_FIRE);
	input.jump = controls.getState(C_JUMP) || controls.getState(C_SWIM);

	return input;

}


/**
 * Process an iteration of a demo.
 *
 * @return Error code, E_RETURN if the player wants the demo to end
 */
int JJ1BonusLevel::demoLoop () {

	const int key = ::loop(TYPING_LOOP);

	if (key == E_QUIT) return E_QUIT;

	// Any key ends the demo

	if ((key > 0) || controls.release(C_ESCAPE) || controls.release(C_ENTER) || controls.release(C_FIRE) ||
		controls.wasCursorReleased()) return E_RETURN;

	timeCalcs();

	return E_NONE;

}


/**
 * Wait for the player to continue.
 *
 * @return Error code
 */
int JJ1BonusLevel::pause () {

	const unsigned int start = globalTicks;
	int passes = 0;
	int y = 187, speed = -13;

	pauseMusic(true);

	while (true) {

		const int key = ::loop(TYPING_LOOP);

		if (key == E_QUIT) return E_QUIT;

		const bool leave = (key > 0) || controls.release(C_ENTER) || controls.release(C_FIRE) ||
			controls.release(C_PAUSE) || controls.wasCursorReleased();

		if (leave && (speed == 0)) break;

		const int target = static_cast<int>((globalTicks - start) * jj1::PASS_RATE / 1000.0);

		for (; (passes < target) && (speed < 0); passes++) {

			sim->animate();
			view->pausePass(passes, y);

			y += speed;
			if (passes % 2 == 0) speed++;

		}

		view->draw();

	}

	// What has been pressed is not meant for the game

	controls.loop();

	for (int i = 0; i < CONTROLS; i++) controls.release(i);

	view->endPause();
	pauseMusic(false);

	tickOffset = globalTicks - ticks;

	return E_NONE;

}


/**
 * Show the rest of the final fade, and end the sound.
 *
 * @return Error code
 */
int JJ1BonusLevel::fadeOut () {

	while (view->isFading()) {

		if (::loop(NORMAL_LOOP) == E_QUIT) return E_QUIT;

		timeCalcs();

		for (int passes = getPasses(); passes > 0; passes--) {

			view->pass(false);
			fadeVolumes(4, 0);
			steps++;

		}

		view->draw();

	}

	stopMusic();
	stopSounds();

	return E_NONE;

}


/**
 * Play the bonus level.
 *
 * @return Error code
 */
int JJ1BonusLevel::play () {

	bool pmessage = false, pmenu = false;
	int option = 0;

	ticks = prevTicks = steps = 0;
	tickOffset = globalTicks;

	playMusic(sim->music.c_str());

	while (!sim->isOver()) {

		// Menus return to this palette
		memcpy(palette, view->getPalette(), sizeof(palette));

		int ret = demo? demoLoop(): loop(pmenu, option, pmessage);

		if (ret == E_QUIT) return E_QUIT;

		if (ret < 0) {

			if (demo) return E_NONE;

			view->fadeTo((ret == E_RETURN)? 0xF: 7, 0, 0, 0);
			paused = false;

			return (fadeOut() == E_QUIT)? E_QUIT: ret;

		}

		if (pmessage) {

			pmessage = paused = false;

			if (!pmenu && view->isIntroOver() && (sim->levelEndTimer == 0) && (pause() == E_QUIT)) return E_QUIT;

		}

		for (int passes = getPasses(); (passes > 0) && !sim->isOver(); passes--) {

			sim->pass(getControls());
			view->pass(true);
			steps++;

			if (sim->levelEndTimer > 0) fadeVolumes(4, 0);

		}

		view->draw();

		drawOverlay(0, pmenu, option, 0, 31, 16);

	}

	if (fadeOut() == E_QUIT) return E_QUIT;

	if (demo) return E_NONE;

	return (sim->result == jj1::BONUS_WON)? WON: LOST;

}
