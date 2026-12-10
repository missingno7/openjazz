// Placeholder until the renderer is merged: draws nothing

#ifndef OJ_JJ1LEVELVIEW_H
#define OJ_JJ1LEVELVIEW_H
#include "jj1/sim/jj1sim.h"
class JJ1LevelView {
	public:
		explicit JJ1LevelView (const jj1::Sim&) {}
		void fadeTo (int, int, int, int) {}
		void fadeIn (int) {}
		void fadeBright (int) {}
		bool isFading () const { return false; }
		void pass () {}
		void draw () {}
};
#endif
