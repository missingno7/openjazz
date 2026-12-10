
/**
 *
 * @file jj1level.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created OpenJazz.h
 * - 31st January 2006: Created level.h from parts of OpenJazz.h
 * - 4th February 2009: Created events.h from parts of level.h
 * - 19th March 2009: Created sprite.h from parts of level.h
 * - 30th March 2010: Created baselevel.h from parts of level.h
 * - 29th June 2010: Created jj2level.h from parts of level.h
 * - 1st August 2012: Renamed level.h to jj1level.h
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef _JJ1LEVEL_H
#define _JJ1LEVEL_H


#include "jj1/sim/jj1sim.h"
#include "level/level.h"

#include <memory>
#include <vector>


// Black palette index
#define LEVEL_BLACK 31


// Classes

class Font;
class JJ1LevelView;

/// JJ1 level: makes a simulation and its view playable
class JJ1Level : public Level, private jj1::SimOutput {

	private:
		std::vector<uint16_t> sharedMap; ///< The map as other players know it

		int  loadSounds ();
		void showTitle (const char* fileName);
#if OJ_DEBUG
		void applyDebugCheats ();
#endif
		int  askCheat ();
		int  playBonus ();
		int  gameOver ();
		int  playEnding ();
		int  finish ();
		jj1::Controls getControls ();
		void passMultiplayer ();

		void playSound   (int sound) override;
		void playSound   (int sound, int column) override;
		void setFastMusic (bool fast) override;
		void fadeTo      (int fadeSteps, int red, int green, int blue) override;
		void fadeIn      (int fadeSteps) override;
		void fadeBright  (int fadeSteps) override;

		std::unique_ptr<jj1::Sim> ownSim; ///< Simulation belonging to this level only

	protected:
		jj1::Sim& sim; ///< What happens
		std::unique_ptr<JJ1LevelView> view; ///< What it looks like
		std::unique_ptr<Font> font; ///< On-screen message font

		JJ1Level (Game* owner, std::unique_ptr<jj1::Sim> newSim);

		int  load (const char* fileName);
		int  getPasses () const;
		void start ();
		void pass (const jj1::Controls& controls);
		int  fadeOut ();
		bool handleSave (int slot) override;

	public:
		JJ1Level (Game* owner, const char* fileName, bool multi);
		~JJ1Level () override;

		int         getWorld () const { return sim.level.world; }
		bool        isWorldNew () const { return sim.newWorld; }
		void        receive (unsigned char* buffer) override;
		virtual int play ();

};

/// JJ1 level played as a demo
class JJ1DemoLevel : public JJ1Level {

	private:
		std::unique_ptr<unsigned char[]> macro; ///< Sequence of player control codes

	public:
		JJ1DemoLevel (Game* owner, const char* fileName);

		int play () override;

};


// Variables

EXTERN JJ1Level* level; ///< JJ1 level

#endif
