// A tiny pull-model synthesizer: render(buf, n) fills mono 16-bit samples until the
// song ends. No allocation, no platform dependencies, so it's unit-tested on the host.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "song.h"

class SongPlayer {
 public:
  SongPlayer(const Note *notes, size_t count, float bpm, uint32_t sampleRate, float volume);
  // Fills up to n samples, returns how many were written (0 = song finished).
  size_t render(int16_t *out, size_t n);
  uint32_t totalSamples() const;
  static uint32_t noteSamples(const Note &note, float bpm, uint32_t sampleRate);

  static constexpr float ATTACK_S = 0.01f, DECAY_S = 0.25f, SUSTAIN = 0.6f;
  static constexpr float GATE = 0.88f;   // fraction of a note before release starts

 private:
  void startNote();
  const Note *notes_;
  size_t count_, index_ = 0;
  float bpm_, volume_;
  uint32_t rate_;
  uint32_t pos_ = 0, total_ = 0, gate_ = 0, attackN_, decayN_;
  uint32_t phase_ = 0, phaseInc_ = 0;
  float gateLevel_ = 0;
};
