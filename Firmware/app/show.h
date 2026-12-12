/**
 * @file    show.h
 * @brief   Show "class": the birthday and New Year celebrations.
 *
 * Owner: frog and shows workstream.
 *
 * Storyboards are in the UI/UX doc. No text in the shows: only numbers that
 * change every year (her age, the new year) and pictures.
 *   Birthday (~45 s): candle in the dark, the frog brings the cake, Happy
 *   Birthday with the frog clapping and balloons, the age counts up with
 *   sparkles and confetti, candle blown out, frog hugs the age number.
 *   New Year (~60-90 s): 3-2-1, fireworks (rockets, particle rings, stars,
 *   hearts), the year bursts out of a firework, a random Christmas song with
 *   the frog in a party hat waving a sparkler, a last big burst.
 * The show owns the frog and the music player while it runs.
 */
#ifndef APP_SHOW_H
#define APP_SHOW_H

#include <stdint.h>
#include <stdbool.h>
#include "calendar.h"
#include "frog.h"
#include "music.h"
#include "gfx.h"

typedef struct
{
  EventKind    kind;
  uint16_t     number;      /* age (birthday) or new year (New Year) */
  SongId       song;
  bool         running;
  uint32_t     start_ms;
  Frog        *frog;
  MusicPlayer *music;
  uint32_t     rng;
  uint8_t      priv[96];    /* particles and scene state, owned by show.c */
} Show;

/* number: the age for EVENT_BIRTHDAY, the year for EVENT_NEW_YEAR.
 * xmas_pick: song_xmas_pick() result, used for EVENT_NEW_YEAR. */
void show_start(Show *s, EventKind kind, uint16_t number, uint8_t xmas_pick,
                Frog *frog, MusicPlayer *music, uint32_t seed, uint32_t now_ms);
void show_update(Show *s, uint32_t now_ms);
void show_draw(const Show *s, Canvas *c, uint32_t now_ms);
bool show_running(const Show *s);
void show_skip(Show *s);   /* long BTN1: stops the music, the frog goes back to idle (with its hat) */
/* Whole length of the started show (the song scene is as long as the song). */
uint32_t show_length_ms(const Show *s);

#endif /* APP_SHOW_H */
