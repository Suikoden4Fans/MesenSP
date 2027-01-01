//Takes the place of ares' own file (see N64Vulkan.cpp)
namespace ares::Nintendo64 {

struct Vulkan {
  auto load(Node::Object = {}) -> bool;
  auto unload() -> void;

  auto render() -> bool;
  auto frame() -> void;
  auto writeWord(u32 address, u32 data) -> void;
  auto scanoutAsync(bool field) -> bool;
  auto mapScanoutRead(const u8*& rgba, u32& width, u32& height) -> void;
  auto unmapScanoutRead() -> void;
  auto endScanout() -> void;
  auto crashed() -> const char*;

  //False when this computer has no graphics card that can be used
  static auto supported() -> bool;
  //The settings below have changed: starts the graphics again, and keeps what the game has done
  auto restart() -> void;
  auto serialize(serializer& s) -> void;

  struct Implementation;
  Implementation* implementation = nullptr;

  bool enable = true;
  bool disableVideoInterfaceProcessing = false;
  bool weaveDeinterlacing = false;
  u32  internalUpscale = 1;  //1, 2, 4, 8
  bool supersampleScanout = false;
  u32  outputUpscale = 1;
};

extern Vulkan vulkan;

}
