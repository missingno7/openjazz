
/**
 *
 * @file jj1levelplayer.h
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created OpenJazz.h
 * - 31st January 2006: Created player.h from parts of OpenJazz.h
 * - 24th June 2010: Created levelplayer.h from parts of player.h
 * - 29th June 2010: Created jj2levelplayer.h from parts of levelplayer.h
 * - 1st August 2012: Renamed levelplayer.h to jj1levelplayer.h
 *
 * @par Licence:
 * Copyright (c) 2005-2017 AJ Thomson
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 */


#ifndef _JJ1LEVELPLAYER_H
#define _JJ1LEVELPLAYER_H


#include "jj1/sim/jj1sim.h"
#include "level/levelplayer.h"

#include <array>


/// JJ1 level player: what players of a multiplayer game know of each other
class JJ1LevelPlayer final : public LevelPlayer {

	private:
		struct Shot { int16_t x, y; uint8_t sprite; };

		static constexpr int SHOTS = 8;

		uint8_t  anim; ///< Player's animation
		uint16_t frame;
		Shot     shots[SHOTS]; ///< Shots in the air. Sprite 0 = none

	public:
		explicit JJ1LevelPlayer (Player* parent);

		void update (const jj1::Sim& sim);
		void pass   (jj1::Sim& sim, int number, bool harmless);

		std::array<uint8_t, 256> getColours () const;

		void reset      (int startX, int startY) override;
		int  countBirds () override;
		void send       (unsigned char* buffer) override;
		void receive    (unsigned char* buffer) override;

};

#endif
