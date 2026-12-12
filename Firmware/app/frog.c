/**
 * @file    frog.c
 * @brief   See frog.h.
 *
 * Every frame is drawn from a FrogPose, a small set of numbers (where the
 * body is, how squashed, which eyes, which mouth, where the hands are, which
 * little effects float around). frog_pose() works the pose out from the
 * action and the time alone, so drawing is a pure function and any frame of
 * any action can be checked or dumped in the host tests.
 *
 * The frog is designed at full size in "local" units: x = 0 is its middle,
 * y = 0 is the ground (y grows down, so the frog lives at negative y). A Pen
 * maps local units to the screen at any size.
 */
#include "frog.h"
#include "art.h"
#include "rng.h"
#include <string.h>

/* ------------------------------------------------------------ pose */
typedef enum { EYE_OPEN = 0, EYE_HALF, EYE_CLOSED, EYE_HAPPY, EYE_WIDE, EYE_SAD, EYE_SQUINT, EYE_WINK, EYE_DIZZY } EyeKind;
typedef enum { MOUTH_SMILE = 0, MOUTH_CAT, MOUTH_GRIN, MOUTH_YAWN, MOUTH_O, MOUTH_FROWN, MOUTH_WAVY, MOUTH_CHEW, MOUTH_BLEP } MouthKind;
typedef enum { ARM_REST = 0, ARM_UP, ARM_WAVE, ARM_CLAP, ARM_EARS, ARM_HUG, ARM_HOLD, ARM_HIP, ARM_CHEEK } ArmKind;

typedef struct
{
  int16_t dx, dy;          /* whole frog */
  int8_t  sq;              /* + squash (wider, lower), - stretch */
  int8_t  hx, hy;          /* head offset from the body */
  uint8_t eyes;
  int8_t  lx, ly;          /* pupils look offset */
  uint8_t mouth;
  uint8_t mouth_size;      /* yawn / O size 0..4 */
  bool    blush;
  bool    puff;            /* cheeks puffed (blowing) */
  uint8_t arm[2];          /* 0 = frog's right (screen left), 1 = left */
  int8_t  arm_phase[2];    /* wave / clap motion -8..8 */
  /* effects, 0 = off, else progress 1..255 */
  uint8_t heart;
  uint8_t hearts;          /* how many hearts float up (0 = 1) */
  uint8_t stars;           /* dizzy stars circling the head, phase */
  uint8_t twinkle;         /* a sparkle by the eye (wink) */
  uint8_t zzz;
  uint8_t sweat;
  uint8_t tear;
  uint8_t bubble;          /* sleeping nose bubble size 0..6 */
  uint8_t notes;           /* tiny music notes (dance) */
  bool    sparkler;
  uint32_t sparkle_seed;
  /* fly and tongue (catching a fly) */
  bool    fly;
  int16_t fly_x, fly_y;
  uint8_t tongue;          /* 0..255 of the way to the fly */
} FrogPose;

/* ------------------------------------------------------------ priv use */
#define P_MOVE        0   /* current idle move | last move << 8 */
#define P_MOVE_START  1
#define P_BLINK_AT    2   /* next blink, ms */
#define P_BEAT        3   /* beat ms */
#define P_BEAT_ANCHOR 4   /* time of the last note that started on a beat */
#define P_FLAGS       5
#define P_MOVE_SEED   6
#define P_BOOP        7   /* boop variant | last variant << 8 */

#define F_SFX_GIGGLE  0x01U
#define F_RETURNED    0x02U   /* a one-shot ended and the frog went back to idle */

/* ------------------------------------------------------------ idle moves */
typedef enum
{
  MOVE_BREATHE = 0, MOVE_LOOK, MOVE_FLY, MOVE_HOP, MOVE_DANCE, MOVE_WIGGLE,
  MOVE_HELLO, MOVE_SNEEZE, MOVE_BLEP, MOVE_SING,
  MOVE_YAWN, MOVE_HEART, MOVE_NAP,   /* rare */
  MOVE_COUNT
} IdleMove;

static const uint16_t k_move_ms[MOVE_COUNT] = { 2600, 3200, 3400, 1500, 2600, 1600, 2200, 2200, 1800, 2800, 2200, 2400, 4200 };

/* Boop reactions, picked at random, never the same twice in a row. */
enum { BOOP_GIGGLE = 0, BOOP_BLEP, BOOP_WINK, BOOP_DIZZY, BOOP_SHY, BOOP_HEARTS, BOOP_LAUGH, BOOP_SURPRISE, BOOP_COUNT };

static const uint16_t k_action_ms[FROG_ACT_COUNT] =
{
  [FROG_ACT_WAKE]      = CFG_FROG_WAKE_MS,
  [FROG_ACT_BOOP]      = CFG_FROG_BOOP_MS,
  [FROG_ACT_GOODNIGHT] = CFG_FROG_GOODNIGHT_MS,
  [FROG_ACT_STARTLED]  = CFG_FROG_STARTLED_MS,
  [FROG_ACT_BOW]       = CFG_FROG_BOW_MS,
  [FROG_ACT_BLOW]      = CFG_FROG_BLOW_MS,
};

uint32_t frog_action_ms(FrogAction a)
{
  return ((unsigned)a < (unsigned)FROG_ACT_COUNT) ? k_action_ms[a] : 0U;
}

/* One-shots that hand back to the idle life when they end. */
static bool returns_to_idle(FrogAction a)
{
  return (a == FROG_ACT_WAKE) || (a == FROG_ACT_BOOP) || (a == FROG_ACT_STARTLED) || (a == FROG_ACT_BOW);
}

/* ------------------------------------------------------------ helpers */
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return (v < lo) ? lo : ((v > hi) ? hi : v); }

/* 0..256 progress of t through [a, b). */
static int32_t prog(uint32_t t, uint32_t a, uint32_t b)
{
  if (t <= a) { return 0; }
  if (t >= b) { return 256; }
  return (int32_t)(((t - a) * 256U) / (b - a));
}

/* -127..127 wave with the given period. */
static int16_t wave(uint32_t t, uint32_t period)
{
  return art_sin((uint8_t)(((t % period) * 256U) / period));
}

/* ------------------------------------------------------------ actions -> pose */
static void blink_eyes(const Frog *f, uint32_t now, FrogPose *p)
{
  uint32_t at = f->priv[P_BLINK_AT];
  if ((p->eyes == EYE_OPEN) && (now >= at) && (now < at + 130U)) { p->eyes = EYE_CLOSED; }
}

static void breathe(uint32_t t, FrogPose *p, uint32_t period)
{
  int16_t b = wave(t, period);
  p->sq = (int8_t)(p->sq + ((b > 40) ? 1 : 0));
  p->hy = (int8_t)(p->hy + ((b > 40) ? 1 : 0));
}

static void pose_idle(const Frog *f, uint32_t now, FrogPose *p)
{
  uint32_t mv = f->priv[P_MOVE] & 0xFFU;
  uint32_t t = now - f->priv[P_MOVE_START];
  uint32_t seed = f->priv[P_MOVE_SEED];
  int32_t k;

  breathe(now, p, 2400U);
  switch (mv)
  {
    case MOVE_LOOK:
    {
      /* look one way, then the other, then back; a curious head tilt */
      int8_t side = (seed & 1U) ? 1 : -1;
      if (t < 900U)        { p->lx = (int8_t)(3 * side); p->hx = (int8_t)side; }
      else if (t < 1100U)  { p->lx = 0; }
      else if (t < 2100U)  { p->lx = (int8_t)(-3 * side); p->hx = (int8_t)-side; }
      else if (t < 2600U)  { p->ly = -2; p->lx = 0; }
      if ((t >= 1000U) && (t < 1120U)) { p->eyes = EYE_CLOSED; }
      break;
    }
    case MOVE_FLY:
    {
      /* a fly buzzes in, the frog watches it, zap, munch, happy */
      int16_t fx, fy;
      int32_t a = prog(t, 0, 1500);
      p->fly = (t < 1700U);
      fx = (int16_t)(62 - (a * 30) / 256 + wave(t, 380U) / 40);
      fy = (int16_t)(-44 + wave(t, 520U) / 18 + (a * 4) / 256);
      p->fly_x = fx; p->fly_y = fy;
      p->lx = (int8_t)clampi((fx - 0) / 10, -3, 3);
      p->ly = (int8_t)clampi((fy + 40) / 5, -2, 2);
      if ((t >= 1500U) && (t < 1700U))
      {
        p->tongue = (uint8_t)clampi(art_sin((uint8_t)(prog(t, 1500, 1700) / 2)) * 2, 1, 255);
        p->mouth = MOUTH_O; p->mouth_size = 1;
      }
      else if ((t >= 1700U) && (t < 2600U)) { p->mouth = MOUTH_CHEW; p->mouth_size = (uint8_t)((t / 150U) & 1U); p->eyes = EYE_HAPPY; p->sq = (int8_t)(p->sq + (int8_t)((t / 150U) & 1U)); }
      else if (t >= 2600U) { p->eyes = EYE_HAPPY; p->blush = true; p->mouth = MOUTH_GRIN; }
      break;
    }
    case MOVE_HOP:
    {
      /* two little hops: crouch, jump, land squash */
      uint32_t h = t % 750U;
      if (h < 120U)      { p->sq = (int8_t)(p->sq + 3); }
      else if (h < 470U) { k = prog(h, 120, 470); p->dy = (int16_t)(-(art_sin((uint8_t)(k / 2)) * 6) / 127); p->sq = -2; p->arm[0] = p->arm[1] = ARM_UP; p->eyes = EYE_HAPPY; }
      else if (h < 580U) { p->sq = (int8_t)(p->sq + 3); }
      break;
    }
    case MOVE_DANCE:
    {
      int16_t s = wave(t, 650U);
      p->dx = (int16_t)(s / 32);
      p->hx = (int8_t)(s / 50);
      p->sq = (int8_t)((wave(t, 325U) > 0) ? 1 : -1);
      p->eyes = EYE_HAPPY;
      p->mouth = MOUTH_GRIN;
      p->arm[0] = ARM_WAVE; p->arm[1] = ARM_WAVE;
      p->arm_phase[0] = (int8_t)(s / 16); p->arm_phase[1] = (int8_t)(-s / 16);
      p->notes = (uint8_t)(((t % 1300U) * 255U) / 1300U);
      break;
    }
    case MOVE_WIGGLE:
      p->mouth = MOUTH_CAT;
      if (((t > 200U) && (t < 330U)) || ((t > 480U) && (t < 610U))) { p->eyes = EYE_CLOSED; }
      if (t > 700U) { p->eyes = EYE_HAPPY; p->blush = true; }
      break;
    case MOVE_HELLO:
      /* looks straight at you and waves hello */
      p->lx = 0; p->ly = 1;
      if ((t > 250U) && (t < 1900U)) { p->arm[1] = ARM_WAVE; p->arm_phase[1] = (int8_t)(wave(t, 300U) / 16); p->mouth = MOUTH_GRIN; p->blush = true; }
      break;
    case MOVE_SNEEZE:
      /* ah... ah... choo! */
      if (t < 900U)       { p->eyes = (t < 450U) ? EYE_HALF : EYE_SQUINT; p->mouth = MOUTH_O; p->mouth_size = (uint8_t)(t / 300U); p->sq = (int8_t)(-(int8_t)(t / 300U)); p->hy = (int8_t)(-(int8_t)(t / 300U)); }
      else if (t < 1150U) { p->eyes = EYE_SQUINT; p->mouth = MOUTH_YAWN; p->mouth_size = 2; p->sq = 4; p->hy = 3; p->dx = (int16_t)(((t / 40U) & 1U) ? 1 : -1); p->sweat = (uint8_t)clampi(prog(t, 900, 1150), 1, 255); }
      else if (t < 1700U) { p->eyes = EYE_CLOSED; p->mouth = MOUTH_WAVY; }
      else                { p->eyes = EYE_HAPPY; p->mouth = MOUTH_CAT; p->blush = true; }
      break;
    case MOVE_BLEP:
      /* sticks its tongue out, blinks, puts it back */
      if ((t > 200U) && (t < 1500U)) { p->mouth = MOUTH_BLEP; }
      if ((t > 600U) && (t < 730U)) { p->eyes = EYE_CLOSED; }
      break;
    case MOVE_SING:
      /* hums a little tune, swaying, notes floating */
      p->mouth = MOUTH_O; p->mouth_size = (uint8_t)(((t / 350U) & 1U) ? 1 : 0);
      p->eyes = EYE_HAPPY;
      p->hx = (int8_t)(wave(t, 1400U) / 64);
      p->dx = (int16_t)(wave(t, 1400U) / 90);
      p->notes = (uint8_t)(((t % 1400U) * 255U) / 1400U) | 1U;
      break;
    case MOVE_NAP:
      /* nods off... head droops, a z, then wakes with a jolt */
      if (t < 3200U)
      {
        k = art_ease_in_out(prog(t, 0, 1200));
        p->eyes = (t < 600U) ? EYE_HALF : EYE_CLOSED;
        p->hy = (int8_t)((k * 3) / 256);
        p->sq = (int8_t)((k * 1) / 256);
        if (t > 1100U) { p->zzz = (uint8_t)clampi(prog(t, 1100, 3200), 1, 255); }
      }
      else if (t < 3500U) { p->eyes = EYE_WIDE; p->dy = -3; p->sq = -2; p->sweat = (uint8_t)clampi(prog(t, 3200, 3500), 1, 255); }
      else { p->eyes = ((t > 3800U) && (t < 3920U)) ? EYE_CLOSED : EYE_OPEN; p->mouth = MOUTH_CAT; p->blush = true; }
      break;
    case MOVE_YAWN:
      k = prog(t, 0, 1600);
      if (t < 1600U)
      {
        p->mouth = MOUTH_YAWN; p->mouth_size = (uint8_t)((art_sin((uint8_t)(k / 2)) * 4) / 127);
        p->eyes = (p->mouth_size >= 2U) ? EYE_CLOSED : EYE_HALF;
        p->arm[0] = p->arm[1] = (p->mouth_size >= 2U) ? ARM_UP : ARM_REST;
        p->sq = (int8_t)(-(int8_t)p->mouth_size / 2);
      }
      else { p->eyes = EYE_HALF; }
      break;
    case MOVE_HEART:
      p->blush = true;
      p->eyes = EYE_HAPPY;
      p->mouth = MOUTH_CAT;
      p->heart = (uint8_t)clampi(prog(t, 300, 2300), 1, 255);
      if (t < 300U) { p->heart = 0; }
      break;
    default: /* MOVE_BREATHE: just breathing, a slow look up now and then */
      if ((seed & 2U) && (t > 1200U) && (t < 2000U)) { p->ly = -2; p->lx = (int8_t)((seed & 4U) ? 1 : -1); }
      break;
  }
  blink_eyes(f, now, p);
}

/* Beat phase 0..255 and beat counter for the dancing actions. */
static void beat_phase(const Frog *f, uint32_t now, uint8_t *phase, uint32_t *count)
{
  uint32_t beat = f->priv[P_BEAT];
  uint32_t t;
  if (beat < 150U) { beat = CFG_FROG_DEFAULT_BEAT_MS; }
  t = now - f->priv[P_BEAT_ANCHOR];
  *count = t / beat;
  *phase = (uint8_t)(((t % beat) * 256U) / beat);
}

static void pose_action(const Frog *f, uint32_t now, FrogPose *p)
{
  uint32_t t = now - f->action_start_ms;
  int32_t k;
  uint8_t ph;
  uint32_t n;

  switch (f->action)
  {
    case FROG_ACT_WAKE:
      /* pops up from below the screen edge, blinks, waves */
      k = art_ease_back(prog(t, 0, 320));
      p->dy = (int16_t)(((256 - k) * 60) / 256);
      p->sq = (int8_t)((t < 320U) ? -2 : ((t < 400U) ? 2 : 0));
      p->eyes = (t < 260U) ? EYE_CLOSED : ((t >= 330U) && (t < 400U) ? EYE_CLOSED : EYE_OPEN);
      if (t >= 360U) { p->arm[0] = ARM_WAVE; p->arm_phase[0] = (int8_t)(wave(t - 360U, 240U) / 16); p->mouth = MOUTH_GRIN; }
      break;

    case FROG_ACT_BOOP:
    {
      /* every boop starts with a squish, then one of several reactions */
      uint32_t v = f->priv[P_BOOP] & 0xFFU;
      if (t < 110U)       { p->sq = (int8_t)((prog(t, 0, 110) * 6) / 256); }
      else if (t < 260U)  { p->sq = (int8_t)(6 - (prog(t, 110, 260) * 9) / 256); }
      else if (t < 380U)  { p->sq = (int8_t)(-3 + (prog(t, 260, 380) * 3) / 256); }
      p->eyes = (t < 110U) ? EYE_SQUINT : EYE_HAPPY;
      p->mouth = MOUTH_GRIN;
      p->blush = true;
      switch (v)
      {
        case BOOP_BLEP:     /* wink and a tongue out */
          if (t >= 150U) { p->eyes = EYE_WINK; p->mouth = MOUTH_BLEP; }
          p->hx = (int8_t)((t > 200U) ? 1 : 0);
          break;
        case BOOP_WINK:     /* a wink with a sparkle and a little wave */
          if (t >= 150U) { p->eyes = EYE_WINK; p->mouth = MOUTH_CAT; p->twinkle = (uint8_t)clampi(prog(t, 150, 900), 1, 255); }
          if ((t > 250U) && (t < 850U)) { p->arm[1] = ARM_WAVE; p->arm_phase[1] = (int8_t)(wave(t, 220U) / 16); }
          break;
        case BOOP_DIZZY:    /* spinning eyes, wobbling, stars round the head */
          if (t >= 110U)
          {
            int32_t fade = 256 - prog(t, 300, 1000);
            p->eyes = (t < 850U) ? EYE_DIZZY : EYE_HAPPY;
            p->mouth = MOUTH_WAVY;
            p->blush = false;
            p->hx = (int8_t)((wave(t, 260U) * 3 / 127) * fade / 256);
            p->dx = (int16_t)((wave(t, 260U) * 2 / 127) * fade / 256);
            p->stars = (uint8_t)((t * 256U / 700U) | 1U);
            if (t >= 850U) { p->stars = 0; p->mouth = MOUTH_CAT; }
          }
          break;
        case BOOP_SHY:      /* hands on the cheeks, blushing, swaying */
          if (t >= 150U) { p->arm[0] = p->arm[1] = ARM_CHEEK; p->mouth = MOUTH_CAT; p->hx = (int8_t)(wave(t, 600U) / 60); }
          p->heart = (t >= 400U) ? (uint8_t)clampi(prog(t, 400, CFG_FROG_BOOP_MS), 1, 255) : 0U;
          break;
        case BOOP_HEARTS:   /* a happy hop and a little cloud of hearts */
          if ((t >= 200U) && (t < 520U)) { p->dy = (int16_t)(-(art_sin((uint8_t)(prog(t, 200, 520) / 2)) * 5) / 127); p->arm[0] = p->arm[1] = ARM_UP; }
          p->heart = (t >= 200U) ? (uint8_t)clampi(prog(t, 200, CFG_FROG_BOOP_MS), 1, 255) : 0U;
          p->hearts = 3;
          break;
        case BOOP_LAUGH:    /* a big belly laugh */
          if (t >= 150U)
          {
            p->eyes = EYE_SQUINT;
            p->mouth = MOUTH_YAWN; p->mouth_size = (uint8_t)(((t / 90U) & 1U) ? 2 : 3);
            p->sq = (int8_t)(p->sq + (((t / 90U) & 1U) ? 1 : 0));
            p->dy = (int16_t)(((t / 90U) & 1U) ? -1 : 0);
            p->arm[0] = p->arm[1] = ARM_HIP;
          }
          break;
        case BOOP_SURPRISE: /* oh! then a big grin */
          if (t < 500U)
          {
            p->eyes = EYE_WIDE; p->mouth = MOUTH_O; p->mouth_size = 1; p->blush = false;
            if ((t >= 110U) && (t < 400U)) { p->dy = (int16_t)(-(art_sin((uint8_t)(prog(t, 110, 400) / 2)) * 4) / 127); p->arm[0] = p->arm[1] = ARM_UP; }
          }
          break;
        default:            /* BOOP_GIGGLE: giggle shake and a heart */
          p->hx = (int8_t)((t > 250U) && (t < 750U) ? (wave(t, 160U) > 0 ? 1 : -1) : 0);
          p->heart = (t >= 150U) ? (uint8_t)clampi(prog(t, 150, CFG_FROG_BOOP_MS), 1, 255) : 0U;
          break;
      }
      break;
    }

    case FROG_ACT_GOODNIGHT:
      breathe(now, p, 3000U);
      if (t < 1000U)
      {
        k = prog(t, 0, 1000);
        p->mouth = MOUTH_YAWN; p->mouth_size = (uint8_t)((art_sin((uint8_t)(k / 2)) * 4) / 127);
        p->eyes = (p->mouth_size >= 2U) ? EYE_CLOSED : EYE_HALF;
        p->arm[0] = p->arm[1] = (p->mouth_size >= 2U) ? ARM_UP : ARM_REST;
        p->sq = (int8_t)(-(int8_t)p->mouth_size / 2);
      }
      else
      {
        p->eyes = EYE_CLOSED;
        p->mouth = MOUTH_SMILE;
        k = art_ease_in_out(prog(t, 1000, 1400));
        p->hy = (int8_t)(p->hy + (k * 3) / 256);
        p->sq = (int8_t)(p->sq + (k * 2) / 256);
        p->zzz = (uint8_t)clampi(prog(t, 1100, CFG_FROG_GOODNIGHT_MS), 1, 255);
      }
      break;

    case FROG_ACT_STARTLED:
      /* jumps, eyes wide, sweat drop; lands and blinks it off */
      p->eyes = EYE_WIDE;
      p->mouth = MOUTH_O; p->mouth_size = 1;
      p->sweat = (uint8_t)clampi(prog(t, 0, CFG_FROG_STARTLED_MS), 1, 255);
      if (t < 80U)       { p->sq = 3; }
      else if (t < 420U) { k = prog(t, 80, 420); p->dy = (int16_t)(-(art_sin((uint8_t)(k / 2)) * 6) / 127); p->sq = -3; p->arm[0] = p->arm[1] = ARM_UP; }
      else if (t < 520U) { p->sq = 3; }
      else               { p->eyes = ((t > 620U) && (t < 720U)) ? EYE_CLOSED : EYE_OPEN; p->mouth = MOUTH_SMILE; }
      break;

    case FROG_ACT_DANCE:
      beat_phase(f, now, &ph, &n);
      p->sq = (int8_t)((ph < 64U) ? 2 : ((ph < 160U) ? -1 : 0));
      p->dy = (int16_t)((ph < 64U) ? 0 : -((art_sin((uint8_t)(ph - 64U)) > 0) ? 2 : 0));
      p->hx = (int8_t)((n & 1U) ? 2 : -2);
      p->dx = (int16_t)((n & 1U) ? 1 : -1);
      p->eyes = (ph < 96U) ? EYE_HAPPY : EYE_OPEN;
      p->lx = (int8_t)((n & 1U) ? 2 : -2);
      p->mouth = MOUTH_GRIN;
      p->arm[(n & 1U)] = ARM_UP;
      p->notes = (uint8_t)(((n & 3U) * 64U + ph / 4U) | 1U);
      break;

    case FROG_ACT_BOW:
      if (t < 300U)       { k = art_ease_in_out(prog(t, 0, 300)); }
      else if (t < 900U)  { k = 256; }
      else if (t < 1200U) { k = 256 - art_ease_in_out(prog(t, 900, 1200)); }
      else                { k = 0; }
      p->hy = (int8_t)((k * 7) / 256);
      p->sq = (int8_t)((k * 2) / 256);
      p->eyes = (k > 100) ? EYE_CLOSED : EYE_HAPPY;
      p->arm[0] = (k > 100) ? ARM_HIP : ARM_REST;
      p->arm[1] = (t >= 1200U) ? ARM_WAVE : p->arm[0];
      p->arm_phase[1] = (int8_t)(wave(t, 260U) / 16);
      p->mouth = MOUTH_CAT;
      p->blush = (t > 300U);
      break;

    case FROG_ACT_SAD:
      breathe(now, p, 3600U);
      p->eyes = EYE_SAD;
      p->mouth = MOUTH_FROWN;
      p->hy = (int8_t)(p->hy + 2);
      p->ly = 1;
      p->tear = (uint8_t)(((t % 2800U) < 1400U) ? clampi(prog(t % 2800U, 0, 1400), 1, 255) : 0);
      if (((t % 4100U) > 3950U)) { p->eyes = EYE_CLOSED; }
      break;

    case FROG_ACT_SLEEPING:
      breathe(now, p, 4000U);
      p->eyes = EYE_CLOSED;
      p->mouth = MOUTH_SMILE;
      p->hy = (int8_t)(p->hy + 2);
      p->sq = (int8_t)(p->sq + 2);
      p->bubble = (uint8_t)((art_sin((uint8_t)((t % 4000U) * 256U / 4000U)) + 127) * 6 / 254);
      p->zzz = (uint8_t)clampi((int32_t)(((t % 3000U) * 255U) / 3000U), 1, 255);
      break;

    case FROG_ACT_TIRED:
      breathe(now, p, 3400U);
      p->eyes = ((t % 3000U) > 2750U) ? EYE_CLOSED : EYE_HALF;
      p->mouth = MOUTH_WAVY;
      p->hy = (int8_t)(p->hy + 2);
      p->sq = (int8_t)(p->sq + 2);
      p->sweat = (uint8_t)clampi(prog(t % 2600U, 0, 2600), 1, 255);
      break;

    case FROG_ACT_WALK:
      /* waddle: little bounce each step, rocking side to side */
      n = t / 220U;
      k = prog(t % 220U, 0, 220);
      p->dy = (int16_t)(-(art_sin((uint8_t)(k / 2)) * 2) / 127);
      p->hx = (int8_t)((n & 1U) ? 1 : -1);
      p->sq = (int8_t)((k < 40) ? 1 : 0);
      p->arm[0] = p->arm[1] = ARM_HOLD;
      p->mouth = MOUTH_CAT;
      p->lx = 2;
      blink_eyes(f, now, p);
      break;

    case FROG_ACT_CLAP:
      beat_phase(f, now, &ph, &n);
      p->arm[0] = p->arm[1] = ARM_CLAP;
      /* hands meet on the beat */
      p->arm_phase[0] = p->arm_phase[1] = (int8_t)((ph < 48U) ? 0 : ((ph < 128U) ? 8 : 8 - ((ph - 128U) / 16)));
      p->hx = (int8_t)((art_sin((uint8_t)((n & 1U) * 128U + ph / 2)) * 2) / 127);
      p->dx = p->hx;
      p->sq = (int8_t)((ph < 40U) ? 1 : 0);
      p->eyes = (ph < 48U) ? EYE_HAPPY : EYE_OPEN;
      p->mouth = MOUTH_GRIN;
      p->blush = true;
      break;

    case FROG_ACT_BLOW:
      if (t < 700U)
      {
        k = prog(t, 0, 700);
        p->puff = (k > 100);
        p->sq = (int8_t)(-(k * 2) / 256);
        p->eyes = EYE_OPEN; p->ly = -1;
        p->mouth = MOUTH_SMILE;
      }
      else if (t < 1300U)
      {
        p->eyes = EYE_SQUINT;
        p->mouth = MOUTH_O; p->mouth_size = 1;
        p->sq = 1;
        p->hy = -1;
      }
      else { p->eyes = EYE_HAPPY; p->mouth = MOUTH_GRIN; p->blush = true; }
      break;

    case FROG_ACT_HUG:
      breathe(now, p, 2000U);
      p->arm[0] = p->arm[1] = ARM_HUG;
      p->eyes = EYE_HAPPY;
      p->mouth = MOUTH_CAT;
      p->blush = true;
      p->hx = (int8_t)(wave(t, 1600U) / 64);
      break;

    case FROG_ACT_EARS:
      p->arm[0] = p->arm[1] = ARM_EARS;
      p->eyes = EYE_SQUINT;
      p->mouth = MOUTH_WAVY;
      p->sq = (int8_t)(((t / 90U) & 1U) ? 1 : 0);   /* trembling */
      p->dx = (int16_t)(((t / 90U) & 1U) ? 1 : 0);
      break;

    case FROG_ACT_SPARKLER:
      beat_phase(f, now, &ph, &n);
      p->arm[0] = ARM_UP;
      p->arm_phase[0] = (int8_t)(art_sin((uint8_t)(n * 128U + ph / 2)) / 16);
      p->arm[1] = ARM_HIP;
      p->sparkler = true;
      p->sparkle_seed = now / 66U;
      p->hx = (int8_t)(p->arm_phase[0] / 4);
      p->sq = (int8_t)((ph < 48U) ? 1 : 0);
      p->eyes = ((n & 3U) == 3U) ? EYE_HAPPY : EYE_OPEN;
      p->lx = -2; p->ly = -2;
      p->mouth = MOUTH_GRIN;
      break;

    case FROG_ACT_WAVE:
      breathe(now, p, 2400U);
      p->arm[0] = ARM_WAVE;
      p->arm_phase[0] = (int8_t)(wave(t, 300U) / 16);
      p->mouth = MOUTH_GRIN;
      p->eyes = EYE_OPEN;
      p->blush = true;
      blink_eyes(f, now, p);
      break;

    case FROG_ACT_LOOKUP:
      breathe(now, p, 2600U);
      p->eyes = EYE_OPEN;
      p->ly = -3;
      p->lx = (int8_t)(wave(t, 3000U) / 60);
      p->hy = -1;
      p->mouth = MOUTH_O; p->mouth_size = 0;
      p->blush = true;
      if ((t % 3700U) > 3570U) { p->eyes = EYE_CLOSED; }
      break;

    default:
      pose_idle(f, now, p);
      break;
  }
}

static void frog_pose(const Frog *f, uint32_t now, FrogPose *p)
{
  memset(p, 0, sizeof(*p));
  pose_action(f, now, p);
}

/* ------------------------------------------------------------ pen */
typedef struct
{
  Canvas *c;
  int16_t ax, ay;    /* screen position of local (0, 0) */
  int16_t num, den;
} Pen;

static int16_t div_round(int32_t v, int32_t d)
{
  return (int16_t)((v >= 0) ? ((v + d / 2) / d) : -((-v + d / 2) / d));
}
static int16_t PX(const Pen *p, int16_t lx) { return (int16_t)(p->ax + div_round((int32_t)lx * p->num, p->den)); }
static int16_t PY(const Pen *p, int16_t ly) { return (int16_t)(p->ay + div_round((int32_t)ly * p->num, p->den)); }
static int16_t PR(const Pen *p, int16_t r)
{
  int16_t v;
  if (r <= 0) { return r; }
  v = div_round((int32_t)r * p->num, p->den);
  return (v < 1) ? 1 : v;
}

static void pe_ellipse(const Pen *p, int16_t x, int16_t y, int16_t rx, int16_t ry, Ink ink)
{
  art_fill_ellipse(p->c, PX(p, x), PY(p, y), PR(p, rx), PR(p, ry), ink);
}
static void pe_ring(const Pen *p, int16_t x, int16_t y, int16_t rx, int16_t ry, Ink ink)
{
  art_ring_ellipse(p->c, PX(p, x), PY(p, y), PR(p, rx), PR(p, ry), 1, ink);
}
static void pe_line(const Pen *p, int16_t x0, int16_t y0, int16_t x1, int16_t y1, Ink ink)
{
  art_line(p->c, PX(p, x0), PY(p, y0), PX(p, x1), PY(p, y1), ink);
}
static void pe_capsule(const Pen *p, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t r, Ink ink)
{
  art_capsule(p->c, PX(p, x0), PY(p, y0), PX(p, x1), PY(p, y1), (r > 0) ? PR(p, r) : 0, ink);
}
static void pe_curve(const Pen *p, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, Ink ink)
{
  art_curve(p->c, PX(p, x0), PY(p, y0), PX(p, x1), PY(p, y1), PX(p, x2), PY(p, y2), ink);
}
static void pe_px(const Pen *p, int16_t x, int16_t y, Ink ink) { art_px(p->c, PX(p, x), PY(p, y), ink); }

/* A white blob with a black outline (outline is drawn first, 1 px out). */
static void pe_blob(const Pen *p, int16_t x, int16_t y, int16_t rx, int16_t ry)
{
  art_fill_ellipse(p->c, PX(p, x), PY(p, y), (int16_t)(PR(p, rx) + 1), (int16_t)(PR(p, ry) + 1), INK_BLACK);
  pe_ellipse(p, x, y, rx, ry, INK_WHITE);
}

/* ------------------------------------------------------------ geometry
 * Full size, local units. The frog is about 64 wide and 50 tall. */
#define BODY_Y   (-14)
#define BODY_RX  29
#define BODY_RY  14
#define HEAD_Y   (-27)
#define HEAD_RX  26
#define HEAD_RY  14
#define EYE_X    13
#define EYE_Y    (-38)
#define EYE_R    10

typedef struct
{
  int16_t bx, by, brx, bry;    /* body */
  int16_t hx, hy, hrx, hry;    /* head */
  int16_t ex, ey;              /* eye centre offset (x is +-) */
  int16_t mouth_y;
  int16_t shoulder_y;
} Frame;

static void frame_of(const FrogPose *p, Frame *fr)
{
  int16_t sq = p->sq;
  fr->bx = p->dx; fr->by = (int16_t)(BODY_Y + p->dy + sq / 2 + ((sq < 0) ? sq / 2 : 0));
  fr->brx = (int16_t)(BODY_RX + sq + (p->puff ? 1 : 0));
  fr->bry = (int16_t)(BODY_RY - sq / 2);
  fr->hx = (int16_t)(p->dx + p->hx);
  fr->hy = (int16_t)(HEAD_Y + p->dy + p->hy + sq);
  fr->hrx = (int16_t)(HEAD_RX + sq / 2 + (p->puff ? 3 : 0));
  fr->hry = (int16_t)(HEAD_RY - sq / 2);
  fr->ex = EYE_X;
  fr->ey = (int16_t)(fr->hy + (EYE_Y - HEAD_Y) + ((sq > 0) ? sq / 2 : 0));
  fr->mouth_y = (int16_t)(fr->hy + 4);
  fr->shoulder_y = (int16_t)(fr->by - 4);
}

/* Covers the top of an eye with skin down to a lid line running from
 * (cx - r, y_left) to (cx + r, y_right), then draws the lid edge. */
static void eyelid(const Pen *pn, int16_t cx, int16_t cy, int16_t r, int16_t y_left, int16_t y_right)
{
  int16_t scx = PX(pn, cx), scy = PY(pn, cy), sr = PR(pn, r);
  int16_t yl = PY(pn, y_left), yr = PY(pn, y_right);
  int16_t x, y;
  for (x = (int16_t)(scx - sr); x <= scx + sr; x++)
  {
    int16_t ylid = (int16_t)(yl + ((int32_t)(yr - yl) * (x - (scx - sr))) / ((sr > 0) ? 2 * sr : 1));
    int16_t hw = art_ellipse_hw(sr, sr, 0);
    for (y = (int16_t)(scy - sr); y < ylid; y++)
    {
      int16_t w = art_ellipse_hw(sr, sr, (int16_t)(y - scy));
      (void)hw;
      if ((w >= 0) && (x >= scx - w) && (x <= scx + w)) { art_px(pn->c, x, y, INK_WHITE); }
    }
    if ((x > scx - sr) && (x < scx + sr)) { art_px(pn->c, x, ylid, INK_BLACK); }
    if ((x > scx - sr + 1) && (x < scx + sr - 1)) { art_px(pn->c, x, (int16_t)(ylid - 1), INK_BLACK); }
  }
}

/* ------------------------------------------------------------ parts */
static void draw_eye(const Pen *pn, const FrogPose *p, int16_t cx, int16_t cy, int8_t side)
{
  int16_t px = (int16_t)(cx + p->lx), py = (int16_t)(cy + 1 + p->ly);
  switch (p->eyes)
  {
    case EYE_CLOSED:   /* sleepy curve, lashes at the outer end */
      pe_curve(pn, (int16_t)(cx - 6), (int16_t)(cy + 1), cx, (int16_t)(cy + 6), (int16_t)(cx + 6), (int16_t)(cy + 1), INK_BLACK);
      pe_curve(pn, (int16_t)(cx - 6), (int16_t)(cy + 2), cx, (int16_t)(cy + 7), (int16_t)(cx + 6), (int16_t)(cy + 2), INK_BLACK);
      pe_line(pn, (int16_t)(cx + 7 * side), (int16_t)(cy + 1), (int16_t)(cx + 9 * side), (int16_t)(cy - 1), INK_BLACK);
      break;
    case EYE_WINK:     /* one eye open, the other a happy ^ */
      if (side > 0) { FrogPose q = *p; q.eyes = EYE_HAPPY; draw_eye(pn, &q, cx, cy, side); }
      else { FrogPose q = *p; q.eyes = EYE_OPEN; draw_eye(pn, &q, cx, cy, side); }
      break;
    case EYE_DIZZY:    /* swirly eyes */
      pe_ring(pn, cx, (int16_t)(cy + 1), 8, 8, INK_BLACK);
      pe_ring(pn, cx, (int16_t)(cy + 1), 5, 5, INK_BLACK);
      pe_ellipse(pn, (int16_t)(cx + side), (int16_t)(cy + 1), 1, 1, INK_BLACK);
      pe_line(pn, (int16_t)(cx + 5), (int16_t)(cy + 1), (int16_t)(cx + 8), (int16_t)(cy + 1), INK_WHITE);
      break;
    case EYE_HAPPY:    /* ^ ^ */
      pe_curve(pn, (int16_t)(cx - 6), (int16_t)(cy + 4), cx, (int16_t)(cy - 5), (int16_t)(cx + 6), (int16_t)(cy + 4), INK_BLACK);
      pe_curve(pn, (int16_t)(cx - 6), (int16_t)(cy + 5), cx, (int16_t)(cy - 4), (int16_t)(cx + 6), (int16_t)(cy + 5), INK_BLACK);
      break;
    case EYE_SQUINT:   /* > < */
      pe_line(pn, (int16_t)(cx - 5 * side), (int16_t)(cy - 4), (int16_t)(cx + 4 * side), (int16_t)(cy + 1), INK_BLACK);
      pe_line(pn, (int16_t)(cx + 4 * side), (int16_t)(cy + 1), (int16_t)(cx - 5 * side), (int16_t)(cy + 5), INK_BLACK);
      pe_line(pn, (int16_t)(cx - 5 * side), (int16_t)(cy - 3), (int16_t)(cx + 3 * side), (int16_t)(cy + 1), INK_BLACK);
      pe_line(pn, (int16_t)(cx + 3 * side), (int16_t)(cy + 1), (int16_t)(cx - 5 * side), (int16_t)(cy + 4), INK_BLACK);
      break;
    default:
    {
      int16_t er = (p->eyes == EYE_WIDE) ? 9 : 8;
      int16_t pr = (p->eyes == EYE_WIDE) ? 3 : 5;
      int16_t ecy = (int16_t)(cy + 1);
      pe_ring(pn, cx, ecy, er, er, INK_BLACK);
      if (p->eyes == EYE_WIDE) { px = cx; py = ecy; }
      if (p->eyes == EYE_SAD) { py = (int16_t)(py + 1); }
      pe_ellipse(pn, px, py, pr, (int16_t)(pr + 1), INK_BLACK);
      /* the shine: a big dot up-left and a tiny one down-right */
      if (pr >= 5)
      {
        pe_ellipse(pn, (int16_t)(px - 2), (int16_t)(py - 2), 2, 2, INK_WHITE);
        pe_px(pn, (int16_t)(px + 2), (int16_t)(py + 3), INK_WHITE);
        if (p->eyes == EYE_SAD) { pe_px(pn, (int16_t)(px + 3), (int16_t)(py + 2), INK_WHITE); pe_px(pn, (int16_t)(px - 3), (int16_t)(py + 3), INK_WHITE); }
      }
      else { pe_px(pn, (int16_t)(px - 1), (int16_t)(py - 1), INK_WHITE); }
      if (p->eyes == EYE_SAD)
      {
        /* worried lid: low at the outside, high towards the middle */
        eyelid(pn, cx, ecy, (int16_t)(er + 1), (int16_t)(cy - 1 - 3 * side), (int16_t)(cy - 1 + 3 * side));
      }
      else if (p->eyes == EYE_HALF)
      {
        eyelid(pn, cx, ecy, (int16_t)(er + 1), (int16_t)(cy + 1), (int16_t)(cy + 1));
      }
      break;
    }
  }
}

static void draw_mouth(const Pen *pn, const FrogPose *p, const Frame *fr)
{
  int16_t x = fr->hx, y = fr->mouth_y;
  switch (p->mouth)
  {
    case MOUTH_CAT:     /* :3 */
      pe_curve(pn, (int16_t)(x - 7), (int16_t)(y - 1), (int16_t)(x - 4), (int16_t)(y + 4), x, (int16_t)(y - 0), INK_BLACK);
      pe_curve(pn, x, (int16_t)(y - 0), (int16_t)(x + 4), (int16_t)(y + 4), (int16_t)(x + 7), (int16_t)(y - 1), INK_BLACK);
      break;
    case MOUTH_GRIN:    /* open happy smile with a little tongue */
      pe_ellipse(pn, x, (int16_t)(y + 1), 6, 5, INK_BLACK);
      pe_ellipse(pn, x, (int16_t)(y - 4), 8, 4, INK_WHITE);
      pe_line(pn, (int16_t)(x - 7), (int16_t)(y + 0), (int16_t)(x + 7), (int16_t)(y + 0), INK_BLACK);
      pe_ellipse(pn, (int16_t)(x + 1), (int16_t)(y + 4), 3, 1, INK_WHITE);
      break;
    case MOUTH_YAWN:
    {
      int16_t s = p->mouth_size;
      pe_ellipse(pn, x, (int16_t)(y + 1 + s / 2), (int16_t)(3 + s), (int16_t)(1 + s + s / 2), INK_BLACK);
      if (s >= 2) { pe_ellipse(pn, x, (int16_t)(y + 2 + s), (int16_t)(1 + s / 2), 1, INK_WHITE); }
      break;
    }
    case MOUTH_O:
      pe_ellipse(pn, x, (int16_t)(y + 2), (int16_t)(2 + p->mouth_size), (int16_t)(2 + p->mouth_size), INK_BLACK);
      break;
    case MOUTH_FROWN:
      pe_curve(pn, (int16_t)(x - 6), (int16_t)(y + 4), x, (int16_t)(y - 1), (int16_t)(x + 6), (int16_t)(y + 4), INK_BLACK);
      break;
    case MOUTH_WAVY:
      pe_line(pn, (int16_t)(x - 6), (int16_t)(y + 2), (int16_t)(x - 3), (int16_t)(y + 0), INK_BLACK);
      pe_line(pn, (int16_t)(x - 3), (int16_t)(y + 0), (int16_t)(x + 0), (int16_t)(y + 2), INK_BLACK);
      pe_line(pn, (int16_t)(x + 0), (int16_t)(y + 2), (int16_t)(x + 3), (int16_t)(y + 0), INK_BLACK);
      pe_line(pn, (int16_t)(x + 3), (int16_t)(y + 0), (int16_t)(x + 6), (int16_t)(y + 2), INK_BLACK);
      break;
    case MOUTH_CHEW:
      if (p->mouth_size) { pe_curve(pn, (int16_t)(x - 5), (int16_t)(y + 1), x, (int16_t)(y + 4), (int16_t)(x + 5), (int16_t)(y + 1), INK_BLACK); }
      else { pe_line(pn, (int16_t)(x - 4), (int16_t)(y + 2), (int16_t)(x + 4), (int16_t)(y + 2), INK_BLACK); }
      pe_ellipse(pn, (int16_t)(x + 9), (int16_t)(y + 1), 3, 2, INK_WHITE);   /* full cheek */
      pe_ring(pn, (int16_t)(x + 9), (int16_t)(y + 1), 3, 2, INK_BLACK);
      break;
    case MOUTH_BLEP:    /* small smile with the tongue poking out */
      pe_curve(pn, (int16_t)(x - 6), (int16_t)(y - 1), x, (int16_t)(y + 4), (int16_t)(x + 6), (int16_t)(y - 1), INK_BLACK);
      pe_ellipse(pn, (int16_t)(x + 2), (int16_t)(y + 4), 3, 3, INK_BLACK);
      pe_ellipse(pn, (int16_t)(x + 2), (int16_t)(y + 4), 2, 2, INK_WHITE);
      pe_line(pn, (int16_t)(x + 2), (int16_t)(y + 3), (int16_t)(x + 2), (int16_t)(y + 5), INK_BLACK);
      pe_line(pn, (int16_t)(x - 1), (int16_t)(y + 2), (int16_t)(x + 5), (int16_t)(y + 2), INK_BLACK);
      break;
    default:            /* a wide gentle smile */
      pe_curve(pn, (int16_t)(x - 8), (int16_t)(y - 1), x, (int16_t)(y + 6), (int16_t)(x + 8), (int16_t)(y - 1), INK_BLACK);
      break;
  }
  if (p->puff)
  {
    pe_ellipse(pn, x, (int16_t)(y + 2), 1, 1, INK_BLACK);
  }
}

/* Hand position for an arm pose; side +1 = screen right. */
static void hand_of(const FrogPose *p, const Frame *fr, uint8_t i, int16_t *hx, int16_t *hy)
{
  int16_t side = (i == 0U) ? -1 : 1;
  int16_t ph = p->arm_phase[i];
  switch (p->arm[i])
  {
    case ARM_UP:   *hx = (int16_t)(fr->bx + side * 31 + ph / 2); *hy = (int16_t)(fr->hy - 15 + ((ph < 0) ? -ph : ph) / 4); break;
    case ARM_WAVE: *hx = (int16_t)(fr->bx + side * 32 + ph); *hy = (int16_t)(fr->hy - 10 + ((ph < 0) ? -ph : ph) / 3); break;
    case ARM_CLAP: *hx = (int16_t)(fr->hx + side * (4 + ph)); *hy = (int16_t)(fr->hy - 24); break;
    case ARM_EARS: *hx = (int16_t)(fr->hx + side * 25); *hy = (int16_t)(fr->ey + 2); break;
    case ARM_CHEEK: *hx = (int16_t)(fr->hx + side * 18); *hy = (int16_t)(fr->hy + 4); break;
    case ARM_HUG:  *hx = (int16_t)(fr->bx + side * (36 + ph)); *hy = (int16_t)(fr->hy - 12); break;
    case ARM_HOLD: *hx = (int16_t)(fr->hx + side * 27); *hy = (int16_t)(fr->hy - 22); break;
    case ARM_HIP:  *hx = (int16_t)(fr->bx + side * 30); *hy = (int16_t)(fr->by + 1); break;
    default:       *hx = (int16_t)(fr->bx + side * 11); *hy = (int16_t)(p->dy - 3); break;
  }
}

static void draw_arm(const Pen *pn, const FrogPose *p, const Frame *fr, uint8_t i)
{
  int16_t side = (i == 0U) ? -1 : 1;
  int16_t sx = (int16_t)(fr->bx + side * 23), sy = fr->shoulder_y;
  int16_t hx, hy;
  hand_of(p, fr, i, &hx, &hy);
  if (p->arm[i] == ARM_REST)
  {
    /* front feet resting on the ground, with three toe lines */
    pe_blob(pn, hx, hy, 6, 3);
    pe_line(pn, (int16_t)(hx - 2), (int16_t)(hy + 1), (int16_t)(hx - 2), (int16_t)(hy + 3), INK_BLACK);
    pe_line(pn, (int16_t)(hx + 2), (int16_t)(hy + 1), (int16_t)(hx + 2), (int16_t)(hy + 3), INK_BLACK);
    return;
  }
  /* arm: black outline capsule, then white */
  pe_capsule(pn, sx, sy, hx, hy, 4, INK_BLACK);
  pe_capsule(pn, sx, sy, hx, hy, 3, INK_WHITE);
  pe_blob(pn, hx, hy, 4, 4);
  /* finger gaps towards the outside */
  pe_px(pn, (int16_t)(hx + side * 2), (int16_t)(hy - 2), INK_BLACK);
  pe_px(pn, (int16_t)(hx + side * 3), (int16_t)(hy), INK_BLACK);
}

static void draw_hat(const Pen *pn, const Frame *fr)
{
  /* party hat perched on one eye, tilted outwards, diagonal stripes, pompom */
  const int16_t H = 11, W = 7, TILT = -3;
  int16_t bx = (int16_t)(fr->hx - fr->ex - 1), by = (int16_t)(fr->ey - 3);
  int16_t y;
  for (y = -1; y <= H; y++)
  {
    int16_t w = (int16_t)(((H - y) * W) / H);
    int16_t xc = (int16_t)(bx + (TILT * y) / H);
    pe_line(pn, (int16_t)(xc - w - 1), (int16_t)(by - y), (int16_t)(xc + w + 1), (int16_t)(by - y), INK_BLACK);
  }
  for (y = 0; y < H; y++)
  {
    int16_t w = (int16_t)(((H - y) * W) / H - 1);
    int16_t xc = (int16_t)(bx + (TILT * y) / H);
    bool stripe = (y == 3) || (y == 4) || (y == 7);
    if (w >= 0) { pe_line(pn, (int16_t)(xc - w), (int16_t)(by - y), (int16_t)(xc + w), (int16_t)(by - y), stripe ? INK_BLACK : INK_WHITE); }
  }
  pe_px(pn, (int16_t)(bx - 3), (int16_t)(by - 2), INK_BLACK);
  pe_px(pn, (int16_t)(bx + 3), (int16_t)(by - 1), INK_BLACK);
  /* pompom */
  pe_ellipse(pn, (int16_t)(bx + TILT), (int16_t)(by - H - 1), 2, 2, INK_WHITE);
}

static void draw_headphones_band(const Pen *pn, const Frame *fr)
{
  /* drawn behind the frog: an arc that shows above the eyes */
  int16_t x = fr->hx, y = fr->hy, i;
  for (i = 0; i <= 2; i++)
  {
    pe_curve(pn, (int16_t)(x - 26 - i), (int16_t)(y - 1), x, (int16_t)(y - 52 - 2 * i), (int16_t)(x + 26 + i), (int16_t)(y - 1), INK_WHITE);
  }
}

static void draw_headphones_cups(const Pen *pn, const Frame *fr)
{
  int16_t i;
  for (i = -1; i <= 1; i += 2)
  {
    int16_t cx = (int16_t)(fr->hx + i * 26), cy = (int16_t)(fr->hy - 1);
    pe_blob(pn, cx, cy, 4, 7);
    pe_ellipse(pn, cx, cy, 2, 4, INK_DARK50);
  }
}

/* ------------------------------------------------------------ effects */
static void draw_effects(const Pen *pn, const FrogPose *p, const Frame *fr)
{
  if (p->heart)
  {
    int16_t k = p->heart;
    int16_t x = (int16_t)(fr->hx + 33 + art_sin((uint8_t)(k * 2)) / 40);
    int16_t y = (int16_t)(fr->hy - 4 - (k * 16) / 255);
    int16_t s = (int16_t)((k < 40) ? 1 : ((k < 200) ? 2 : 1));
    art_heart(pn->c, PX(pn, x), PY(pn, y), PR(pn, s), INK_WHITE);
    if (p->hearts >= 2U)
    {
      int16_t k2 = (int16_t)(k - 50);
      if (k2 > 0) { art_heart(pn->c, PX(pn, (int16_t)(fr->hx - 34 - art_sin((uint8_t)(k2 * 2)) / 40)), PY(pn, (int16_t)(fr->hy - 2 - (k2 * 14) / 255)), PR(pn, (k2 < 150) ? 2 : 1), INK_WHITE); }
    }
    if (p->hearts >= 3U)
    {
      int16_t k3 = (int16_t)(k - 100);
      if (k3 > 0) { art_heart(pn->c, PX(pn, (int16_t)(fr->hx + 40)), PY(pn, (int16_t)(fr->hy + 6 - (k3 * 14) / 255)), PR(pn, 1), INK_WHITE); }
    }
  }
  if (p->stars)
  {
    int16_t i;
    for (i = 0; i < 3; i++)
    {
      uint8_t a = (uint8_t)(p->stars + i * 85);
      int16_t x = (int16_t)(fr->hx + (art_sin(a) * 22) / 127);
      int16_t y = (int16_t)(fr->ey - 12 + (art_sin((uint8_t)(a + 64U)) * 3) / 127);
      art_star(pn->c, PX(pn, x), PY(pn, y), 1, INK_WHITE);
    }
  }
  if (p->twinkle)
  {
    int16_t sz = (int16_t)((p->twinkle < 128U) ? 2 : 1);
    art_star(pn->c, PX(pn, (int16_t)(fr->hx + fr->ex + 13)), PY(pn, (int16_t)(fr->ey - 6)), PR(pn, sz), INK_WHITE);
  }
  if (p->zzz)
  {
    /* three z's of growing size drifting up and right */
    int16_t i;
    for (i = 0; i < 3; i++)
    {
      int16_t k = (int16_t)(p->zzz - i * 70);
      int16_t s, x, y;
      if (k <= 0) { continue; }
      s = (int16_t)(2 + i);
      x = (int16_t)(fr->hx + 20 + i * 6 + art_sin((uint8_t)(k * 3)) / 64);
      y = (int16_t)(fr->hy - 8 - i * 6 - (k * 6) / 255);
      pe_line(pn, (int16_t)(x - s), (int16_t)(y - s), (int16_t)(x + s), (int16_t)(y - s), INK_WHITE);
      pe_line(pn, (int16_t)(x + s), (int16_t)(y - s), (int16_t)(x - s), (int16_t)(y + s), INK_WHITE);
      pe_line(pn, (int16_t)(x - s), (int16_t)(y + s), (int16_t)(x + s), (int16_t)(y + s), INK_WHITE);
    }
  }
  if (p->sweat)
  {
    int16_t x = (int16_t)(fr->hx - 25), y = (int16_t)(fr->hy - 12 + (p->sweat * 6) / 255);
    pe_ellipse(pn, x, y, 2, 3, INK_WHITE);
    pe_line(pn, x, (int16_t)(y - 6), x, (int16_t)(y - 3), INK_WHITE);
    pe_px(pn, (int16_t)(x - 1), (int16_t)(y - 3), INK_WHITE);
  }
  if (p->tear)
  {
    int16_t x = (int16_t)(fr->hx - fr->ex - 5), y = (int16_t)(fr->ey + 7 + (p->tear * 14) / 255);
    pe_ellipse(pn, x, y, 1, 2, INK_BLACK);
    pe_px(pn, x, (int16_t)(y - 3), INK_BLACK);
  }
  if (p->bubble)
  {
    int16_t r = p->bubble;
    int16_t x = (int16_t)(fr->hx + 6 + r), y = (int16_t)(fr->mouth_y - 1);
    pe_ellipse(pn, x, y, r, r, INK_WHITE);
    pe_ring(pn, x, y, r, r, INK_BLACK);
    pe_px(pn, (int16_t)(x - r / 2), (int16_t)(y - r / 2), INK_BLACK);
  }
  if (p->notes)
  {
    int16_t i;
    for (i = 0; i < 2; i++)
    {
      int16_t k = (int16_t)((p->notes + i * 128) & 255);
      int16_t side = i ? 1 : -1;
      int16_t x = (int16_t)(fr->hx + side * (34 + (k * 6) / 255));
      int16_t y = (int16_t)(fr->hy + 6 - (k * 18) / 255);
      pe_ellipse(pn, x, y, 2, 2, INK_WHITE);
      pe_line(pn, (int16_t)(x + 2), y, (int16_t)(x + 2), (int16_t)(y - 7), INK_WHITE);
      pe_line(pn, (int16_t)(x + 2), (int16_t)(y - 7), (int16_t)(x + 5), (int16_t)(y - 5), INK_WHITE);
    }
  }
  if (p->fly)
  {
    int16_t x = p->fly_x, y = p->fly_y;
    if (p->tongue >= 250U) { /* caught */ }
    else
    {
      pe_ellipse(pn, x, y, 1, 1, INK_WHITE);
      if ((p->fly_x + p->fly_y) & 1) { pe_px(pn, (int16_t)(x - 2), (int16_t)(y - 2), INK_WHITE); pe_px(pn, (int16_t)(x + 2), (int16_t)(y - 2), INK_WHITE); }
      else { pe_px(pn, (int16_t)(x - 2), (int16_t)(y - 1), INK_WHITE); pe_px(pn, (int16_t)(x + 2), (int16_t)(y - 1), INK_WHITE); }
    }
  }
  if (p->tongue)
  {
    int16_t mx = fr->hx, my = (int16_t)(fr->mouth_y + 2);
    int16_t tx = (int16_t)(mx + ((int32_t)(p->fly_x - mx) * p->tongue) / 255);
    int16_t ty = (int16_t)(my + ((int32_t)(p->fly_y - my) * p->tongue) / 255);
    pe_capsule(pn, mx, my, tx, ty, 1, INK_WHITE);
    pe_ellipse(pn, tx, ty, 2, 2, INK_WHITE);
  }
  if (p->sparkler)
  {
    int16_t hx, hy, sx, sy, i;
    hand_of(p, fr, 0, &hx, &hy);
    sx = (int16_t)(hx - 3); sy = (int16_t)(hy - 11);
    pe_line(pn, hx, (int16_t)(hy - 2), sx, sy, INK_WHITE);
    for (i = 0; i < 10; i++)
    {
      uint32_t h = art_hash(p->sparkle_seed * 31U + (uint32_t)i);
      int16_t len = (int16_t)(3 + (h & 7U));
      uint8_t ang = (uint8_t)(h >> 8);
      int16_t ex = (int16_t)(sx + (art_sin(ang) * len) / 127);
      int16_t ey = (int16_t)(sy + (art_sin((uint8_t)(ang + 64U)) * len) / 127);
      if (h & 0x10000U) { pe_line(pn, sx, sy, ex, ey, INK_WHITE); }
      else { pe_px(pn, ex, ey, INK_WHITE); }
    }
  }
}

/* ------------------------------------------------------------ drawing */
static void draw_pose(const Frog *f, const FrogPose *p, Canvas *c, int16_t cx, int16_t base_y, uint8_t num, uint8_t den)
{
  Pen pn;
  Frame fr;
  int8_t i;
  pn.c = c; pn.ax = cx; pn.ay = base_y; pn.num = num; pn.den = (den == 0U) ? 1 : den;
  frame_of(p, &fr);


  if (f->outfit & FROG_HEADPHONES) { draw_headphones_band(&pn, &fr); }
  /* back legs: big round thighs at the sides */
  for (i = -1; i <= 1; i += 2)
  {
    pe_blob(&pn, (int16_t)(fr.bx + i * 23), (int16_t)(p->dy - 6), 10, 6);
  }
  /* silhouette outline (black, 1 px out) for body, head and eye bumps */
  art_fill_ellipse(c, PX(&pn, fr.bx), PY(&pn, fr.by), (int16_t)(PR(&pn, fr.brx) + 1), (int16_t)(PR(&pn, fr.bry) + 1), INK_BLACK);
  art_fill_ellipse(c, PX(&pn, fr.hx), PY(&pn, fr.hy), (int16_t)(PR(&pn, fr.hrx) + 1), (int16_t)(PR(&pn, fr.hry) + 1), INK_BLACK);
  for (i = -1; i <= 1; i += 2)
  {
    art_fill_ellipse(c, PX(&pn, (int16_t)(fr.hx + i * fr.ex)), PY(&pn, fr.ey), (int16_t)(PR(&pn, EYE_R) + 1), (int16_t)(PR(&pn, EYE_R) + 1), INK_BLACK);
  }
  pe_ellipse(&pn, fr.bx, fr.by, fr.brx, fr.bry, INK_WHITE);
  pe_ellipse(&pn, fr.hx, fr.hy, fr.hrx, fr.hry, INK_WHITE);
  for (i = -1; i <= 1; i += 2) { pe_ellipse(&pn, (int16_t)(fr.hx + i * fr.ex), fr.ey, EYE_R, EYE_R, INK_WHITE); }

  for (i = -1; i <= 1; i += 2) { draw_eye(&pn, p, (int16_t)(fr.hx + i * fr.ex), fr.ey, i); }
  /* nostrils */
  pe_px(&pn, (int16_t)(fr.hx - 3), (int16_t)(fr.hy - 3), INK_BLACK);
  pe_px(&pn, (int16_t)(fr.hx + 3), (int16_t)(fr.hy - 3), INK_BLACK);
  draw_mouth(&pn, p, &fr);
  if (p->blush || p->puff)
  {
    for (i = -1; i <= 1; i += 2)
    {
      int16_t bx = (int16_t)(fr.hx + i * 17), by = (int16_t)(fr.hy + 3);
      pe_line(&pn, (int16_t)(bx - 3), (int16_t)(by + 1), (int16_t)(bx - 1), (int16_t)(by - 1), INK_BLACK);
      pe_line(&pn, (int16_t)(bx + 0), (int16_t)(by + 1), (int16_t)(bx + 2), (int16_t)(by - 1), INK_BLACK);
      pe_line(&pn, (int16_t)(bx + 3), (int16_t)(by + 1), (int16_t)(bx + 5), (int16_t)(by - 1), INK_BLACK);
    }
  }
  if (f->outfit & FROG_HEADPHONES) { draw_headphones_cups(&pn, &fr); }
  draw_arm(&pn, p, &fr, 0);
  draw_arm(&pn, p, &fr, 1);
  if (f->outfit & FROG_HAT) { draw_hat(&pn, &fr); }
  draw_effects(&pn, p, &fr);
}

/* ------------------------------------------------------------ API */
static void pick_move(Frog *f, uint32_t now)
{
  uint32_t last = f->priv[P_MOVE] & 0xFFU;
  uint32_t mv;
  do
  {
    uint32_t r = rng_below(&f->rng, 100U);
    if (r < 5U)       { mv = MOVE_YAWN; }
    else if (r < 10U) { mv = MOVE_HEART; }
    else if (r < 14U) { mv = MOVE_NAP; }
    else              { mv = rng_below(&f->rng, MOVE_YAWN); }
  } while (mv == last);
  f->priv[P_MOVE] = mv | (last << 8);
  f->priv[P_MOVE_START] = now;
  f->priv[P_MOVE_SEED] = rng_next(&f->rng);
}

static void schedule_blink(Frog *f, uint32_t now)
{
  f->priv[P_BLINK_AT] = now + 2200U + rng_below(&f->rng, 3000U);
}

void frog_init(Frog *f, uint32_t seed)
{
  memset(f, 0, sizeof(*f));
  f->rng = (seed != 0U) ? seed : 0x5EEDF0C5UL;
  f->y = CFG_STATUSBAR_H;
  f->priv[P_MOVE] = MOVE_BREATHE | (MOVE_BREATHE << 8);
  f->priv[P_BEAT] = CFG_FROG_DEFAULT_BEAT_MS;
  f->priv[P_BOOP] = 0xFFU;
  schedule_blink(f, 0U);
}

void frog_set_outfit(Frog *f, uint8_t outfit) { f->outfit = outfit; }

void frog_play(Frog *f, FrogAction a, uint32_t now_ms)
{
  f->action = a;
  f->action_start_ms = now_ms;
  f->priv[P_FLAGS] &= ~F_RETURNED;
  f->priv[P_BEAT_ANCHOR] = now_ms;
  if (a == FROG_ACT_IDLE) { pick_move(f, now_ms); f->priv[P_MOVE_START] = now_ms; }
  if (a == FROG_ACT_BOOP)
  {
    uint32_t last = f->priv[P_BOOP] & 0xFFU, v;
    do { v = rng_below(&f->rng, BOOP_COUNT); } while (v == last);
    f->priv[P_BOOP] = v | (last << 8);
    f->priv[P_FLAGS] |= F_SFX_GIGGLE;
  }
}

bool frog_action_done(const Frog *f, uint32_t now_ms)
{
  uint32_t d = frog_action_ms(f->action);
  if ((f->priv[P_FLAGS] & F_RETURNED) != 0U) { return true; }
  if (d == 0U) { return false; }   /* looping actions never finish */
  return (now_ms - f->action_start_ms) >= d;
}

void frog_set_beat(Frog *f, uint16_t beat_ms, bool note_started)
{
  if (beat_ms != 0U) { f->priv[P_BEAT] = beat_ms; }
  if (note_started) { f->priv[P_FLAGS] |= 0x100U; }
}

void frog_update(Frog *f, uint32_t now_ms)
{
  uint32_t d = frog_action_ms(f->action);

  /* a note that starts near a beat boundary re-anchors the beat */
  if (f->priv[P_FLAGS] & 0x100U)
  {
    uint32_t beat = (f->priv[P_BEAT] >= 150U) ? f->priv[P_BEAT] : CFG_FROG_DEFAULT_BEAT_MS;
    uint32_t ph = (now_ms - f->priv[P_BEAT_ANCHOR]) % beat;
    if ((ph < beat / 4U) || (ph > (beat * 3U) / 4U)) { f->priv[P_BEAT_ANCHOR] = now_ms; }
    f->priv[P_FLAGS] &= ~0x100U;
  }

  if ((d != 0U) && returns_to_idle(f->action) && ((now_ms - f->action_start_ms) >= d))
  {
    f->action = FROG_ACT_IDLE;
    f->action_start_ms = now_ms;
    pick_move(f, now_ms);
    f->priv[P_FLAGS] |= F_RETURNED;
  }
  if (f->action == FROG_ACT_IDLE)
  {
    uint32_t mv = f->priv[P_MOVE] & 0xFFU;
    if ((now_ms - f->priv[P_MOVE_START]) >= k_move_ms[mv]) { pick_move(f, now_ms); }
  }
  if (now_ms >= f->priv[P_BLINK_AT] + 130U) { schedule_blink(f, now_ms); }
}

FrogSfx frog_take_sfx(Frog *f)
{
  if (f->priv[P_FLAGS] & F_SFX_GIGGLE) { f->priv[P_FLAGS] &= ~F_SFX_GIGGLE; return FROG_SFX_GIGGLE; }
  return FROG_SFX_NONE;
}

void frog_draw_at(const Frog *f, Canvas *c, uint32_t now_ms, int16_t cx, int16_t base_y, uint8_t num, uint8_t den)
{
  FrogPose p;
  frog_pose(f, now_ms, &p);
  draw_pose(f, &p, c, cx, base_y, num, den);
}

void frog_draw(const Frog *f, Canvas *c, uint32_t now_ms, uint8_t scale)
{
  uint8_t s = (scale == 0U) ? 1U : scale;
  int16_t w = (int16_t)(128 / s), h = (int16_t)(55 / s);
  /* stay inside the frog's box and off the status bar battery */
  art_set_clip(f->x, f->y, (int16_t)(f->x + w - 1), (int16_t)(f->y + h - 1));
  art_set_keepout(CFG_FROG_KEEPOUT_X0, 0, GFX_W - 1, CFG_FROG_KEEPOUT_Y1);
  frog_draw_at(f, c, now_ms, (int16_t)(f->x + w / 2), (int16_t)(f->y + h), 1U, s);
  art_clip_reset();
}
