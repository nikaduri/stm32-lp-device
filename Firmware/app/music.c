/**
 * @file    music.c
 * @brief   See music.h (player) and song_format.h (data).
 *
 * The sequencer keeps every time relative to start_ms, so late updates never
 * make the song drift: an update simply lands in whatever note is due now.
 */
#include "music.h"
#include "song_format.h"
#include <string.h>

#define CLICK_HZ        4000U
#define CLICK_MS        2U
#define GAP_MIN_MS      8U
#define GAP_MAX_MS      30U

/* priv[] layout */
#define P_POS           0   /* index of the next event to start */
#define P_NEXT          1   /* ms after start when that event starts */
#define P_OFF           2   /* ms after start when the current note goes quiet */
#define P_HZ            3   /* current note's pitch, 0 during a rest */
#define P_STATE         4   /* bit 0..15 sounding Hz, bit 16 note started, bit 17 click pending */
#define P_CLICK         5   /* absolute ms when a fallback click ends */

#define ST_HZ_MASK      0xFFFFUL
#define ST_STARTED      (1UL << 16)
#define ST_CLICK        (1UL << 17)

static const SongDef *def_of(const MusicPlayer *p) { return (const SongDef *)p->priv_song; }

static uint16_t sounding(const MusicPlayer *p) { return (uint16_t)(p->priv[P_STATE] & ST_HZ_MASK); }

static void set_sounding(MusicPlayer *p, uint16_t hz)
{
  p->priv[P_STATE] = (p->priv[P_STATE] & ~ST_HZ_MASK) | hz;
}

static void out_tone(MusicPlayer *p, uint16_t hz)
{
  if ((p->out != NULL) && (p->out->tone != NULL)) { p->out->tone(p->out->ctx, hz); }
  set_sounding(p, hz);
}

static void out_silence(MusicPlayer *p)
{
  if ((p->out != NULL) && (p->out->silence != NULL)) { p->out->silence(p->out->ctx); }
  set_sounding(p, 0U);
}

static uint32_t gap_ms(uint32_t note_ms)
{
  uint32_t g = note_ms / 8U;
  if (g < GAP_MIN_MS) { g = GAP_MIN_MS; }
  if (g > GAP_MAX_MS) { g = GAP_MAX_MS; }
  return (g < note_ms) ? g : 0U;
}

uint16_t song_midi_hz(uint8_t midi)
{
  /* C8..B8 (MIDI 108..119) in Hz x 16, shifted down per octave with rounding. */
  static const uint32_t k_oct8_x16[12] =
  {
    66976U, 70959U, 75178U, 79649U, 84385U, 89403U,
    94719U, 100351U, 106318U, 112640U, 119338U, 126434U,
  };
  if (midi > 119U) { midi = 119U; }
  uint32_t shift = 4U + (uint32_t)(9U - (midi / 12U));   /* MIDI 108 is octave 9 */
  uint32_t v = k_oct8_x16[midi % 12U];
  return (uint16_t)((v + (1UL << (shift - 1U))) >> shift);
}

void mp_init(MusicPlayer *p, const TonePort *out)
{
  memset(p, 0, sizeof(*p));
  p->out = out;
}

void mp_play_def(MusicPlayer *p, const SongDef *def, uint32_t now_ms)
{
  if ((sounding(p) != 0U) || ((p->priv[P_STATE] & ST_CLICK) != 0U)) { out_silence(p); }
  memset(p->priv, 0, sizeof(p->priv));
  p->priv_song = def;
  p->start_ms  = now_ms;
  p->playing   = (def != NULL) && (def->count > 0U);
}

void mp_play(MusicPlayer *p, SongId id, uint32_t now_ms)
{
  const SongDef *def = song_def(id);
  p->song = id;
  if (def == NULL) { mp_stop(p); return; }
  mp_play_def(p, def, now_ms);
}

void mp_stop(MusicPlayer *p)
{
  out_silence(p);
  memset(p->priv, 0, sizeof(p->priv));
  p->priv_song = NULL;
  p->playing = false;
}

void mp_update(MusicPlayer *p, uint32_t now_ms)
{
  const SongDef *d = def_of(p);
  bool started = false;

  if (((p->priv[P_STATE] & ST_CLICK) != 0U) && ((int32_t)(now_ms - p->priv[P_CLICK]) >= 0))
  {
    p->priv[P_STATE] &= ~ST_CLICK;
    if (!p->playing) { out_silence(p); }
  }
  p->priv[P_STATE] &= ~ST_STARTED;
  if (!p->playing || (d == NULL)) { return; }

  uint32_t t = now_ms - p->start_ms;
  if ((int32_t)t < 0) { return; }

  while ((p->priv[P_POS] < d->count) && (p->priv[P_NEXT] <= t))
  {
    uint32_t pos   = p->priv[P_POS];
    uint8_t  ev    = d->notes[pos++];
    uint8_t  pitch = song_ev_pitch(ev);
    uint32_t dur   = (uint32_t)song_ev_dur16(ev) * d->sixteenth_ms;
    while ((pos < d->count) && (song_ev_pitch(d->notes[pos]) == SONG_PITCH_TIE))
    {
      dur += (uint32_t)song_ev_dur16(d->notes[pos]) * d->sixteenth_ms;
      pos++;
    }
    uint32_t start = p->priv[P_NEXT];
    p->priv[P_POS]  = pos;
    p->priv[P_NEXT] = start + dur;
    if ((pitch == SONG_PITCH_REST) || (pitch == SONG_PITCH_TIE))
    {
      p->priv[P_HZ]  = 0U;
      p->priv[P_OFF] = start;
    }
    else
    {
      p->priv[P_HZ]  = song_midi_hz((uint8_t)(d->base_midi + pitch - 1U));
      p->priv[P_OFF] = start + dur - gap_ms(dur);
      started = true;
    }
  }

  uint16_t want = ((p->priv[P_HZ] != 0U) && (t < p->priv[P_OFF])) ? (uint16_t)p->priv[P_HZ] : 0U;
  if (started && (want != 0U))          { out_tone(p, want); }
  else if ((want == 0U) && (sounding(p) != 0U)) { out_silence(p); }
  if (started) { p->priv[P_STATE] |= ST_STARTED; }

  if ((p->priv[P_POS] >= d->count) && (t >= p->priv[P_NEXT]))
  {
    if (sounding(p) != 0U) { out_silence(p); }
    p->playing = false;
  }
}

bool mp_is_playing(const MusicPlayer *p) { return p->playing; }

uint32_t mp_elapsed_ms(const MusicPlayer *p, uint32_t now_ms)
{
  return p->playing ? (now_ms - p->start_ms) : 0U;
}

uint16_t mp_beat_ms(const MusicPlayer *p)
{
  const SongDef *d = def_of(p);
  if (!p->playing || (d == NULL)) { return 0U; }
  return (uint16_t)(d->beat_16ths * d->sixteenth_ms);
}

bool mp_note_started(const MusicPlayer *p) { return (p->priv[P_STATE] & ST_STARTED) != 0U; }

void mp_click(MusicPlayer *p, uint32_t now_ms)
{
  if (p->playing || (p->out == NULL)) { return; }
  if (p->out->click != NULL) { p->out->click(p->out->ctx, CLICK_HZ, CLICK_MS); return; }
  out_tone(p, CLICK_HZ);
  p->priv[P_STATE] |= ST_CLICK;
  p->priv[P_CLICK]  = now_ms + CLICK_MS;
}

/* G7 . E7 . A7 . G7-: "hee hee hee", 40 ms steps, around 2.6..3.5 kHz. */
#define GIG(pitch, dcode) (uint8_t)(((pitch) << 3) | (dcode))
static const uint8_t k_giggle_notes[] =
{
  GIG(8, 0), GIG(0, 0), GIG(5, 0), GIG(0, 0), GIG(10, 0), GIG(0, 0), GIG(8, 1),
};
static const SongDef k_giggle = { "giggle", k_giggle_notes, sizeof(k_giggle_notes), 40U, 96U, 4U };

void mp_giggle(MusicPlayer *p, uint32_t now_ms)
{
  if (p->playing && (p->priv_song != (const void *)&k_giggle)) { return; }
  mp_play_def(p, &k_giggle, now_ms);
}

static uint32_t earlier(uint32_t a, uint32_t b) { return ((int32_t)(a - b) < 0) ? a : b; }

uint32_t mp_next_event_ms(const MusicPlayer *p, uint32_t limit_ms)
{
  const SongDef *d = def_of(p);
  uint32_t next = limit_ms;

  if ((p->priv[P_STATE] & ST_CLICK) != 0U) { next = earlier(p->priv[P_CLICK], next); }
  if (!p->playing || (d == NULL)) { return next; }

  if (sounding(p) != 0U)
  {
    return earlier(p->start_ms + p->priv[P_OFF], next);
  }
  /* quiet: the next note's attack (rests need no update) or the song's end */
  uint32_t pos = p->priv[P_POS];
  uint32_t at  = p->priv[P_NEXT];
  while ((pos < d->count) && (song_ev_pitch(d->notes[pos]) == SONG_PITCH_REST))
  {
    at += (uint32_t)song_ev_dur16(d->notes[pos]) * d->sixteenth_ms;
    pos++;
  }
  return earlier(p->start_ms + at, next);
}
