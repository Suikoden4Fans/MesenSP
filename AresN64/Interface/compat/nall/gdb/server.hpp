#pragma once

#include <nall/maybe.hpp>
#include <nall/string.hpp>
#include <functional>
#include <vector>

//Takes the place of ares' server for external debuggers: Mesen has its own debugger. These are the calls that ares' processor makes.
namespace nall::GDB {

enum class Signal : u8 { ILL, TRAP, ABORT, FPE, BUS, SEGV, SYS, URG, STOP, WINCH, LOST };

struct Server {
  struct {
    std::function<string (u64, u32)> read;
    std::function<void (u64, std::vector<u8>)> write;
    std::function<u64 (u64)> normalizeAddress;
    std::function<string ()> regReadGeneral;
    std::function<void (const string&)> regWriteGeneral;
    std::function<string (u32)> regRead;
    std::function<bool (u32, u64)> regWrite;
    std::function<void (u64)> emuCacheInvalidate;
    std::function<string ()> targetXML;
  } hooks;

  //The frame that is running ends here: the debugger has loaded a state
  bool stopFrame = false;

  auto reportSignal(Signal, u64) -> bool { return false; }
  auto reportPC(u64) const -> bool { return !stopFrame; }
  auto reportMemRead(u64, u32) const -> void {}
  auto reportMemWrite(u64, u32) const -> void {}
  auto hasBreakpointAt(u64) const -> bool { return false; }
  auto hasWatchpoints() const -> bool { return false; } //See N64Debug.h
  auto hasClient() const -> bool { return false; }
  auto getPcOverride() const -> maybe<u64> { return nothing; }
  auto updateLoop() -> void {}
};

extern Server server;

}
