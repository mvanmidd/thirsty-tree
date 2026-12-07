// O Christmas Tree (O Tannenbaum): 3/4 time, F major, quarter note = 1 beat.
// Written at concert pitch (pickup = middle C), played SONG_TRANSPOSE semitones higher: tiny
// speakers can't reproduce ~260 Hz cleanly, and are louder and cleaner around 500-1200 Hz.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct Note {
  uint8_t midi;   // MIDI note number; 0 = rest
  float beats;
};

#define SONG_TRANSPOSE 12   // one octave up
#define SONG_NOTE(m, b) {(uint8_t)((m) + SONG_TRANSPOSE), (b)}

// "O Christmas tree, O Christmas tree, how lovely are thy branches"
#define THIRSTY_PHRASE_A \
  SONG_NOTE(60, 1), \
  SONG_NOTE(65, .75f), SONG_NOTE(65, .25f), SONG_NOTE(65, 1.5f), SONG_NOTE(67, .5f), \
  SONG_NOTE(69, .75f), SONG_NOTE(69, .25f), SONG_NOTE(69, 1.5f), SONG_NOTE(69, .5f), \
  SONG_NOTE(67, .5f), SONG_NOTE(69, .5f), SONG_NOTE(70, 1), SONG_NOTE(64, 1), \
  SONG_NOTE(67, 1), SONG_NOTE(65, 1)

// "Not only green in summertime, no, also in the winter's snow"
#define THIRSTY_PHRASE_B \
  SONG_NOTE(72, 1), \
  SONG_NOTE(72, .5f), SONG_NOTE(69, .5f), SONG_NOTE(74, 1.5f), SONG_NOTE(72, .5f), \
  SONG_NOTE(72, .5f), SONG_NOTE(70, .5f), SONG_NOTE(70, 1), \
  SONG_NOTE(70, 1), \
  SONG_NOTE(70, .5f), SONG_NOTE(67, .5f), SONG_NOTE(72, 1.5f), SONG_NOTE(70, .5f), \
  SONG_NOTE(70, .5f), SONG_NOTE(69, .5f), SONG_NOTE(69, 1)

// Each phrase opens with a 1-beat pickup. That pickup completes the previous phrase's
// last bar (2 beats), so the phrases join with no extra rests. ~30 s at 100 BPM.
static const Note SONG[] = {THIRSTY_PHRASE_A, THIRSTY_PHRASE_A, THIRSTY_PHRASE_B,
                            THIRSTY_PHRASE_A, {0, 1}};
static const size_t SONG_LEN = sizeof(SONG) / sizeof(SONG[0]);

// The first line alone (~8 s, includes the lowest notes): used by the volume sweep.
static const Note FIRST_LINE[] = {THIRSTY_PHRASE_A};
static const size_t FIRST_LINE_LEN = sizeof(FIRST_LINE) / sizeof(FIRST_LINE[0]);
#undef SONG_NOTE

// Low-battery warning: a falling arpeggio (E6 C6 G5 E5), clearly unlike the song or the beeps.
static const Note LOW_BATTERY_WARNING[] = {{0, 0.5f}, {88, 0.3f}, {84, 0.3f}, {79, 0.3f}, {76, 0.8f}};
static const size_t LOW_BATTERY_WARNING_LEN = sizeof(LOW_BATTERY_WARNING) / sizeof(LOW_BATTERY_WARNING[0]);
