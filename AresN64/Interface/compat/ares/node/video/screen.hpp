//Takes the place of ares' own file: only keeps the picture that the video interface draws (VI::refresh), without a thread and without
//effects. The colors are those of Mesen ($00RRGGBB).
struct Screen : Video {
  DeclareClass(Screen, "video.screen")
  using Video::Video;

  Screen(string name = {}, u32 width = 0, u32 height = 0) : Video(name) {
    _pixels.resize(width * height);
  }

  auto pixels(bool = 0) -> std::span<u32> { return {_pixels.data(), _pixels.size()}; }
  auto viewportWidth() const -> u32 { return _viewportWidth; }
  auto viewportHeight() const -> u32 { return _viewportHeight; }

  auto setViewport(u32 x, u32 y, u32 width, u32 height) -> void {
    _viewportWidth = width;
    _viewportHeight = height;
  }

  auto resize(u32 width, u32 height) -> void {
    if(_pixels.size() != width * height) _pixels.assign(width * height, 0);
  }

  auto setRefresh(std::function<void ()> refresh) -> void { _refresh = refresh; }

  //Called when the picture is complete. The graphics card may still be working on it: it's only read when it's needed.
  auto frame() -> void { _pending = true; }

  //Returns false when there is no new picture
  auto update() -> bool {
    if(!_pending) return false;
    _pending = false;
    if(_refresh) _refresh();
    return true;
  }

  auto power() -> void {
    std::ranges::fill(_pixels, 0);
    _pending = false;
  }

  auto quit() -> void { _refresh = {}; }
  auto refreshRateHint(double) -> void {}
  auto setSize(u32, u32) -> void {}
  auto setScale(f64, f64) -> void {}
  auto setAspect(f64, f64) -> void {}
  auto setProgressive(bool = false) -> void {}
  auto setInterlace(bool) -> void {}
  auto colors(u32, std::function<n64 (n32)>) -> void {}

protected:
  std::vector<u32> _pixels;
  std::function<void ()> _refresh;
  u32  _viewportWidth = 0;
  u32  _viewportHeight = 0;
  bool _pending = false;
};
