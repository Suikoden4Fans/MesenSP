#pragma once

//Takes the place of ares' own file: its messages about unusual things that a game does go to Mesen's log
namespace ares {

struct Debug {
  template<typename... P> auto unhandled(P&&... p) -> void { log({std::forward<P>(p)...}); }
  template<typename... P> auto unimplemented(P&&... p) -> void { log({std::forward<P>(p)...}); }
  template<typename... P> auto unusual(P&&... p) -> void { log({std::forward<P>(p)...}); }
  template<typename... P> auto unverified(P&&... p) -> void { log({std::forward<P>(p)...}); }

  auto reset() -> void;

private:
  auto log(const string& text) -> void;

  std::vector<string> _messages;
};

extern Debug _debug;

}

#define debug(function, ...) if constexpr(1) ares::_debug.function(__VA_ARGS__)
