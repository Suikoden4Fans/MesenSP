//What ares' own application gives to its cores: the base classes, and the functions of its library that the Nintendo 64 needs
#include <ares/ares.hpp>
#if defined(_WIN32)
	#include <nall/windows/windows.hpp>
#endif
#include <nall/gdb/server.hpp>
#include <ares/node/node.cpp>
#include <ares/memory/fixed-allocator.cpp>
#include <component/arcade/dip-switches.hpp>
#include <component/arcade/dip-switches.cpp>
#include <nall/instruction-set.cpp>
#include <nall/memory.cpp>
#include <nall/sljitAllocator.cpp>

namespace ares
{
	Platform* platform = nullptr;
	Debug _debug;
	atomic<bool> _runAhead = false;
	const u32 SerializerSignature = 0x31545342; //"BST1"
}

namespace nall::GDB
{
	Server server;
}
