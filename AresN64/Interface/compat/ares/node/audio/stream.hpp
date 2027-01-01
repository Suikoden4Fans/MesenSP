//Takes the place of ares' own file: keeps the samples as the game sent them, with their rate. Mesen's mixer does the rest.
struct Stream : Audio {
  DeclareClass(Stream, "audio.stream")
  using Audio::Audio;

  //Samples with the same rate
  struct Block {
    f64 frequency;
    std::vector<s16> samples;
  };

  auto frequency() const -> f64 { return _frequency; }
  auto setChannels(u32) -> void {}
  auto setFrequency(f64 frequency) -> void { _frequency = frequency; }

  auto frame(f64 left, f64 right) -> void {
    if(_blocks.empty() || _blocks.back().frequency != _frequency) _blocks.push_back({_frequency, {}});
    auto& samples = _blocks.back().samples;
    samples.push_back((s16)(left  * 32768.0));
    samples.push_back((s16)(right * 32768.0));
  }

  auto blocks() -> std::vector<Block>& { return _blocks; }

protected:
  f64 _frequency = 44100.0;
  std::vector<Block> _blocks;
};
