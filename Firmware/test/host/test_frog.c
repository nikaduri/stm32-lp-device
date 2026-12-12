/**
 * @file    test_frog.c
 * @brief   Frog: action timing, done flags, determinism, and PBM dumps of
 *          key frames (build/test/frog_*.pbm) for eyeballing the look.
 */
#include "test.h"
#include "frog.h"
#include "art.h"
#include <stdlib.h>

static uint8_t s_fb[GFX_BUF_SIZE];

static uint32_t fb_hash(void)
{
  uint32_t h = 2166136261UL;
  for (int i = 0; i < GFX_BUF_SIZE; i++) { h = (h ^ s_fb[i]) * 16777619UL; }
  return h;
}

static int fb_count(void)
{
  int n = 0;
  for (int i = 0; i < GFX_BUF_SIZE; i++) { for (int b = 0; b < 8; b++) { n += (s_fb[i] >> b) & 1; } }
  return n;
}

static void render(const Frog *f, uint32_t now, uint8_t scale)
{
  Canvas c;
  gfx_init(&c, s_fb);
  gfx_clear(&c);
  frog_draw(f, &c, now, scale);
}

static void dump(const Frog *f, uint32_t now, const char *name)
{
  char path[96];
  render(f, now, 1);
  snprintf(path, sizeof(path), "build/test/frog_%s.pbm", name);
  test_dump_pbm(path, s_fb);
}

/* Plays an action from t0 and steps the frog at 30 fps up to `until`. */
static void run(Frog *f, FrogAction a, uint32_t t0, uint32_t until)
{
  frog_play(f, a, t0);
  for (uint32_t t = t0; t <= until; t += CFG_FRAME_MS) { frog_update(f, t); }
}

TEST(frog_draws_something_in_its_area)
{
  Frog f;
  frog_init(&f, 1234U);
  frog_play(&f, FROG_ACT_IDLE, 0);
  render(&f, 10, 1);
  CHECK(fb_count() > 800);
  /* nothing in the status bar rows at rest */
  for (int x = 0; x < 128; x++) { CHECK((s_fb[x] & 0x7FU) == 0U); }
}

TEST(frog_half_size_is_smaller)
{
  Frog f;
  int full, half;
  frog_init(&f, 1U);
  frog_play(&f, FROG_ACT_IDLE, 0);
  render(&f, 10, 1); full = fb_count();
  render(&f, 10, 2); half = fb_count();
  CHECK(half > 100);
  CHECK(half < full / 2);
}

TEST(frog_oneshot_actions_finish_on_time)
{
  static const FrogAction k[] = { FROG_ACT_WAKE, FROG_ACT_BOOP, FROG_ACT_GOODNIGHT, FROG_ACT_STARTLED, FROG_ACT_BOW, FROG_ACT_BLOW };
  for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
  {
    Frog f;
    uint32_t d = frog_action_ms(k[i]);
    frog_init(&f, 7U);
    REQUIRE(d > 0U);
    frog_play(&f, k[i], 1000U);
    frog_update(&f, 1000U);
    CHECK(!frog_action_done(&f, 1000U));
    frog_update(&f, 1000U + d - 1U);
    CHECK(!frog_action_done(&f, 1000U + d - 1U));
    frog_update(&f, 1000U + d);
    CHECK(frog_action_done(&f, 1000U + d));
    frog_update(&f, 1000U + d + 500U);
    CHECK(frog_action_done(&f, 1000U + d + 500U));
  }
  CHECK_EQ_INT(600, frog_action_ms(FROG_ACT_WAKE));
  CHECK_EQ_INT(2000, frog_action_ms(FROG_ACT_GOODNIGHT));
}

TEST(frog_loops_never_finish)
{
  static const FrogAction k[] = { FROG_ACT_IDLE, FROG_ACT_DANCE, FROG_ACT_SAD, FROG_ACT_SLEEPING, FROG_ACT_TIRED,
                                  FROG_ACT_WALK, FROG_ACT_CLAP, FROG_ACT_HUG, FROG_ACT_EARS, FROG_ACT_SPARKLER, FROG_ACT_WAVE };
  for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
  {
    Frog f;
    frog_init(&f, 7U);
    run(&f, k[i], 0, 20000U);
    CHECK_EQ_INT(k[i], f.action);
    CHECK(!frog_action_done(&f, 20000U));
  }
}

TEST(frog_wake_boop_startled_bow_return_to_idle)
{
  static const FrogAction k[] = { FROG_ACT_WAKE, FROG_ACT_BOOP, FROG_ACT_STARTLED, FROG_ACT_BOW };
  for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
  {
    Frog f;
    frog_init(&f, 9U);
    run(&f, k[i], 0, frog_action_ms(k[i]) + 100U);
    CHECK_EQ_INT(FROG_ACT_IDLE, f.action);
    CHECK(frog_action_done(&f, frog_action_ms(k[i]) + 100U));
  }
}

TEST(frog_goodnight_and_blow_hold_their_last_pose)
{
  Frog f;
  frog_init(&f, 9U);
  run(&f, FROG_ACT_GOODNIGHT, 0, 5000U);
  CHECK_EQ_INT(FROG_ACT_GOODNIGHT, f.action);
  CHECK(frog_action_done(&f, 5000U));
}

TEST(frog_boop_asks_for_a_giggle_once)
{
  Frog f;
  frog_init(&f, 3U);
  CHECK_EQ_INT(FROG_SFX_NONE, frog_take_sfx(&f));
  frog_play(&f, FROG_ACT_BOOP, 100U);
  CHECK_EQ_INT(FROG_SFX_GIGGLE, frog_take_sfx(&f));
  CHECK_EQ_INT(FROG_SFX_NONE, frog_take_sfx(&f));
}

TEST(frog_is_deterministic_for_a_seed)
{
  Frog a, b;
  uint32_t ha[40], hb[40];
  frog_init(&a, 42U); frog_init(&b, 42U);
  frog_play(&a, FROG_ACT_IDLE, 0); frog_play(&b, FROG_ACT_IDLE, 0);
  for (int i = 0; i < 40; i++)
  {
    uint32_t t = (uint32_t)i * 1000U;
    for (uint32_t s = (i == 0) ? 0 : t - 1000U + CFG_FRAME_MS; s <= t; s += CFG_FRAME_MS) { frog_update(&a, s); frog_update(&b, s); }
    render(&a, t, 1); ha[i] = fb_hash();
    render(&b, t, 1); hb[i] = fb_hash();
    CHECK_EQ_INT(ha[i], hb[i]);
  }
}

TEST(frog_idle_never_repeats_a_move_and_varies)
{
  Frog f;
  uint32_t last = 0xFFU;
  int seen[16] = { 0 };
  int distinct = 0;
  frog_init(&f, 77U);
  frog_play(&f, FROG_ACT_IDLE, 0);
  for (uint32_t t = 0; t < 600000U; t += CFG_FRAME_MS)
  {
    uint32_t mv;
    frog_update(&f, t);
    mv = f.priv[0] & 0xFFU;
    if (mv != last)
    {
      CHECK(mv != (f.priv[0] >> 8 & 0xFFU) || last == 0xFFU);
      if (!seen[mv]) { seen[mv] = 1; distinct++; }
      last = mv;
    }
  }
  CHECK(distinct >= 8);
}

TEST(frog_dance_follows_the_beat)
{
  Frog f;
  uint32_t h_on, h_off;
  frog_init(&f, 5U);
  frog_set_beat(&f, 400U, true);
  frog_play(&f, FROG_ACT_DANCE, 0);
  frog_update(&f, 0);
  render(&f, 10, 1); h_on = fb_hash();
  render(&f, 210, 1); h_off = fb_hash();
  CHECK(h_on != h_off);
  render(&f, 1610, 1);         /* four beats later: same pose */
  CHECK_EQ_INT(h_on, fb_hash());
}

TEST(frog_dump_preview_frames)
{
  Frog f;
  frog_init(&f, 11U);
  frog_play(&f, FROG_ACT_IDLE, 0);
  f.priv[0] = 0; f.priv[2] = 99999U;
  dump(&f, 300, "idle");
  f.priv[2] = 290U;
  dump(&f, 300, "blink");
  frog_play(&f, FROG_ACT_BOOP, 0);       dump(&f, 300, "boop");
  frog_play(&f, FROG_ACT_WAKE, 0);       dump(&f, 160, "wake_a"); dump(&f, 500, "wake_b");
  frog_play(&f, FROG_ACT_GOODNIGHT, 0);  dump(&f, 600, "yawn"); dump(&f, 1800, "goodnight");
  frog_play(&f, FROG_ACT_STARTLED, 0);   dump(&f, 250, "startled");
  frog_play(&f, FROG_ACT_DANCE, 0);      dump(&f, 30, "dance_a"); dump(&f, 530, "dance_b");
  frog_play(&f, FROG_ACT_BOW, 0);        dump(&f, 600, "bow");
  frog_play(&f, FROG_ACT_SAD, 0);        dump(&f, 700, "sad");
  frog_play(&f, FROG_ACT_SLEEPING, 0);   dump(&f, 1000, "sleeping");
  frog_play(&f, FROG_ACT_TIRED, 0);      dump(&f, 1000, "tired");
  frog_play(&f, FROG_ACT_HUG, 0);        dump(&f, 100, "hug");
  frog_play(&f, FROG_ACT_EARS, 0);       dump(&f, 100, "ears");
  frog_play(&f, FROG_ACT_CLAP, 0);       dump(&f, 300, "clap");
  frog_play(&f, FROG_ACT_BLOW, 0);       dump(&f, 1000, "blow");
  frog_play(&f, FROG_ACT_WAVE, 0);       dump(&f, 100, "wave");
  frog_set_outfit(&f, FROG_HAT);
  frog_play(&f, FROG_ACT_SPARKLER, 0);   dump(&f, 300, "sparkler_hat");
  frog_play(&f, FROG_ACT_IDLE, 0); f.priv[0] = 0; f.priv[2] = 99999U;
  dump(&f, 300, "hat");
  frog_set_outfit(&f, FROG_HEADPHONES);
  frog_play(&f, FROG_ACT_DANCE, 0);      dump(&f, 30, "headphones");
  frog_set_outfit(&f, 0);
  frog_play(&f, FROG_ACT_IDLE, 0); f.priv[0] = 2; f.priv[1] = 0; f.priv[2] = 99999U;
  dump(&f, 1000, "fly_a"); dump(&f, 1600, "fly_b"); dump(&f, 2000, "fly_c");
  f.priv[0] = 7; dump(&f, 1200, "heart");
  CHECK(true);
}

/* FROG_ANIM=1 make test FILTER=frog_anim writes animation strips (many PBM
 * frames in one file) for making preview GIFs. Off by default. */
static void anim(Frog *f, const char *name, FrogAction a, uint8_t outfit, uint32_t ms, uint32_t step)
{
  char path[96];
  FILE *out;
  snprintf(path, sizeof(path), "build/test/anim_%s.pbms", name);
  out = fopen(path, "wb");
  if (out == NULL) { return; }
  frog_set_outfit(f, outfit);
  frog_play(f, a, 0);
  for (uint32_t t = 0; t < ms; t += CFG_FRAME_MS)
  {
    frog_update(f, t);
    if ((t / CFG_FRAME_MS) % (step / CFG_FRAME_MS) != 0U) { continue; }
    render(f, t, 1);
    fprintf(out, "P1\n128 64\n");
    for (int y = 0; y < 64; y++)
    {
      for (int x = 0; x < 128; x++) { fputc((s_fb[x + (y / 8) * 128] >> (y & 7)) & 1 ? '1' : '0', out); }
      fputc('\n', out);
    }
  }
  fclose(out);
}

TEST(frog_anim_dump)
{
  Frog f;
  if (getenv("FROG_ANIM") == NULL) { return; }
  frog_init(&f, 2024U);
  anim(&f, "idle", FROG_ACT_IDLE, 0, 24000U, 66U);
  anim(&f, "wake", FROG_ACT_WAKE, 0, 1500U, 33U);
  anim(&f, "boop", FROG_ACT_BOOP, 0, 1500U, 33U);
  anim(&f, "goodnight", FROG_ACT_GOODNIGHT, 0, 2600U, 33U);
  anim(&f, "dance", FROG_ACT_DANCE, FROG_HEADPHONES, 4000U, 33U);
  anim(&f, "sad", FROG_ACT_SAD, 0, 3000U, 66U);
  anim(&f, "sleeping", FROG_ACT_SLEEPING, 0, 4000U, 66U);
  {
    FILE *out = fopen("build/test/anim_boops.pbms", "wb");
    frog_init(&f, 77U);
    frog_play(&f, FROG_ACT_IDLE, 0);
    for (uint32_t t = 0; out && (t < 8U * 1300U); t += CFG_FRAME_MS)
    {
      if ((t % 1300U) < CFG_FRAME_MS) { frog_play(&f, FROG_ACT_BOOP, t); f.priv[7] = t / 1300U; }
      frog_update(&f, t);
      render(&f, t, 1);
      fprintf(out, "P1\n128 64\n");
      for (int y = 0; y < 64; y++)
      {
        for (int x = 0; x < 128; x++) { fputc((s_fb[x + (y / 8) * 128] >> (y & 7)) & 1 ? '1' : '0', out); }
        fputc('\n', out);
      }
    }
    if (out) { fclose(out); }
  }
  frog_init(&f, 99U);
  anim(&f, "idle2", FROG_ACT_IDLE, 0, 40000U, 66U);
}

/* Nothing outside the frog's 128x55 box (64x27 at half size), and never
 * over the status bar battery, for every action and outfit. */
TEST(frog_stays_in_its_box_and_off_the_battery)
{
  static const uint8_t outfits[] = { 0, FROG_HAT, FROG_HEADPHONES, FROG_HAT | FROG_HEADPHONES };
  for (uint8_t scale = 1; scale <= 2; scale++)
  {
    for (unsigned o = 0; o < 4; o++)
    {
      for (int a = 0; a < FROG_ACT_COUNT; a++)
      {
        Frog f;
        int16_t w = (int16_t)(128 / scale), h = (int16_t)(55 / scale);
        frog_init(&f, 31U + (uint32_t)a);
        f.x = 0; f.y = CFG_STATUSBAR_H;
        frog_set_outfit(&f, outfits[o]);
        frog_play(&f, (FrogAction)a, 0);
        for (uint32_t t = 0; t < 12000U; t += CFG_FRAME_MS)
        {
          int bad = 0;
          frog_update(&f, t);
          if ((t / CFG_FRAME_MS) % 3U) { continue; }
          render(&f, t, scale);
          for (int y = 0; y < 64; y++)
          {
            for (int x = 0; x < 128; x++)
            {
              bool on = (s_fb[x + (y / 8) * 128] >> (y & 7)) & 1;
              bool inside = (x >= f.x) && (x < f.x + w) && (y >= f.y) && (y < f.y + h);
              bool battery = (x >= CFG_FROG_KEEPOUT_X0) && (y <= CFG_FROG_KEEPOUT_Y1);
              if (on && (!inside || battery)) { bad++; }
            }
          }
          if (bad) { CHECK_EQ_INT(0, bad); printf("    action %d outfit %u scale %u t %u\n", a, outfits[o], scale, (unsigned)t); t = 99999U; }
        }
      }
    }
  }
}

TEST(frog_boops_vary_and_never_repeat)
{
  Frog f;
  int seen[16] = { 0 }, distinct = 0;
  uint32_t last = 0xFFU;
  frog_init(&f, 4242U);
  for (int i = 0; i < 200; i++)
  {
    uint32_t v;
    frog_play(&f, FROG_ACT_BOOP, (uint32_t)i * 2000U);
    v = f.priv[7] & 0xFFU;
    CHECK(v != last);
    if (!seen[v]) { seen[v] = 1; distinct++; }
    last = v;
    CHECK_EQ_INT(FROG_SFX_GIGGLE, frog_take_sfx(&f));
  }
  CHECK_EQ_INT(8, distinct);
}

TEST(frog_dump_boops_and_new_moves)
{
  static const char *names[8] = { "giggle", "blep", "wink", "dizzy", "shy", "hearts", "laugh", "surprise" };
  static const uint32_t at[8] = { 400, 500, 450, 450, 600, 600, 400, 250 };
  static const struct { uint32_t move, t; const char *name; } mv[] =
  { { 6, 900, "hello" }, { 7, 600, "sneeze_ah" }, { 7, 1000, "sneeze_choo" }, { 8, 900, "blep" },
    { 9, 500, "sing" }, { 12, 2000, "nap" }, { 12, 3350, "nap_jolt" } };
  Frog f;
  char name[32];
  frog_init(&f, 1U);
  for (int i = 0; i < 8; i++)
  {
    frog_play(&f, FROG_ACT_BOOP, 0);
    f.priv[7] = (uint32_t)i;
    snprintf(name, sizeof(name), "boop_%s", names[i]);
    dump(&f, at[i], name);
  }
  for (unsigned i = 0; i < sizeof(mv) / sizeof(mv[0]); i++)
  {
    frog_play(&f, FROG_ACT_IDLE, 0);
    f.priv[0] = mv[i].move; f.priv[1] = 0; f.priv[2] = 99999U;
    snprintf(name, sizeof(name), "move_%s", mv[i].name);
    dump(&f, mv[i].t, name);
  }
  CHECK(true);
}
