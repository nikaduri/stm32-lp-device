/**
 * @file    music.h
 * @brief   MusicPlayer "class" and the song catalogue.
 *
 * Owner: music workstream.
 *
 * The player is non-blocking: mp_update() is called every frame (and may be
 * called more often) and switches tones through TonePort at the right
 * moments, so the frog and the shows keep animating while a song plays.
 * Song data format is up to the music workstream (song_data.c); keep it
 * compact (flash budget for all songs: 6 KB) and monophonic. The buzzer is
 * resonant at 4 kHz, so transpose melodies to sit around 1..4 kHz.
 *
 * Songs: Lonely Day (System of a Down, the Music menu), Happy Birthday,
 * and the Christmas set for New Year: Jingle Bells, We Wish You a Merry
 * Christmas, Last Christmas, Carol of the Bells, All I Want for Christmas
 * Is You, Feliz Navidad, Deck the Halls, Let It Snow, Santa Claus Is Coming
 * to Town (drop the last ones first if flash runs out).
 */
#ifndef APP_MUSIC_H
#define APP_MUSIC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  SONG_LONELY_DAY = 0,
  SONG_HAPPY_BIRTHDAY,
  SONG_JINGLE_BELLS,
  SONG_WE_WISH_YOU,
  SONG_LAST_CHRISTMAS,
  SONG_CAROL_OF_THE_BELLS,
  SONG_ALL_I_WANT,
  SONG_FELIZ_NAVIDAD,
  SONG_DECK_THE_HALLS,
  SONG_LET_IT_SNOW,
  SONG_SANTA_CLAUS,
  SONG_BEST_OF_BOTH,       /* Hannah Montana, in the Music menu */
  SONG_COUNT,
} SongId;

/* Catalogue (song_data.c). */
const char *song_title(SongId id);          /* shown in the Music list */
uint32_t    song_length_ms(SongId id);       /* 0 if the song has no data */
uint8_t     song_menu_count(void);          /* songs in the Music menu */
SongId      song_menu_at(uint8_t index);    /* index 0 = Lonely Day */
uint8_t     song_xmas_count(void);
SongId      song_xmas_at(uint8_t index);
/* Random Christmas song index, never equal to `last` when count > 1. */
uint8_t     song_xmas_pick(uint8_t last, uint32_t random);

/* Output to the buzzer. Target implementation: app/hw/hw_tone.c (TIM2_CH4
 * PWM on PA3; VDD_SW must be on). */
typedef struct
{
  void *ctx;
  void (*tone)(void *ctx, uint16_t freq_hz);   /* start or change pitch */
  void (*silence)(void *ctx);
  /* Optional (may be NULL): a short burst timed by the hardware itself, for
   * the UI click. Without it the player uses tone() and ends the burst on the
   * first mp_update() after it is due (see mp_next_event_ms). */
  void (*click)(void *ctx, uint16_t freq_hz, uint16_t ms);
} TonePort;

typedef struct
{
  const TonePort *out;
  SongId   song;
  bool     playing;
  uint32_t start_ms;
  const void *priv_song;   /* owned by music.c */
  uint32_t priv[6];        /* sequencer position and click, owned by music.c */
} MusicPlayer;

void     mp_init(MusicPlayer *p, const TonePort *out);
void     mp_play(MusicPlayer *p, SongId id, uint32_t now_ms);
void     mp_stop(MusicPlayer *p);
void     mp_update(MusicPlayer *p, uint32_t now_ms);   /* call every frame */
bool     mp_is_playing(const MusicPlayer *p);
uint32_t mp_elapsed_ms(const MusicPlayer *p, uint32_t now_ms);

/* Beat information so the frog can dance on the beat. */
uint16_t mp_beat_ms(const MusicPlayer *p);              /* 0 when stopped */
bool     mp_note_started(const MusicPlayer *p);         /* a note began in the last update */

/* A short UI click (about 2 ms) unless a song is playing. */
void     mp_click(MusicPlayer *p, uint32_t now_ms);

/* The frog's giggle (a boop on the home screen): a few high chirps, about
 * 0.3 s. Played like a tiny song, so mp_is_playing() is true meanwhile.
 * Ignored while a real song plays; a new giggle restarts a running one. */
void     mp_giggle(MusicPlayer *p, uint32_t now_ms);

/* When the player next needs an mp_update() to keep exact time: the next
 * note change or the end of a click, or `limit_ms` if that comes first (or
 * nothing is pending). The main loop sleeps until min(frame end, this) and
 * calls mp_update() there, so notes do not jitter by a whole frame. */
uint32_t mp_next_event_ms(const MusicPlayer *p, uint32_t limit_ms);


#endif /* APP_MUSIC_H */
