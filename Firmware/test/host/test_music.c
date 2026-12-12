/**
 * @file    test_music.c
 * @brief   MusicPlayer sequencer and the song catalogue.
 *
 * Set MUSIC_WAV=1 when running `make test FILTER=music` to also write every
 * song as a square-wave WAV to build/test/songs/, to listen to on the PC.
 */
#include "test.h"
#include "music.h"
#include "song_format.h"
#include <stdlib.h>

/* ------------------------------------------------------------ fake TonePort */
#define MAX_EV 4096
typedef struct { uint32_t t; uint16_t hz; } ToneEv;   /* hz 0 = silence */

static struct
{
  uint32_t now;
  ToneEv   ev[MAX_EV];
  int      n;
  uint16_t sounding;
  int      clicks;
  uint16_t click_hz, click_ms;
} F;

static void fake_reset(void) { memset(&F, 0, sizeof(F)); }

static void fake_tone(void *ctx, uint16_t hz)
{
  (void)ctx;
  if (F.n < MAX_EV) { F.ev[F.n].t = F.now; F.ev[F.n].hz = hz; F.n++; }
  F.sounding = hz;
}
static void fake_silence(void *ctx) { fake_tone(ctx, 0U); }
static void fake_click(void *ctx, uint16_t hz, uint16_t ms) { (void)ctx; F.clicks++; F.click_hz = hz; F.click_ms = ms; }

static const TonePort k_port_click   = { 0, fake_tone, fake_silence, fake_click };
static const TonePort k_port_noclick = { 0, fake_tone, fake_silence, 0 };

/* Calls mp_update every ms over [from, to]. */
static void run(MusicPlayer *p, uint32_t from, uint32_t to)
{
  for (uint32_t t = from; t <= to; t++) { F.now = t; mp_update(p, t); }
}

/* ------------------------------------------------------------ a test song */
/* 100 ms per sixteenth, pitch code 1 = MIDI 84 (C6, 1047 Hz).
 *   C6 quarter (400), eighth rest (200), E6 eighth tied to an eighth (400),
 *   G6 sixteenth (100). Total 1100 ms. */
#define EV(pitch, dcode) (uint8_t)(((pitch) << 3) | (dcode))
static const uint8_t k_test_notes[] = { EV(1, 3), EV(0, 1), EV(5, 1), EV(31, 1), EV(8, 0) };
static const SongDef k_test_song = { "Test", k_test_notes, sizeof(k_test_notes), 100U, 84U, 6U };

TEST(music_midi_hz)
{
  CHECK_EQ_INT(440, song_midi_hz(69));
  CHECK_EQ_INT(880, song_midi_hz(81));
  CHECK_EQ_INT(1047, song_midi_hz(84));
  CHECK_EQ_INT(4186, song_midi_hz(108));
  CHECK_EQ_INT(3951, song_midi_hz(107));
  CHECK_EQ_INT(262, song_midi_hz(60));
}

TEST(music_sequencer_timing)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  F.now = 0U;
  mp_play_def(&p, &k_test_song, 0U);
  run(&p, 0U, 1300U);

  /* C6 from 0, gap of 400/8 = 30 ms (capped) before the rest at 400 */
  REQUIRE(F.n == 6);
  CHECK_EQ_INT(0, F.ev[0].t);    CHECK_EQ_INT(1047, F.ev[0].hz);
  CHECK_EQ_INT(370, F.ev[1].t);  CHECK_EQ_INT(0, F.ev[1].hz);
  /* E6 tied: one attack at 600, sounds until 1000 - 30 */
  CHECK_EQ_INT(600, F.ev[2].t);  CHECK_EQ_INT(1319, F.ev[2].hz);
  CHECK_EQ_INT(970, F.ev[3].t);  CHECK_EQ_INT(0, F.ev[3].hz);
  /* G6 sixteenth: 100 ms, gap 100/8 = 12 ms */
  CHECK_EQ_INT(1000, F.ev[4].t); CHECK_EQ_INT(1568, F.ev[4].hz);
  CHECK_EQ_INT(1088, F.ev[5].t); CHECK_EQ_INT(0, F.ev[5].hz);
  CHECK(!mp_is_playing(&p));
}

TEST(music_ends_at_song_length)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play_def(&p, &k_test_song, 5000U);
  run(&p, 5000U, 6099U);
  CHECK(mp_is_playing(&p));
  run(&p, 6100U, 6100U);
  CHECK(!mp_is_playing(&p));
  CHECK_EQ_INT(0, mp_beat_ms(&p));
  CHECK_EQ_INT(0, F.sounding);
}

TEST(music_note_started_flag)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play_def(&p, &k_test_song, 0U);
  F.now = 0U;   mp_update(&p, 0U);   CHECK(mp_note_started(&p));
  F.now = 1U;   mp_update(&p, 1U);   CHECK(!mp_note_started(&p));
  F.now = 400U; mp_update(&p, 400U); CHECK(!mp_note_started(&p));   /* a rest */
  F.now = 600U; mp_update(&p, 600U); CHECK(mp_note_started(&p));
  F.now = 800U; mp_update(&p, 800U); CHECK(!mp_note_started(&p));   /* the tie is no new note */
}

TEST(music_late_update_catches_up)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play_def(&p, &k_test_song, 0U);
  F.now = 0U;   mp_update(&p, 0U);
  F.now = 650U; mp_update(&p, 650U);   /* a 650 ms stall: skips the rest, lands in E6 */
  CHECK_EQ_INT(1319, F.sounding);
  CHECK(mp_note_started(&p));
  F.now = 2000U; mp_update(&p, 2000U);
  CHECK(!mp_is_playing(&p));
  CHECK_EQ_INT(0, F.sounding);
}

TEST(music_frame_rate_updates_stay_close)
{
  /* Only every 33 ms, as a plain frame loop would: changes land within a frame. */
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play_def(&p, &k_test_song, 0U);
  for (uint32_t t = 0U; t < 1300U; t += 33U) { F.now = t; mp_update(&p, t); }
  REQUIRE(F.n >= 5);
  CHECK(F.ev[2].hz == 1319 && F.ev[2].t >= 600U && F.ev[2].t < 633U);
}

TEST(music_next_event)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  CHECK_EQ_INT(5000, mp_next_event_ms(&p, 5000U));   /* idle: nothing pending */
  mp_play_def(&p, &k_test_song, 0U);
  F.now = 0U; mp_update(&p, 0U);
  CHECK_EQ_INT(370, mp_next_event_ms(&p, 1000U));
  CHECK_EQ_INT(33, mp_next_event_ms(&p, 33U));
  F.now = 370U; mp_update(&p, 370U);
  CHECK_EQ_INT(600, mp_next_event_ms(&p, 1000U));   /* the rest needs no update at 400 */
}

TEST(music_stop_and_restart)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play_def(&p, &k_test_song, 0U);
  run(&p, 0U, 650U);
  CHECK(mp_is_playing(&p));
  CHECK_EQ_INT(650, mp_elapsed_ms(&p, 650U));
  mp_stop(&p);
  CHECK(!mp_is_playing(&p));
  CHECK_EQ_INT(0, F.sounding);
  CHECK_EQ_INT(0, mp_elapsed_ms(&p, 700U));
  CHECK_EQ_INT(0, mp_beat_ms(&p));
  int n = F.n;
  run(&p, 651U, 1500U);
  CHECK_EQ_INT(n, F.n);   /* silent after stop */

  /* restart from the top */
  mp_play_def(&p, &k_test_song, 2000U);
  run(&p, 2000U, 2000U);
  CHECK_EQ_INT(1047, F.sounding);
  CHECK_EQ_INT(600, mp_beat_ms(&p));   /* 6 sixteenths of 100 ms */

  /* play while playing restarts too */
  run(&p, 2001U, 2650U);
  CHECK_EQ_INT(1319, F.sounding);
  mp_play_def(&p, &k_test_song, 2700U);
  run(&p, 2700U, 2700U);
  CHECK_EQ_INT(1047, F.sounding);
  CHECK_EQ_INT(0, mp_elapsed_ms(&p, 2700U));
}

TEST(music_play_by_id)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play(&p, SONG_LONELY_DAY, 100U);
  run(&p, 100U, 100U);
  CHECK(mp_is_playing(&p));
  CHECK(F.sounding != 0U);
  CHECK(mp_beat_ms(&p) > 0U);
  mp_play(&p, SONG_COUNT, 200U);   /* unknown: stops */
  CHECK(!mp_is_playing(&p));
  CHECK_EQ_INT(0, F.sounding);
}

TEST(music_click)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_click(&p, 10U);
  CHECK_EQ_INT(1, F.clicks);
  CHECK(F.click_ms >= 1U && F.click_ms <= 3U);
  CHECK(F.click_hz >= 3000U && F.click_hz <= 5000U);

  /* no click during a song */
  mp_play_def(&p, &k_test_song, 20U);
  run(&p, 20U, 30U);
  mp_click(&p, 30U);
  CHECK_EQ_INT(1, F.clicks);

  /* without hardware click: tone now, silence on the first update after 2 ms */
  fake_reset();
  mp_init(&p, &k_port_noclick);
  F.now = 100U; mp_click(&p, 100U);
  CHECK(F.sounding != 0U);
  CHECK_EQ_INT(102, mp_next_event_ms(&p, 133U));
  F.now = 101U; mp_update(&p, 101U); CHECK(F.sounding != 0U);
  F.now = 102U; mp_update(&p, 102U); CHECK_EQ_INT(0, F.sounding);
  CHECK(!mp_is_playing(&p));

  /* a song started during a fallback click takes over cleanly */
  F.now = 200U; mp_click(&p, 200U);
  mp_play_def(&p, &k_test_song, 200U);
  run(&p, 200U, 300U);
  CHECK_EQ_INT(1047, F.sounding);
}

/* ------------------------------------------------------------ catalogue */
TEST(music_catalogue_menu)
{
  CHECK_EQ_INT(2, song_menu_count());
  CHECK_EQ_INT(SONG_LONELY_DAY, song_menu_at(0));
  CHECK_EQ_INT(SONG_BEST_OF_BOTH, song_menu_at(1));
  CHECK_EQ_STR("Best of Both Worlds", song_title(SONG_BEST_OF_BOTH));
  CHECK_EQ_STR("Lonely Day", song_title(SONG_LONELY_DAY));
  CHECK_EQ_STR("Happy Birthday", song_title(SONG_HAPPY_BIRTHDAY));
  CHECK(song_length_ms(SONG_HAPPY_BIRTHDAY) > 0U);
}

TEST(music_catalogue_songs_are_sane)
{
  uint32_t total = 0U;
  for (int i = 0; i < (int)SONG_COUNT; i++)
  {
    const SongDef *d = song_def((SongId)i);
    REQUIRE(song_title((SongId)i) != NULL);
    if (d == NULL) { CHECK_EQ_INT(0, song_length_ms((SongId)i)); continue; }
    total += d->count + sizeof(SongDef);
    CHECK(d->count > 10U);
    CHECK(d->sixteenth_ms >= 50U && d->sixteenth_ms <= 300U);
    CHECK(d->beat_16ths == 4U || d->beat_16ths == 6U);
    CHECK(song_ev_pitch(d->notes[0]) != SONG_PITCH_TIE);

    uint32_t len16 = 0U;
    uint16_t lo = 0xFFFFU, hi = 0U;
    for (uint16_t k = 0U; k < d->count; k++)
    {
      uint8_t pc = song_ev_pitch(d->notes[k]);
      len16 += song_ev_dur16(d->notes[k]);
      if ((pc == SONG_PITCH_REST) || (pc == SONG_PITCH_TIE)) { continue; }
      uint16_t hz = song_midi_hz((uint8_t)(d->base_midi + pc - 1U));
      if (hz < lo) { lo = hz; }
      if (hz > hi) { hi = hz; }
    }
    uint32_t ms = len16 * d->sixteenth_ms;
    CHECK_EQ_INT(ms, song_length_ms((SongId)i));
    /* every song between 15 s and 3 minutes */
    if ((ms < 15000U) || (ms > 180000U)) { printf("  %s: %u ms\n", d->title, (unsigned)ms); }
    CHECK(ms >= 15000U && ms <= 180000U);
    /* the buzzer is resonant at 4 kHz: stay in 1..4.5 kHz */
    if ((lo < 1000U) || (hi > 4500U)) { printf("  %s: %u..%u Hz\n", d->title, lo, hi); }
    CHECK(lo >= 1000U);
    CHECK(hi <= 4500U);
  }
  printf("  songs: %u bytes of flash\n", (unsigned)total);
  CHECK(total <= 6144U);
}

TEST(music_catalogue_xmas)
{
  REQUIRE(song_xmas_count() >= 2U);
  for (uint8_t i = 0U; i < song_xmas_count(); i++)
  {
    SongId id = song_xmas_at(i);
    CHECK(id != SONG_LONELY_DAY && id != SONG_HAPPY_BIRTHDAY && id < SONG_COUNT);
    CHECK(song_def(id) != NULL);
    for (uint8_t j = 0U; j < i; j++) { CHECK(song_xmas_at(j) != id); }
  }
  CHECK_EQ_INT(SONG_JINGLE_BELLS, song_xmas_at(0));
}

TEST(music_xmas_pick_never_repeats)
{
  uint8_t n = song_xmas_count();
  uint32_t seen = 0U;
  uint32_t r = 12345U;
  for (uint8_t last = 0U; last < n; last++)
  {
    for (int k = 0; k < 2000; k++)
    {
      r = r * 1664525U + 1013904223U;
      uint8_t pick = song_xmas_pick(last, r);
      CHECK(pick < n);
      CHECK(pick != last);
      seen |= 1UL << pick;
    }
  }
  CHECK_EQ_INT((1UL << n) - 1UL, seen);   /* every song comes up */
  /* special values of random */
  for (uint8_t last = 0U; last < n; last++)
  {
    CHECK(song_xmas_pick(last, 0U) != last);
    CHECK(song_xmas_pick(last, 0xFFFFFFFFU) != last);
  }
  /* no previous song (out of range): anything goes, still in range */
  CHECK(song_xmas_pick(0xFFU, 7U) < n);
}

/* ------------------------------------------------------------ WAV export */
static void wav_u32(FILE *f, uint32_t v) { for (int i = 0; i < 4; i++) { fputc((int)((v >> (8 * i)) & 0xFFU), f); } }
static void wav_u16(FILE *f, uint16_t v) { fputc(v & 0xFF, f); fputc(v >> 8, f); }

static void export_wav(SongId id, const char *path)
{
  enum { RATE = 22050 };
  MusicPlayer p;
  uint32_t len = song_length_ms(id) + 300U;
  uint32_t samples = len * (RATE / 1000U) + len * (RATE % 1000U) / 1000U;
  FILE *f = fopen(path, "wb");
  if (f == NULL) { return; }
  fputs("RIFF", f); wav_u32(f, 36U + samples); fputs("WAVEfmt ", f);
  wav_u32(f, 16U); wav_u16(f, 1U); wav_u16(f, 1U); wav_u32(f, RATE); wav_u32(f, RATE);
  wav_u16(f, 1U); wav_u16(f, 8U); fputs("data", f); wav_u32(f, samples);

  fake_reset();
  mp_init(&p, &k_port_noclick);
  mp_play(&p, id, 0U);
  double phase = 0.0;
  for (uint32_t s = 0U; s < samples; s++)
  {
    uint32_t ms = (uint32_t)((uint64_t)s * 1000U / RATE);
    if (ms != F.now || s == 0U) { F.now = ms; mp_update(&p, ms); }
    int v = 128;
    if (F.sounding != 0U)
    {
      phase += (double)F.sounding / RATE;
      phase -= (double)(int)phase;
      v = (phase < 0.5) ? 128 + 60 : 128 - 60;
    }
    fputc(v, f);
  }
  fclose(f);
}

TEST(music_export_wav)
{
  const char *want = getenv("MUSIC_WAV");
  if ((want == NULL) || (want[0] != '1')) { return; }
  for (int i = 0; i < (int)SONG_COUNT; i++)
  {
    char path[96];
    if (song_def((SongId)i) == NULL) { continue; }
    snprintf(path, sizeof(path), "build/test/song_%02d.wav", i + 1);
    export_wav((SongId)i, path);
    printf("  wrote %s (%s)\n", path, song_title((SongId)i));
  }
}

/* ------------------------------------------------------------ the frog's giggle */
TEST(music_giggle_is_a_short_high_chirp)
{
  MusicPlayer p;
  int notes = 0;
  uint32_t last_on = 0U;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_giggle(&p, 0U);
  CHECK(mp_is_playing(&p));
  run(&p, 0U, 1000U);
  CHECK(!mp_is_playing(&p));
  CHECK_EQ_INT(0, F.sounding);
  for (int i = 0; i < F.n; i++)
  {
    if (F.ev[i].hz != 0U)
    {
      notes++;
      last_on = F.ev[i].t;
      CHECK(F.ev[i].hz >= 1000U && F.ev[i].hz <= 4500U);  /* where the buzzer is loud */
    }
  }
  CHECK(notes >= 3);
  CHECK(last_on < 600U);                                /* short: under 0.6 s */
}

TEST(music_giggle_never_interrupts_a_song)
{
  MusicPlayer p;
  fake_reset();
  mp_init(&p, &k_port_click);
  mp_play(&p, SONG_LONELY_DAY, 0U);
  run(&p, 0U, 50U);
  mp_giggle(&p, 50U);
  CHECK_EQ_INT(SONG_LONELY_DAY, p.song);
  CHECK(mp_is_playing(&p));
  CHECK(mp_elapsed_ms(&p, 60U) == 60U);                  /* still the song, from its start */
}
