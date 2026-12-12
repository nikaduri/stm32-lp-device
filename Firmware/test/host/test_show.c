/**
 * @file    test_show.c
 * @brief   Shows: length, scenes and cues, skip, determinism, and PBM dumps
 *          of key frames (build/test/show_*.pbm).
 */
#include "test.h"
#include "show.h"
#include <stdlib.h>

static uint8_t s_fb[GFX_BUF_SIZE];
static void tone(void *ctx, uint16_t hz) { (void)ctx; (void)hz; }
static void quiet(void *ctx) { (void)ctx; }
static const TonePort k_tone = { NULL, tone, quiet, NULL };

typedef struct { Show show; Frog frog; MusicPlayer mp; } Rig;

static void rig_start(Rig *r, EventKind kind, uint16_t number, uint32_t seed, uint32_t now)
{
  frog_init(&r->frog, 99U);
  mp_init(&r->mp, &k_tone);
  show_start(&r->show, kind, number, 0U, &r->frog, &r->mp, seed, now);
}

static void step(Rig *r, uint32_t from, uint32_t to)
{
  for (uint32_t t = from; t <= to; t += CFG_FRAME_MS) { mp_update(&r->mp, t); show_update(&r->show, t); }
}

static uint32_t frame_hash(Rig *r, uint32_t now)
{
  Canvas c;
  uint32_t h = 2166136261UL;
  gfx_init(&c, s_fb); gfx_clear(&c);
  show_draw(&r->show, &c, now);
  for (int i = 0; i < GFX_BUF_SIZE; i++) { h = (h ^ s_fb[i]) * 16777619UL; }
  return h;
}

static int lit(void)
{
  int n = 0;
  for (int i = 0; i < GFX_BUF_SIZE; i++) { for (int b = 0; b < 8; b++) { n += (s_fb[i] >> b) & 1; } }
  return n;
}

TEST(show_birthday_is_about_45_seconds)
{
  Rig r;
  uint32_t len;
  rig_start(&r, EVENT_BIRTHDAY, 22U, 1U, 5000U);
  len = show_length_ms(&r.show);
  CHECK(len >= 40000U);
  CHECK(len <= 50000U);
  CHECK(show_running(&r.show));
  step(&r, 5000U, 5000U + len - 40U);
  CHECK(show_running(&r.show));
  step(&r, 5000U + len - 7U, 5000U + len + 100U);
  CHECK(!show_running(&r.show));
}

TEST(show_new_year_is_60_to_90_seconds)
{
  Rig r;
  uint32_t len;
  rig_start(&r, EVENT_NEW_YEAR, 2027U, 1U, 0U);
  len = show_length_ms(&r.show);
  CHECK(len >= 60000U);
  CHECK(len <= 90000U);
  step(&r, 0U, len + 100U);
  CHECK(!show_running(&r.show));
}

TEST(show_birthday_plays_happy_birthday_with_the_frog_clapping)
{
  Rig r;
  rig_start(&r, EVENT_BIRTHDAY, 22U, 1U, 0U);
  step(&r, 0U, 12000U);
  CHECK_EQ_INT(SONG_HAPPY_BIRTHDAY, r.mp.song);
  CHECK_EQ_INT(FROG_ACT_CLAP, r.frog.action);
  CHECK(r.frog.outfit & FROG_HAT);
}

TEST(show_new_year_plays_the_picked_christmas_song)
{
  Rig r;
  frog_init(&r.frog, 1U);
  mp_init(&r.mp, &k_tone);
  show_start(&r.show, EVENT_NEW_YEAR, 2027U, 0U, &r.frog, &r.mp, 3U, 0U);
  step(&r, 0U, 25000U);
  CHECK_EQ_INT((song_xmas_count() > 0U) ? song_xmas_at(0U) : SONG_JINGLE_BELLS, r.mp.song);
  CHECK_EQ_INT(FROG_ACT_SPARKLER, r.frog.action);
}

TEST(show_skip_stops_everything)
{
  Rig r;
  rig_start(&r, EVENT_BIRTHDAY, 23U, 1U, 0U);
  step(&r, 0U, 15000U);
  show_skip(&r.show);
  CHECK(!show_running(&r.show));
  CHECK(!mp_is_playing(&r.mp));
  CHECK_EQ_INT(FROG_ACT_IDLE, r.frog.action);
  CHECK(r.frog.outfit & FROG_HAT);
  show_update(&r.show, 15100U);       /* stays stopped */
  CHECK(!show_running(&r.show));
}

TEST(show_frames_repeat_for_a_seed_and_differ_between_seeds)
{
  Rig a, b, d;
  int differ = 0;
  rig_start(&a, EVENT_NEW_YEAR, 2027U, 1234U, 0U);
  rig_start(&b, EVENT_NEW_YEAR, 2027U, 1234U, 0U);
  rig_start(&d, EVENT_NEW_YEAR, 2027U, 999U, 0U);
  for (uint32_t t = 0; t < 30000U; t += 1000U)
  {
    step(&a, (t == 0U) ? 0U : t - 1000U + CFG_FRAME_MS, t);
    step(&b, (t == 0U) ? 0U : t - 1000U + CFG_FRAME_MS, t);
    step(&d, (t == 0U) ? 0U : t - 1000U + CFG_FRAME_MS, t);
    CHECK_EQ_INT(frame_hash(&a, t), frame_hash(&b, t));
    if (frame_hash(&a, t) != frame_hash(&d, t)) { differ++; }
  }
  CHECK(differ > 5);
}

TEST(show_every_moment_draws_something)
{
  static const EventKind kinds[] = { EVENT_BIRTHDAY, EVENT_NEW_YEAR };
  for (int k = 0; k < 2; k++)
  {
    Rig r;
    uint32_t len;
    rig_start(&r, kinds[k], (kinds[k] == EVENT_BIRTHDAY) ? 22U : 2027U, 5U, 0U);
    len = show_length_ms(&r.show);
    for (uint32_t t = 1000U; t < len; t += 500U)
    {
      step(&r, t - 500U + CFG_FRAME_MS, t);
      frame_hash(&r, t);
      CHECK(lit() > 20);
    }
  }
}

static void dump(Rig *r, uint32_t t, const char *name)
{
  char path[96];
  frame_hash(r, t);
  snprintf(path, sizeof(path), "build/test/show_%s.pbm", name);
  test_dump_pbm(path, s_fb);
}

TEST(show_dump_key_frames)
{
  Rig r;
  rig_start(&r, EVENT_BIRTHDAY, 22U, 7U, 0U);
  step(&r, 0, 2000);   dump(&r, 2000, "b1_candle");
  step(&r, 2001, 6000); dump(&r, 6000, "b2_bring");
  step(&r, 6001, 8300); dump(&r, 8300, "b2_down");
  step(&r, 8301, 15000); dump(&r, 15000, "b3_song");
  {
    uint32_t c = 9500U + 13000U;
    step(&r, 15001, c + 1500); dump(&r, c + 1500, "b4_count");
    step(&r, c + 1501, c + 5000); dump(&r, c + 5000, "b4_confetti");
    step(&r, c + 5001, c + 9000); dump(&r, c + 9000, "b5_blow");
    step(&r, c + 9001, c + 11000); dump(&r, c + 11000, "b5_smoke");
    step(&r, c + 11001, c + 15500); dump(&r, c + 15500, "b6_hug");
  }
  rig_start(&r, EVENT_NEW_YEAR, 2027U, 7U, 0U);
  step(&r, 0, 700);      dump(&r, 700, "n1_three");
  step(&r, 701, 7000);   dump(&r, 7000, "n2_fireworks");
  step(&r, 7001, 9000);  dump(&r, 9000, "n2_fireworks_b");
  step(&r, 9001, 16200); dump(&r, 16200, "n3_year_burst");
  step(&r, 16201, 18000); dump(&r, 18000, "n3_year");
  step(&r, 18001, 30000); dump(&r, 30000, "n4_song");
  {
    uint32_t f = show_length_ms(&r.show) - 7000U;
    step(&r, 30001, f + 1900); dump(&r, f + 1900, "n5_finale");
  }
  CHECK(true);
}

/* SHOW_ANIM=1 make test FILTER=show_anim writes both shows as frame strips
 * (build/test/anim_show_*.pbms) for preview GIFs. Off by default. */
static void anim_show(EventKind kind, uint16_t number, const char *name)
{
  char path[96];
  Rig r;
  FILE *out;
  uint32_t len;
  snprintf(path, sizeof(path), "build/test/anim_show_%s.pbms", name);
  out = fopen(path, "wb");
  if (out == NULL) { return; }
  rig_start(&r, kind, number, 2024U, 0U);
  len = show_length_ms(&r.show);
  for (uint32_t t = 0; t < len; t += CFG_FRAME_MS)
  {
    mp_update(&r.mp, t);
    show_update(&r.show, t);
    if ((t / CFG_FRAME_MS) % 3U != 0U) { continue; }
    frame_hash(&r, t);
    fprintf(out, "P1\n128 64\n");
    for (int y = 0; y < 64; y++)
    {
      for (int x = 0; x < 128; x++) { fputc((s_fb[x + (y / 8) * 128] >> (y & 7)) & 1 ? '1' : '0', out); }
      fputc('\n', out);
    }
  }
  fclose(out);
}

TEST(show_anim_dump)
{
  if (getenv("SHOW_ANIM") == NULL) { return; }
  anim_show(EVENT_BIRTHDAY, 22U, "birthday");
  anim_show(EVENT_NEW_YEAR, 2027U, "newyear");
}
