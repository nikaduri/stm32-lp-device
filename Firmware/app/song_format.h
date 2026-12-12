/**
 * @file    song_format.h
 * @brief   Song data format shared by music.c and song_data.c (music
 *          workstream internal; other modules use music.h).
 *
 * One byte per event:  bits 7..3 = pitch code, bits 2..0 = duration code.
 *
 *   pitch code 0       rest
 *   pitch code 1..30   note, sounding MIDI number = SongDef.base_midi + code - 1
 *   pitch code 31      tie: lengthens the previous note (no new attack)
 *
 *   duration code 0..7 = 1, 2, 3, 4, 6, 8, 12, 16 sixteenth notes
 *
 * A song is monophonic and plays once. Each note sounds for its length minus
 * a short articulation gap, unless a tie follows it.
 */
#ifndef APP_SONG_FORMAT_H
#define APP_SONG_FORMAT_H

#include <stdint.h>
#include "music.h"

#define SONG_PITCH_REST   0U
#define SONG_PITCH_TIE    31U
#define SONG_PITCH_MAX    30U

typedef struct
{
  const char    *title;
  const uint8_t *notes;
  uint16_t       count;          /* bytes in notes[] */
  uint16_t       sixteenth_ms;   /* tempo */
  uint8_t        base_midi;      /* sounding MIDI note of pitch code 1 */
  uint8_t        beat_16ths;     /* 4 for x/4 time, 6 for 6/8 */
} SongDef;

/* NULL for an id that has no data (dropped for flash). */
const SongDef *song_def(SongId id);

static inline uint8_t song_ev_pitch(uint8_t ev) { return (uint8_t)(ev >> 3); }
static inline uint8_t song_ev_dur16(uint8_t ev)
{
  static const uint8_t k[8] = { 1U, 2U, 3U, 4U, 6U, 8U, 12U, 16U };
  return k[ev & 7U];
}

/* Plays a song given by its data (mp_play looks the id up and calls this). */
void mp_play_def(MusicPlayer *p, const SongDef *def, uint32_t now_ms);

/* Equal-tempered frequency of a MIDI note, rounded, in Hz (A4 = 69 = 440 Hz). */
uint16_t song_midi_hz(uint8_t midi);

#endif /* APP_SONG_FORMAT_H */
