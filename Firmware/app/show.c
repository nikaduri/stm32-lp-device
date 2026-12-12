/**
 * @file    show.c
 * @brief   See show.h.
 *
 * A show is a list of scenes with fixed start times worked out in
 * show_start() (the song scene is as long as the song). show_update() fires
 * the cues (frog actions, music) as their time comes; show_draw() draws any
 * moment from the time alone: fireworks, confetti, balloons and sparkles are
 * functions of (seed, time), so nothing is stored per particle, frames are
 * repeatable for a seed, and skipping is just stopping.
 *
 * No text anywhere: the only digits are the age and the year.
 */
#include "show.h"
#include "art.h"
#include "art_data.h"
#include "rng.h"
#include <string.h>

/* ------------------------------------------------------------ scenes */
enum { B_CANDLE = 0, B_BRING, B_SONG, B_COUNT, B_BLOW, B_HUG, B_END };
enum { N_COUNTDOWN = 0, N_FIREWORKS, N_YEAR, N_SONG, N_FINALE, N_END };

#define B_CANDLE_MS     4000U
#define B_BRING_MS      5500U
#define B_COUNT_MS      8000U
#define B_BLOW_MS       5000U
#define B_HUG_MS        6000U
#define B_SONG_MIN_MS   13000U
#define B_SONG_MAX_MS   22000U

#define N_COUNTDOWN_MS  4500U
#define N_FIREWORKS_MS  10000U
#define N_YEAR_MS       6500U
#define N_FINALE_MS     7000U
#define N_SONG_MIN_MS   33000U
#define N_SONG_MAX_MS   60000U

/* frog sizes in the shows (num/16 of full size) */
#define FROG_NUM_BIG    10U
#define FROG_NUM_SMALL  8U
#define FROG_DEN        16U
#define GROUND_Y        63
/* The panel's top 16 rows glow yellow, the rest blue: numbers stay whole in
 * the blue part, the sky effects and the year up top use the yellow band. */
#define YELLOW_ROWS     16
#define NUM_Y           28   /* centre of the age in the blue part */

typedef struct
{
  uint32_t scene_at[8];   /* scene start, ms after show start; [last] = end */
  uint8_t  scenes;
  uint8_t  scene;         /* current scene */
  uint8_t  cue;           /* next cue */
  uint8_t  pad;
  uint32_t seed;          /* effects seed */
} ShowState;

_Static_assert(sizeof(ShowState) <= sizeof(((Show *)0)->priv), "Show.priv too small");

static ShowState *st(Show *s)             { return (ShowState *)(void *)s->priv; }
static const ShowState *cst(const Show *s) { return (const ShowState *)(const void *)s->priv; }

/* ------------------------------------------------------------ cues */
typedef enum { CUE_FROG = 0, CUE_SONG, CUE_HAT, CUE_STOP_SONG } CueKind;
typedef struct { uint8_t scene; uint16_t at_ms; uint8_t kind; uint8_t arg; } Cue;

static const Cue k_bday_cues[] =
{
  { B_CANDLE, 0,    CUE_FROG, FROG_ACT_WALK },
  { B_BRING,  3300, CUE_FROG, FROG_ACT_BOW },     /* puts the cake down */
  { B_BRING,  4300, CUE_FROG, FROG_ACT_WALK },    /* steps aside */
  { B_SONG,   0,    CUE_HAT,  1 },
  { B_SONG,   0,    CUE_SONG, 0 },
  { B_SONG,   0,    CUE_FROG, FROG_ACT_CLAP },
  { B_COUNT,  0,    CUE_FROG, FROG_ACT_LOOKUP },
  { B_COUNT,  3400, CUE_FROG, FROG_ACT_DANCE },
  { B_BLOW,   0,    CUE_STOP_SONG, 0 },
  { B_BLOW,   0,    CUE_FROG, FROG_ACT_BLOW },
  { B_BLOW,   2300, CUE_FROG, FROG_ACT_BOOP },     /* giggle and a heart */
  { B_HUG,    600,  CUE_FROG, FROG_ACT_HUG },
  { B_HUG,    4000, CUE_FROG, FROG_ACT_WAVE },
};

static const Cue k_ny_cues[] =
{
  { N_COUNTDOWN, 0,    CUE_FROG, FROG_ACT_EARS },
  { N_FIREWORKS, 0,    CUE_FROG, FROG_ACT_LOOKUP },
  { N_YEAR,      1100, CUE_FROG, FROG_ACT_STARTLED },
  { N_YEAR,      2200, CUE_FROG, FROG_ACT_CLAP },
  { N_SONG,      0,    CUE_HAT,  1 },
  { N_SONG,      0,    CUE_SONG, 0 },
  { N_SONG,      0,    CUE_FROG, FROG_ACT_SPARKLER },
  { N_FINALE,    0,    CUE_STOP_SONG, 0 },
  { N_FINALE,    0,    CUE_FROG, FROG_ACT_LOOKUP },
  { N_FINALE,    2600, CUE_FROG, FROG_ACT_WAVE },
};

static const Cue *cues_of(const Show *s, uint8_t *n)
{
  if (s->kind == EVENT_NEW_YEAR) { *n = (uint8_t)(sizeof(k_ny_cues) / sizeof(k_ny_cues[0])); return k_ny_cues; }
  *n = (uint8_t)(sizeof(k_bday_cues) / sizeof(k_bday_cues[0]));
  return k_bday_cues;
}

/* ------------------------------------------------------------ helpers */
static uint32_t clampu(uint32_t v, uint32_t lo, uint32_t hi) { return (v < lo) ? lo : ((v > hi) ? hi : v); }
static int32_t prog(uint32_t t, uint32_t a, uint32_t b)
{
  if (t <= a) { return 0; }
  if (t >= b) { return 256; }
  return (int32_t)(((t - a) * 256U) / (b - a));
}
static int16_t lerp(int16_t a, int16_t b, int32_t k) { return (int16_t)(a + ((int32_t)(b - a) * k) / 256); }
static uint32_t hash2(uint32_t a, uint32_t b) { return art_hash(a * 0x9E3779B1UL ^ (b + 0x7F4A7C15UL)); }

static uint8_t scene_at(const ShowState *ss, uint32_t t)
{
  uint8_t i = 0;
  while ((i < ss->scenes) && (t >= ss->scene_at[i + 1U])) { i++; }
  return i;
}

static uint32_t show_len(const ShowState *ss) { return ss->scene_at[ss->scenes]; }

/* ------------------------------------------------------------ API */
void show_start(Show *s, EventKind kind, uint16_t number, uint8_t xmas_pick,
                Frog *frog, MusicPlayer *music, uint32_t seed, uint32_t now_ms)
{
  ShowState *ss;
  uint32_t song;
  memset(s, 0, sizeof(*s));
  s->kind = (kind == EVENT_NEW_YEAR) ? EVENT_NEW_YEAR : EVENT_BIRTHDAY;
  s->number = number;
  s->frog = frog;
  s->music = music;
  s->rng = (seed != 0U) ? seed : 0xB1A7DA7EUL;
  s->start_ms = now_ms;
  ss = st(s);
  ss->seed = rng_next(&s->rng);

  if (s->kind == EVENT_BIRTHDAY)
  {
    s->song = SONG_HAPPY_BIRTHDAY;
    song = clampu(song_length_ms(s->song) + 1000U, B_SONG_MIN_MS, B_SONG_MAX_MS);
    ss->scenes = B_END;
    ss->scene_at[B_CANDLE] = 0U;
    ss->scene_at[B_BRING]  = B_CANDLE_MS;
    ss->scene_at[B_SONG]   = ss->scene_at[B_BRING] + B_BRING_MS;
    ss->scene_at[B_COUNT]  = ss->scene_at[B_SONG] + song;
    ss->scene_at[B_BLOW]   = ss->scene_at[B_COUNT] + B_COUNT_MS;
    ss->scene_at[B_HUG]    = ss->scene_at[B_BLOW] + B_BLOW_MS;
    ss->scene_at[B_END]    = ss->scene_at[B_HUG] + B_HUG_MS;
  }
  else
  {
    s->song = (song_xmas_count() > 0U) ? song_xmas_at(xmas_pick) : SONG_JINGLE_BELLS;
    song = clampu(song_length_ms(s->song) + 1500U, N_SONG_MIN_MS, N_SONG_MAX_MS);
    ss->scenes = N_END;
    ss->scene_at[N_COUNTDOWN] = 0U;
    ss->scene_at[N_FIREWORKS] = N_COUNTDOWN_MS;
    ss->scene_at[N_YEAR]      = ss->scene_at[N_FIREWORKS] + N_FIREWORKS_MS;
    ss->scene_at[N_SONG]      = ss->scene_at[N_YEAR] + N_YEAR_MS;
    ss->scene_at[N_FINALE]    = ss->scene_at[N_SONG] + song;
    ss->scene_at[N_END]       = ss->scene_at[N_FINALE] + N_FINALE_MS;
  }
  s->running = true;
  if (frog != NULL) { frog_set_outfit(frog, 0U); frog_play(frog, FROG_ACT_IDLE, now_ms); }
  show_update(s, now_ms);
}

static void finish(Show *s, uint32_t now_ms)
{
  s->running = false;
  if (s->music != NULL) { mp_stop(s->music); }
  if (s->frog != NULL) { frog_set_outfit(s->frog, FROG_HAT); frog_play(s->frog, FROG_ACT_IDLE, now_ms); }
}

void show_update(Show *s, uint32_t now_ms)
{
  ShowState *ss = st(s);
  uint32_t t;
  uint8_t n;
  const Cue *cues;
  if (!s->running) { return; }
  t = now_ms - s->start_ms;
  if (t >= show_len(ss)) { finish(s, now_ms); return; }
  ss->scene = scene_at(ss, t);

  cues = cues_of(s, &n);
  while ((ss->cue < n) && (t >= ss->scene_at[cues[ss->cue].scene] + cues[ss->cue].at_ms))
  {
    const Cue *c = &cues[ss->cue++];
    switch (c->kind)
    {
      case CUE_FROG:
        if (s->frog != NULL) { frog_play(s->frog, (FrogAction)c->arg, now_ms); }
        break;
      case CUE_SONG:
        if (s->music != NULL) { mp_play(s->music, s->song, now_ms); }
        break;
      case CUE_STOP_SONG:
        if (s->music != NULL) { mp_stop(s->music); }
        break;
      default:
        if (s->frog != NULL) { frog_set_outfit(s->frog, c->arg ? FROG_HAT : 0U); }
        break;
    }
  }
  if (s->frog != NULL)
  {
    if (s->music != NULL) { frog_set_beat(s->frog, mp_beat_ms(s->music), mp_note_started(s->music)); }
    frog_update(s->frog, now_ms);
  }
}

bool show_running(const Show *s) { return s->running; }

void show_skip(Show *s)
{
  if (s->running) { finish(s, s->start_ms + show_len(cst(s))); }
}

uint32_t show_length_ms(const Show *s) { return show_len(cst(s)); }

/* ------------------------------------------------------------ props */
static void draw_stars(Canvas *c, uint32_t seed, uint32_t t, int16_t max_y)
{
  uint8_t i;
  for (i = 0; i < 22U; i++)
  {
    uint32_t h = hash2(seed, i);
    int16_t x = (int16_t)(h % 128U), y = (int16_t)((h >> 8) % (uint32_t)max_y);
    uint32_t tw = hash2(h, (t + (h & 1023U)) / 700U);
    if ((tw & 7U) == 0U) { continue; }                 /* twinkle off */
    if ((tw & 7U) == 1U) { art_star(c, x, y, 1, INK_WHITE); }
    else { art_px(c, x, y, INK_WHITE); }
  }
}

/* Candle standing on (x, base_y); flame 0 = out. Returns the flame tip y. */
static void draw_candle(Canvas *c, int16_t x, int16_t base_y, uint32_t t, uint8_t flame, bool glow)
{
  int16_t top = (int16_t)(base_y - 10);
  int16_t sway = (int16_t)(art_sin((uint8_t)(t / 3U)) / 90 + art_sin((uint8_t)(t / 7U + 40U)) / 120);
  int16_t fy = (int16_t)(top - 5);
  int16_t fh = (int16_t)(4 + ((hash2(t / 90U, 7U) & 3U) == 0U ? 1 : 0));
  int16_t j;
  if (glow && (flame > 0U))
  {
    art_fill_ellipse(c, x, fy, (int16_t)(13 + (fh - 4)), (int16_t)(12 + (fh - 4)), INK_LIGHT25);
  }
  /* stick with a spiral stripe */
  art_fill_rect(c, (int16_t)(x - 3), (int16_t)(top - 1), 7, 12, INK_BLACK);
  art_fill_rect(c, (int16_t)(x - 2), top, 5, 10, INK_WHITE);
  for (j = 0; j < 10; j += 3) { art_line(c, (int16_t)(x - 2), (int16_t)(top + j + 2), (int16_t)(x + 2), (int16_t)(top + j), INK_BLACK); }
  art_px(c, x, (int16_t)(top - 1), INK_WHITE);   /* wick */
  art_px(c, x, (int16_t)(top - 2), INK_WHITE);
  if (flame == 0U) { return; }
  /* teardrop flame, flickering and swaying, with a dark heart */
  {
    int16_t s = (int16_t)((flame >= 2U) ? 2 : 1);
    int16_t cx = (int16_t)(x + sway * flame / 3);
    int16_t tip = (int16_t)(fy - fh - ((flame >= 3U) ? 2 : 0));
    art_fill_ellipse(c, cx, fy, s, (int16_t)(s + 1), INK_WHITE);
    art_line(c, cx, tip, cx, fy, INK_WHITE);
    art_line(c, (int16_t)(cx - 1), (int16_t)(tip + 2), (int16_t)(cx - 1), fy, INK_WHITE);
    art_line(c, (int16_t)(cx + 1), (int16_t)(tip + 2), (int16_t)(cx + 1), fy, INK_WHITE);
    art_px(c, (int16_t)(cx + ((sway > 0) ? 1 : -1)), (int16_t)(tip + 1), INK_WHITE);
    if (flame >= 3U) { art_px(c, cx, (int16_t)(fy + 1), INK_BLACK); art_px(c, cx, fy, INK_BLACK); }
  }
}

static void draw_cake(Canvas *c, int16_t cx, int16_t base_y)
{
  /* black halo so the cake reads in front of the frog */
  art_fill_rect(c, (int16_t)(cx - ART_CAKE.w / 2 - 1), (int16_t)(base_y - ART_CAKE.h + 8), (int16_t)(ART_CAKE.w + 2), (int16_t)(ART_CAKE.h - 8), INK_BLACK);
  art_pic(c, (int16_t)(cx - ART_CAKE.w / 2), (int16_t)(base_y - ART_CAKE.h + 1), &ART_CAKE, false);
}
#define CAKE_TOP 21   /* candle base above the cake's bottom */

static void draw_balloon(Canvas *c, int16_t x, int16_t y, uint8_t wobble, uint8_t kind)
{
  int16_t sx = (int16_t)(art_sin(wobble) / 60);
  art_fill_ellipse(c, x, y, 6, 7, INK_BLACK);
  art_fill_ellipse(c, x, y, 5, 6, (kind & 1U) ? INK_LIGHT50 : INK_WHITE);
  art_ring_ellipse(c, x, y, 5, 6, 1, INK_WHITE);
  art_fill_ellipse(c, (int16_t)(x - 2), (int16_t)(y - 3), 1, 1, INK_BLACK);   /* shine */
  art_px(c, x, (int16_t)(y + 7), INK_WHITE);                                   /* knot */
  art_hspan(c, (int16_t)(x - 1), (int16_t)(x + 1), (int16_t)(y + 8), INK_WHITE);
  art_curve(c, x, (int16_t)(y + 9), (int16_t)(x + sx), (int16_t)(y + 14), (int16_t)(x - sx), (int16_t)(y + 20), INK_WHITE);
}

/* ------------------------------------------------------------ particles */
/* Confetti falling from the top; settle = pieces land and lie at the bottom. */
static void draw_confetti(Canvas *c, uint32_t seed, uint32_t t, uint8_t count, bool settle)
{
  uint8_t i;
  for (i = 0; i < count; i++)
  {
    uint32_t h = hash2(seed ^ 0xC0FFEEU, i);
    uint32_t start = (h >> 20) % 2600U;
    int32_t age, y;
    int16_t x;
    uint32_t speed = 18U + ((h >> 4) & 15U);          /* px per second */
    if (t < start) { continue; }
    age = (int32_t)(t - start);
    y = -4 + (age * (int32_t)speed) / 1000;
    if (!settle) { y = (y % 76) - 4; }
    x = (int16_t)((h % 128U) + art_sin((uint8_t)(age / 6 + (int32_t)(h >> 12))) / 32);
    if (settle && (y >= 61 - (int32_t)(h & 1U)))
    {
      y = 61 + (int32_t)(h & 1U);
      art_hspan(c, x, (int16_t)(x + 1), (int16_t)y, INK_WHITE);
      continue;
    }
    switch ((age / 120 + (int32_t)h) & 3)
    {
      case 0:  art_hspan(c, x, (int16_t)(x + 2), (int16_t)y, INK_WHITE); break;
      case 1:  art_px(c, x, (int16_t)y, INK_WHITE); art_px(c, (int16_t)(x + 1), (int16_t)(y + 1), INK_WHITE); break;
      case 2:  art_px(c, x, (int16_t)y, INK_WHITE); art_px(c, x, (int16_t)(y + 1), INK_WHITE); art_px(c, x, (int16_t)(y + 2), INK_WHITE); break;
      default: art_px(c, (int16_t)(x + 1), (int16_t)y, INK_WHITE); art_px(c, x, (int16_t)(y + 1), INK_WHITE); break;
    }
  }
}

/* Twinkling 4-point sparkles scattered around a box. */
static void draw_sparkles(Canvas *c, uint32_t seed, uint32_t t, int16_t cx, int16_t cy, int16_t rx, int16_t ry, uint8_t count)
{
  uint8_t i;
  for (i = 0; i < count; i++)
  {
    uint32_t h = hash2(seed ^ 0x5A5AU, i);
    uint32_t period = 900U + (h & 511U);
    uint32_t ph = (t + (h >> 9)) % period;
    uint32_t life = hash2(h, (t + (h >> 9)) / period);
    int16_t x = (int16_t)(cx - rx + (int16_t)(life % (uint32_t)(2 * rx + 1)));
    int16_t y = (int16_t)(cy - ry + (int16_t)((life >> 10) % (uint32_t)(2 * ry + 1)));
    int16_t size = (ph < period / 3U) ? 1 : ((ph < (2U * period) / 3U) ? 2 : 1);
    if (ph > (period * 5U) / 6U) { continue; }
    art_star(c, x, y, size, INK_WHITE);
  }
}

typedef enum { BURST_RING = 0, BURST_STAR, BURST_HEART, BURST_DOUBLE, BURST_KINDS } BurstKind;

/* One firework: rocket from (x0, bottom) up to (cx, cy) over the launch
 * time, then a burst. age_ms counts from the burst (negative = still
 * rising). */
#define ROCKET_MS 650
#define BURST_MS  1700
static void draw_firework(Canvas *c, int16_t x0, int16_t cx, int16_t cy, int32_t age, uint8_t kind, int16_t size, uint32_t seed)
{
  uint8_t i, n;
  if ((age < -ROCKET_MS) || (age > BURST_MS)) { return; }
  if (age < 0)
  {
    int32_t k = art_ease_out(((age + ROCKET_MS) * 256) / ROCKET_MS);
    int16_t x = lerp(x0, cx, k), y = lerp(GROUND_Y + 2, cy, k);
    art_fill_rect(c, x, (int16_t)(y - 1), 2, 3, INK_WHITE);
    for (i = 1; i < 6U; i++)
    {
      if (hash2(seed + i, (uint32_t)age / 40U) & 1U) { art_px(c, (int16_t)(x + (int16_t)(hash2(i, seed) % 3U) - 1), (int16_t)(y + 2 + i * 2), INK_WHITE); }
    }
    return;
  }
  if (age < 70) { art_fill_ellipse(c, cx, cy, 3, 3, INK_WHITE); return; }   /* flash */
  n = (kind == BURST_HEART) ? 20U : ((kind == BURST_DOUBLE) ? 14U : 18U);
  {
    int32_t k = art_ease_out((age * 256) / 1000);
    int32_t droop = ((int32_t)age * age) / 90000;      /* gravity */
    for (i = 0; i < n; i++)
    {
      uint8_t ang = (uint8_t)((i * 256U) / n + (seed & 15U));
      int32_t r = (size * k) / 256;
      int16_t dx, dy;
      uint32_t h = hash2(seed, i);
      if (kind == BURST_HEART)
      {
        /* heart curve: x = 16 sin^3, y = -(13 cos - 5 cos2 - 2 cos3 - cos4) */
        int32_t s1 = art_sin(ang), c1 = art_sin((uint8_t)(ang + 64U));
        int32_t c2 = art_sin((uint8_t)(2U * ang + 64U)), c3 = art_sin((uint8_t)(3U * ang + 64U)), c4 = art_sin((uint8_t)(4U * ang + 64U));
        int32_t hx = (16 * s1 * s1 / 127 * s1 / 127) / 127;
        int32_t hy = -(13 * c1 - 5 * c2 - 2 * c3 - c4) / 127;
        dx = (int16_t)((hx * r) / 16);
        dy = (int16_t)((hy * r) / 16);
      }
      else
      {
        int32_t rr = r;
        if ((kind == BURST_STAR) && (i & 1U)) { rr = (r * 5) / 10; }
        dx = (int16_t)((art_sin(ang) * rr) / 127);
        dy = (int16_t)((art_sin((uint8_t)(ang + 64U)) * rr) / 127);
      }
      dy = (int16_t)(dy + droop);
      /* fade: sparks wink out one by one in the last part */
      if ((age > 900) && ((int32_t)(h % 900U) < (age - 900))) { continue; }
      if ((age > 600) && (((h >> 12) + (uint32_t)age / 70U) % 5U == 0U)) { continue; }
      {
        int16_t px = (int16_t)(cx + dx), py = (int16_t)(cy + dy);
        if (age < 450)
        {
          /* streak back towards the centre */
          art_line(c, px, py, (int16_t)(cx + (dx * 2) / 3), (int16_t)(cy + (dy * 2) / 3 + droop / 2), INK_WHITE);
        }
        else if (age < 900) { art_px(c, px, py, INK_WHITE); art_px(c, px, (int16_t)(py + 1), INK_WHITE); }
        else { art_px(c, px, py, INK_WHITE); }
      }
      if (kind == BURST_DOUBLE)
      {
        int16_t ix = (int16_t)(cx + dx / 2), iy = (int16_t)(cy + (dy - droop) / 2 + droop);
        if ((age > 150) && (age < 1100)) { art_px(c, ix, iy, INK_WHITE); }
      }
    }
  }
}

/* Fireworks scheduled every `every` ms through [from, to) of show time,
 * bursting inside the box. */
static void draw_fireworks(Canvas *c, uint32_t seed, uint32_t t, uint32_t from, uint32_t to, uint32_t every,
                           int16_t bx0, int16_t bx1, int16_t by0, int16_t by1, int16_t size)
{
  uint32_t k, k0, k1;
  if (t + ROCKET_MS < from) { return; }
  k1 = (t + ROCKET_MS - from) / every;
  k0 = (t > from + BURST_MS + every) ? (t - from - BURST_MS) / every : 0U;
  if (k0 > 0U) { k0--; }
  for (k = k0; k <= k1 + 1U; k++)
  {
    uint32_t h = hash2(seed, k);
    uint32_t at = from + k * every + (h % (every / 2U + 1U));
    int16_t cx, cy;
    if (at >= to) { continue; }
    cx = (int16_t)(bx0 + (int16_t)((h >> 8) % (uint32_t)(bx1 - bx0 + 1)));
    cy = (int16_t)(by0 + (int16_t)((h >> 16) % (uint32_t)(by1 - by0 + 1)));
    draw_firework(c, (int16_t)(cx + (int16_t)((h >> 4) % 21U) - 10), cx, cy, (int32_t)(t - at),
                  (uint8_t)((h >> 24) % BURST_KINDS), (int16_t)(size + (int16_t)((h >> 28) & 3U) * 2), h);
  }
}

/* ------------------------------------------------------------ birthday */
static void frog_at(const Show *s, Canvas *c, uint32_t now, int16_t x, uint8_t num)
{
  if (s->frog != NULL) { frog_draw_at(s->frog, c, now, x, GROUND_Y, num, FROG_DEN); }
}

static void draw_birthday(const Show *s, Canvas *c, uint32_t now, uint32_t t)
{
  const ShowState *ss = cst(s);
  uint8_t sc = scene_at(ss, t);
  uint32_t ts = t - ss->scene_at[sc];
  const int16_t CAKE_X = 92, FROG_X = 38, CANDLE0_X = 64, CANDLE0_Y = 40;
  int16_t cake_base = GROUND_Y;
  uint32_t seed = ss->seed;

  switch (sc)
  {
    case B_CANDLE:
    {
      /* darkness, a spark, the flame grows and flickers */
      uint8_t flame = (ts < 900U) ? 0U : ((ts < 1100U) ? 1U : ((ts < 1300U) ? 2U : 3U));
      if ((ts >= 700U) && (ts < 900U)) { art_star(c, CANDLE0_X, (int16_t)(CANDLE0_Y - 16), (int16_t)(1 + (ts - 700U) / 70U), INK_WHITE); }
      draw_candle(c, CANDLE0_X, CANDLE0_Y, now, flame, true);
      break;
    }
    case B_BRING:
    {
      /* the frog waddles in with the cake balanced on its head; the candle
       * floats over and drops onto the cake; the frog lifts the cake down
       * beside it (a little bow) and steps aside, growing to stage size */
      const int16_t STOP_X = 58;
      int32_t walk = art_ease_out(prog(ts, 0, 3000));
      int16_t fx = lerp(-34, STOP_X, walk);
      int16_t bob = (int16_t)((ts < 3000U) ? (((ts / 220U) & 1U) ? -1 : 0) : 0);
      int16_t head_y = (int16_t)(GROUND_Y - (52 * FROG_NUM_SMALL) / FROG_DEN + bob);   /* cake bottom on the head */
      int16_t cake_x = fx, cake_y = head_y;
      uint8_t num = FROG_NUM_SMALL;
      int32_t drop = art_ease_back(prog(ts, 2700, 3200));
      int16_t candle_x = lerp(CANDLE0_X, STOP_X, prog(ts, 400, 2700));
      int16_t candle_y;
      if (ts >= 3400U)
      {
        /* lift down: an arc from the head to the floor on the right */
        int32_t k = art_ease_in_out(prog(ts, 3400, 4200));
        cake_x = lerp(STOP_X, CAKE_X, k);
        cake_y = (int16_t)(lerp(head_y, GROUND_Y, k) - (art_sin((uint8_t)(k / 2)) * 8) / 127);
        fx = lerp(STOP_X, FROG_X, art_ease_in_out(prog(ts, 4300, 5400)));
        num = (uint8_t)(FROG_NUM_SMALL + ((FROG_NUM_BIG - FROG_NUM_SMALL) * prog(ts, 4300, 5400)) / 256);
      }
      candle_y = (ts < 3200U) ? lerp(CANDLE0_Y, (int16_t)(cake_y - CAKE_TOP), drop) : (int16_t)(cake_y - CAKE_TOP);
      if (ts >= 3200U) { candle_x = cake_x; }
      frog_at(s, c, now, fx, num);
      draw_cake(c, cake_x, cake_y);
      draw_candle(c, candle_x, candle_y, now, 3U, ts < 1500U);
      break;
    }
    case B_SONG:
    {
      /* balloons float up behind, the frog claps on the beat */
      uint8_t i;
      for (i = 0; i < 6U; i++)
      {
        uint32_t h = hash2(seed ^ 0xBA11U, i);
        uint32_t at = i * 2100U + (h % 700U);
        int32_t age;
        if (ts < at) { continue; }
        age = (int32_t)(ts - at);
        draw_balloon(c, (int16_t)(6 + (h % 116U) + art_sin((uint8_t)(age / 12)) / 40),
                     (int16_t)(74 - (age * (int32_t)(10U + ((h >> 8) & 7U))) / 1000), (uint8_t)(age / 8), (uint8_t)i);
      }
      draw_cake(c, CAKE_X, cake_base);
      draw_candle(c, CAKE_X, (int16_t)(cake_base - CAKE_TOP), now, 3U, false);
      frog_at(s, c, now, FROG_X, FROG_NUM_BIG);
      break;
    }
    case B_COUNT:
    {
      /* the age counts up in big digits, then sparkles and confetti */
      int32_t k = art_ease_out(prog(ts, 300, 3300));
      uint16_t v = (uint16_t)(1 + ((int32_t)(s->number > 0U ? s->number - 1U : 0U) * k) / 256);
      int32_t k2 = art_ease_out(prog((ts > 70U) ? ts - 70U : 0U, 300, 3300));
      uint16_t v2 = (uint16_t)(1 + ((int32_t)(s->number > 0U ? s->number - 1U : 0U) * k2) / 256);
      int16_t pop = (v != v2) ? -2 : 0;
      int16_t cell = 3;
      int32_t slide = art_ease_in_out(prog(ts, 0, 400));
      draw_cake(c, lerp(CAKE_X, CAKE_X + 8, slide), cake_base);
      draw_candle(c, lerp(CAKE_X, CAKE_X + 8, slide), (int16_t)(cake_base - CAKE_TOP), now, 3U, false);
      frog_at(s, c, now, lerp(FROG_X, (int16_t)(FROG_X - 14), slide), FROG_NUM_BIG);
      if (ts < 300U) { break; }
      if ((ts >= 3300U) && (ts < 3500U)) { cell = 4; }     /* last number pops */
      if (ts >= 3300U) { draw_sparkles(c, seed, now, 64, NUM_Y, 26, 14, 7); }
      art_digits(c, 64, (int16_t)(NUM_Y + pop), v, cell, INK_WHITE);
      if (ts >= 3300U)
      {
        draw_firework(c, 64, 64, NUM_Y, (int32_t)(ts - 3300U), BURST_RING, 36, seed);
        draw_confetti(c, seed, ts - 3300U, 28U, false);
      }
      break;
    }
    case B_BLOW:
    {
      /* deep breath, a gust flies to the candle, flame bends and goes out,
       * a curl of smoke, then a giggle with a heart */
      uint8_t flame = (ts < 1150U) ? 3U : ((ts < 1350U) ? 1U : 0U);
      int16_t i;
      draw_cake(c, CAKE_X + 8, cake_base);
      draw_candle(c, CAKE_X + 8, (int16_t)(cake_base - CAKE_TOP), now + ((ts > 800U) ? 400U : 0U), flame, false);
      frog_at(s, c, now, (int16_t)(FROG_X - 14), FROG_NUM_BIG);
      art_digits(c, 64, NUM_Y, s->number, 3, INK_WHITE);
      if ((ts > 700U) && (ts < 1300U))
      {
        int32_t k = prog(ts, 700, 1300);
        for (i = 0; i < 3; i++)
        {
          int16_t gx = lerp(38, (int16_t)(CAKE_X + 2), k), gy = (int16_t)(46 + i * 3 - 3);
          art_line(c, (int16_t)(gx - 6 + i * 2), gy, (int16_t)(gx + i), gy, INK_WHITE);
        }
      }
      if (ts >= 1250U)
      {
        /* smoke: a few soft puffs rising and curling */
        for (i = 0; i < 5; i++)
        {
          int32_t age = (int32_t)ts - 1250 - i * 180;
          int16_t sx, sy, r;
          if ((age < 0) || (age > 2400)) { continue; }
          sx = (int16_t)(CAKE_X + 8 + art_sin((uint8_t)(age / 6 + i * 40)) / 30);
          sy = (int16_t)(GROUND_Y - CAKE_TOP - 14 - age / 60);
          r = (int16_t)(1 + age / 700);
          art_fill_ellipse(c, sx, sy, r, r, (age > 1500) ? INK_LIGHT25 : INK_LIGHT50);
        }
      }
      draw_confetti(c, seed, ts + 4700U, 28U, false);
      break;
    }
    default: /* B_HUG */
    {
      /* the cake slides away, the number comes down, the frog hugs it, the
       * confetti settles */
      int32_t k = art_ease_in_out(prog(ts, 0, 700));
      int16_t nx = 64, ny = lerp(NUM_Y, 32, k);
      int16_t cell = (k > 128) ? 4 : 3;
      int16_t cake_x = lerp((int16_t)(CAKE_X + 8), 160, k);
      draw_cake(c, cake_x, cake_base);
      draw_candle(c, cake_x, (int16_t)(cake_base - CAKE_TOP), now, 0U, false);
      art_digits(c, nx, ny, s->number, cell, INK_WHITE);
      frog_at(s, c, now, lerp((int16_t)(FROG_X - 14), 64, k), FROG_NUM_BIG);
      draw_sparkles(c, seed, now, nx, ny, 30, 18, 4);
      draw_confetti(c, seed, ts + 9700U, 28U, true);
      break;
    }
  }
}

/* ------------------------------------------------------------ New Year */
static void draw_new_year(const Show *s, Canvas *c, uint32_t now, uint32_t t)
{
  const ShowState *ss = cst(s);
  uint8_t sc = scene_at(ss, t);
  uint32_t ts = t - ss->scene_at[sc];
  uint32_t seed = ss->seed;

  draw_stars(c, seed, now, 40);
  switch (sc)
  {
    case N_COUNTDOWN:
    {
      /* 3, 2, 1: each number pops in big, shrinks a little and fades */
      uint32_t i = ts / 1500U, tt = ts % 1500U;
      int16_t cell = (tt < 90U) ? 7 : 6;
      if (i > 2U) { i = 2U; }
      if (tt < 1250U) { art_digits(c, 50, 40, (uint16_t)(3U - i), cell, INK_WHITE); }
      else { art_digits(c, 50, 40, (uint16_t)(3U - i), 6, INK_LIGHT50); }
      frog_at(s, c, now, 104, FROG_NUM_SMALL);
      break;
    }
    case N_FIREWORKS:
      draw_fireworks(c, seed, ts, 200U, N_FIREWORKS_MS, 650U, 16, 112, 8, 22, 19);
      frog_at(s, c, now, 64, FROG_NUM_SMALL);
      break;
    case N_YEAR:
    {
      /* one big rocket, a huge ring, and the year bursts out of it */
      int32_t age = (int32_t)ts - 1100;
      draw_fireworks(c, seed ^ 0x77U, ts, 0U, 800U, 400U, 10, 118, 6, 14, 14);
      draw_firework(c, 64, 64, NUM_Y, age, BURST_DOUBLE, 44, seed);
      if (age >= 0)
      {
        int32_t k = art_ease_back(prog((uint32_t)age, 0, 600));
        int16_t cell = (int16_t)(1 + (k * 2 + 128) / 256);
        if (cell > 3) { cell = 3; }
        if (cell < 1) { cell = 1; }
        /* the year rises into the yellow band by the end of the scene */
        int16_t yy = lerp(NUM_Y, 8, art_ease_in_out(prog((uint32_t)age, 3600, 5300)));
        if (age > 3600) { cell = (yy < 18) ? 2 : 3; }
        art_digits(c, 64, yy, s->number, cell, INK_WHITE);
        if (age > 400) { draw_sparkles(c, seed, now, 64, yy, 44, 12, 6); }
      }
      frog_at(s, c, now, 64, FROG_NUM_SMALL);
      break;
    }
    case N_SONG:
    {
      /* Christmas song: the year up top, fireworks at the sides, the frog
       * in its party hat waving a sparkler */
      uint32_t song_len = ss->scene_at[N_FINALE] - ss->scene_at[N_SONG];
      draw_fireworks(c, seed ^ 0x1234U, ts, 300U, song_len, 1500U, 10, 26, 10, 30, 13);
      draw_fireworks(c, seed ^ 0x4321U, ts, 1050U, song_len, 1500U, 102, 118, 10, 30, 13);
      art_digits(c, 64, 8, s->number, 2, INK_WHITE);
      draw_sparkles(c, seed, now, 64, 8, 34, 7, 3);
      frog_at(s, c, now, 64, FROG_NUM_BIG);
      break;
    }
    default: /* N_FINALE */
    {
      /* a last big burst: many fireworks at once, then the sparks fade */
      uint8_t i;
      for (i = 0; i < 7U; i++)
      {
        uint32_t h = hash2(seed ^ 0xF1A1EU, i);
        int16_t cx = (int16_t)(12 + (h % 104U)), cy = (int16_t)(6 + ((h >> 8) % 26U));
        draw_firework(c, cx, cx, cy, (int32_t)ts - 700 - (int32_t)(i * 160U + (h >> 20) % 120U), (uint8_t)(i % BURST_KINDS), (int16_t)(14 + (h >> 28)), h);
      }
      draw_firework(c, 64, 64, 30, (int32_t)ts - 1700, BURST_HEART, 30, seed ^ 3U);
      if (ts > 2600U) { draw_sparkles(c, seed, now, 64, 22, 60, 20, (uint8_t)((ts < 5000U) ? 8U : 3U)); }
      art_digits(c, 64, 8, s->number, 2, INK_WHITE);
      frog_at(s, c, now, 64, FROG_NUM_BIG);
      break;
    }
  }
}

void show_draw(const Show *s, Canvas *c, uint32_t now_ms)
{
  uint32_t t;
  if (!s->running) { return; }
  t = now_ms - s->start_ms;
  if (s->kind == EVENT_NEW_YEAR) { draw_new_year(s, c, now_ms, t); }
  else { draw_birthday(s, c, now_ms, t); }
}
