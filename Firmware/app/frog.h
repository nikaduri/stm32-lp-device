/**
 * @file    frog.h
 * @brief   Frog "class": the device's character, its poses and animations.
 *
 * Owner: frog and shows workstream. Pure logic + art (host-testable: the
 * tests check timing and state, and can dump frames as PBM images).
 *
 * The frog is built from parts (body, eyes, mouth, accessories) so the
 * expressions combine without one image per frame. Idle life on the home
 * screen: breathing, blinking, looking around, catching a fly, hopping, a
 * little dance; never the same move twice in a row; rare yawns and heart
 * bubbles. It must be very cute. Flash budget for all frog and show art:
 * 20 KB (use GFX_BMP_RLE).
 */
#ifndef APP_FROG_H
#define APP_FROG_H

#include <stdint.h>
#include <stdbool.h>
#include "gfx.h"

typedef enum
{
  FROG_ACT_IDLE = 0,   /* random idle life, loops forever */
  FROG_ACT_WAKE,       /* pops up from the bottom edge, blinks, waves (0.6 s) */
  FROG_ACT_BOOP,       /* BTN2 on home: squish, giggle, small heart */
  FROG_ACT_GOODNIGHT,  /* yawn, eyes close, "z z Z" (2 s) */
  FROG_ACT_STARTLED,   /* a press cancelled the goodnight */
  FROG_ACT_DANCE,      /* bobbing on the beat (Now playing, shows) */
  FROG_ACT_BOW,        /* song finished */
  FROG_ACT_SAD,        /* clock error screen */
  FROG_ACT_SLEEPING,   /* dim charging screen, loops */
  FROG_ACT_TIRED,      /* low battery / please charge */
  /* Show poses (used by show.c, loops unless noted). */
  FROG_ACT_WALK,       /* waddling, hands up (carrying the cake on its head) */
  FROG_ACT_CLAP,       /* swaying and clapping on the beat */
  FROG_ACT_BLOW,       /* one-shot: deep breath, then blows (1.6 s) */
  FROG_ACT_HUG,        /* arms open wide round something behind it, happy, blushing */
  FROG_ACT_EARS,       /* hands over the ears, eyes squeezed shut */
  FROG_ACT_SPARKLER,   /* waving a sparkler on the beat */
  FROG_ACT_WAVE,       /* waving goodbye */
  FROG_ACT_LOOKUP,     /* gazing up in awe (fireworks, the age counting up) */
  FROG_ACT_COUNT
} FrogAction;

/* Outfit flags, combinable. */
#define FROG_HAT        0x01U   /* party hat: event days and shows */
#define FROG_HEADPHONES 0x02U   /* Now playing */

/* Sound cues the frog wants (the giggle on a boop); the app plays them. */
typedef enum { FROG_SFX_NONE = 0, FROG_SFX_GIGGLE } FrogSfx;

typedef struct
{
  FrogAction action;
  uint8_t    outfit;
  int16_t    x, y;          /* top-left of the frog's 128x55 area */
  uint32_t   action_start_ms;
  uint32_t   rng;
  uint32_t   priv[8];       /* animation state, owned by frog.c */
} Frog;

void    frog_init(Frog *f, uint32_t seed);
void    frog_set_outfit(Frog *f, uint8_t outfit);
void    frog_play(Frog *f, FrogAction a, uint32_t now_ms);
/* True once a one-shot action has run its time (WAKE, BOOP, GOODNIGHT,
 * STARTLED, BOW, BLOW), also after WAKE/BOOP/STARTLED/BOW have handed back
 * to the idle life on their own. Looping actions never finish: false. */
bool    frog_action_done(const Frog *f, uint32_t now_ms);
/* Beat from the MusicPlayer (mp_beat_ms) for FROG_ACT_DANCE. */
void    frog_set_beat(Frog *f, uint16_t beat_ms, bool note_started);
void    frog_update(Frog *f, uint32_t now_ms);
FrogSfx frog_take_sfx(Frog *f);
/* Draws at the frog's x/y; scale 1 = full screen size, the shows may draw
 * a smaller frog with scale 2 (half size). */
void    frog_draw(const Frog *f, Canvas *c, uint32_t now_ms, uint8_t scale);

/* Any size, num/den of full size, with the frog's feet centred on (cx, base_y).
 * The shows use this to place a smaller frog next to the cake or the year. */
void    frog_draw_at(const Frog *f, Canvas *c, uint32_t now_ms,
                     int16_t cx, int16_t base_y, uint8_t num, uint8_t den);
/* How long a one-shot action lasts (0 for the looping ones). */
uint32_t frog_action_ms(FrogAction a);

#endif /* APP_FROG_H */
