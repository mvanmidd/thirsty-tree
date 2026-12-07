#include "synth.h"
#include <math.h>

static const int TABLE_N = 256;
static int16_t wave[TABLE_N];
static bool waveReady = false;

SongPlayer::SongPlayer(const Note *notes, size_t count, float bpm, uint32_t sampleRate, float volume)
    : notes_(notes), count_(count), bpm_(bpm), volume_(volume), rate_(sampleRate) {
  if (!waveReady) {
    // Sine plus a little 2nd harmonic: carries better on small speakers.
    for (int i = 0; i < TABLE_N; i++) {
      float x = 2 * (float)M_PI * i / TABLE_N;
      wave[i] = (int16_t)(32000 * (0.8f * sinf(x) + 0.2f * sinf(2 * x)));
    }
    waveReady = true;
  }
  attackN_ = (uint32_t)(ATTACK_S * rate_);
  decayN_ = (uint32_t)(DECAY_S * rate_);
  if (count_) startNote();
}

uint32_t SongPlayer::noteSamples(const Note &note, float bpm, uint32_t sampleRate) {
  return (uint32_t)(note.beats * 60.0f / bpm * sampleRate + 0.5f);
}

uint32_t SongPlayer::totalSamples() const {
  uint32_t t = 0;
  for (size_t i = 0; i < count_; i++) t += noteSamples(notes_[i], bpm_, rate_);
  return t;
}

void SongPlayer::startNote() {
  const Note &n = notes_[index_];
  pos_ = 0;
  total_ = noteSamples(n, bpm_, rate_);
  gate_ = (uint32_t)(total_ * GATE);
  phase_ = 0;
  float freq = n.midi ? 440.0f * powf(2.0f, (n.midi - 69) / 12.0f) : 0;
  phaseInc_ = (uint32_t)(freq / rate_ * 4294967296.0);
}

size_t SongPlayer::render(int16_t *out, size_t n) {
  size_t written = 0;
  while (written < n && index_ < count_) {
    if (pos_ >= total_) {
      if (++index_ >= count_) break;
      startNote();
      continue;
    }
    float s = 0;
    if (notes_[index_].midi) {
      float env;
      if (pos_ < attackN_) env = (float)pos_ / attackN_;
      else if (pos_ < attackN_ + decayN_) env = 1 - (1 - SUSTAIN) * (float)(pos_ - attackN_) / decayN_;
      else env = SUSTAIN;
      if (pos_ < gate_) gateLevel_ = env;
      else env = gateLevel_ * (float)(total_ - pos_) / (total_ - gate_);   // linear release to 0
      s = wave[phase_ >> 24] * env * volume_;
      phase_ += phaseInc_;
    }
    out[written++] = (int16_t)s;
    pos_++;
  }
  return written;
}
