/**
 *
 * @file jj1bonuslevel.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 3rd February 2009: Created bonus.h
 * - 1st August 2012: Renamed bonus.h to jj1bonuslevel.h
 *
 * @par Licence:
 * Copyright (c) 2009-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef _BONUS_H
#define _BONUS_H


#include "jj1/sim/jj1sim.h"
#include "level/level.h"

#include <memory>


namespace jj1 {

class BonusSim;

} // namespace jj1

class JJ1BonusView;

/// JJ1 bonus level: makes a bonus stage and its view playable
class JJ1BonusLevel : public Level, private jj1::SimOutput {

	private:
		std::unique_ptr<jj1::BonusSim> sim;
		std::unique_ptr<JJ1BonusView>  view;

		bool demo; ///< Whether or not recorded input is being played

		void showTitle (int mapNo);
		jj1::Controls getControls ();
		int  getPasses () const;
		int  demoLoop  ();
		int  pause     ();
		int  fadeOut   ();

		void playSound (int sound) override;
		void fadeTo    (int steps, int red, int green, int blue) override;

	public:
		JJ1BonusLevel (Game* owner, const char* fileName);
		~JJ1BonusLevel () override;

		int  getGems     () const;
		int  getTimeLeft () const;
		int  play        ();
		void receive     (unsigned char* buffer) override;

};

#endif
