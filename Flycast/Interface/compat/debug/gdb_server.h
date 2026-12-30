#pragma once
//Takes the place of Flycast's file: the engine calls the debugger of this project (see DreamcastDebug.h)
#include "types.h"

namespace debugger
{
	//(Flycast's own debugger throws it)
	struct Stop
	{};

	static inline void init(int port) {}
	static inline void term() {}
	static inline void run() {}
	static inline void debugTrap(u32 event) {}
	static inline void subroutineReturn() {}

	//Calls (ignored: they are seen as instructions), interrupts and exceptions
	void subroutineCall();
}
