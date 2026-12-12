/**
 * @file    song_data.c
 * @brief   See music.h (catalogue) and song_format.h (the byte format).
 *
 * Melodies are written at their usual pitch with N(pitch, length); each song
 * sets LO (its lowest written note) and SHIFT (semitones up to sound at
 * 1..4.5 kHz, near the buzzer's 4 kHz resonance). A note outside LO..LO+29
 * does not fit the byte and the compiler warns ("overflow in conversion").
 *
 * Lengths: _16 sixteenth, _8 eighth, _8d dotted eighth, _4 quarter,
 * _4d dotted quarter, _2 half, _2d dotted half, _1 whole. TIE(len) holds the
 * previous note longer. R(len) is a rest.
 *
 * To hear them on the PC: MUSIC_WAV=1 make test FILTER=music, then play
 * build/test/song_NN.wav.
 */
#include "music.h"
#include "song_format.h"
#include <stddef.h>

enum
{
  C2 = 36, Cs2 = 37, D2 = 38, Ds2 = 39, E2 = 40, F2 = 41, Fs2 = 42, G2 = 43, Gs2 = 44, A2 = 45, As2 = 46, B2 = 47,
  C3 = 48, Cs3 = 49, D3 = 50, Ds3 = 51, E3 = 52, F3 = 53, Fs3 = 54, G3 = 55, Gs3 = 56, A3 = 57, As3 = 58, B3 = 59,
  C4 = 60, Cs4 = 61, D4 = 62, Ds4 = 63, E4 = 64, F4 = 65, Fs4 = 66, G4 = 67, Gs4 = 68, A4 = 69, As4 = 70, B4 = 71,
  C5 = 72, Cs5 = 73, D5 = 74, Ds5 = 75, E5 = 76, F5 = 77, Fs5 = 78, G5 = 79, Gs5 = 80, A5 = 81, As5 = 82, B5 = 83,
  C6 = 84, Cs6 = 85, D6 = 86, Ds6 = 87, E6 = 88, F6 = 89, Fs6 = 90, G6 = 91, Gs6 = 92, A6 = 93, As6 = 94, B6 = 95,
};

enum { _16 = 0, _8 = 1, _8d = 2, _4 = 3, _4d = 4, _2 = 5, _2d = 6, _1 = 7 };

#define CODE_(p)   ((p) - LO + 1)
#define N(p, d)    ((CODE_(p) >= 1) && (CODE_(p) <= 30) ? ((CODE_(p) << 3) | (d)) : 0x1FFFF)
#define R(d)       (d)
#define TIE(d)     ((31 << 3) | (d))
/* ===================================================== 1. Lonely Day
 * System of a Down, 2005. Melody from the piano/vocal score Nika sent
 * (MuseScore, A minor, 3/4, bars 31-102); bars 1-30 were not in it, so the
 * intro is the guitar arpeggio (two octaves up) and verse 1 is built from
 * the verse 2 phrases with verse 1's words. Played in G# minor, the key of
 * the record (score + 23 semitones). One 3/4 bar = 12 sixteenths. */
#undef LO
#undef SHIFT
#define LO    E4
#define SHIFT 23

/* intro arpeggio: Am(add11), Bm7b5/F, C(add9), E7 */
#define LD_R1 N(A4,_8), N(E5,_8), N(A5,_8), N(C6,_8), N(A5,_8), N(D5,_8)
#define LD_R2 N(F4,_8), N(D5,_8), N(A5,_8), N(B5,_8), N(A5,_8), N(D5,_8)
#define LD_R3 N(C5,_8), N(E5,_8), N(G5,_8), N(C6,_8), N(G5,_8), N(D5,_8)
#define LD_R4 N(E4,_8), N(E5,_8), N(Gs5,_8), N(B5,_8), N(Gs5,_8), N(D5,_8)
#define LD_RIFF LD_R1, LD_R2, LD_R3, LD_R4
/* first half of a bar of arpeggio: fills the long rests in the singing,
 * where the guitar keeps going (a silent buzzer there sounded off-beat) */
#define LD_AH N(A4,_8), N(E5,_8), N(A5,_8), N(C6,_8)
#define LD_CH N(C5,_8), N(E5,_8), N(G5,_8), N(C6,_8)
#define LD_F3 N(F4,_8), N(C5,_8), N(F5,_8)
#define LD_G3 N(G4,_8), N(D5,_8), N(G5,_8)

/* "Such a | lonely day" (bars 41-42) */
#define LD_SUCH    LD_AH, N(C5,_8), N(A4,_8), N(C5,_8), N(A4,_8), N(B4,_2)
/* "and it's | mine" (43-44) */
#define LD_MINE    LD_CH, N(A4,_8), N(A4,_8), N(E4,_2d)
/* "shouldn't ex- | ist" (35-36), also "should be banned" */
#define LD_EXIST   LD_CH, N(A4,_16), N(A4,_16), N(A4,_8), N(A4,_8d), N(Gs4,_2), R(_16)
/* "It's a | day that I'll never | miss | ..." (37-40), also "I can't stand" */
#define LD_NEVER   LD_AH, N(A4,_16), N(A4,_8d),                                   \
                   N(D5,_4), N(C5,_8), N(D5,_4), N(C5,_16), N(B4,_16),            \
                   N(C5,_16), N(B4,_16), N(A4,_2), N(C5,_8),                      \
                   N(B4,_16), N(A4,_16), N(Gs4,_2), R(_8)
/* "The most | loneliest day in my" (45-46) */
#define LD_MOST    LD_AH, N(A4,_16), N(A4,_8d),                                   \
                   N(A4,_8), N(B4,_8), N(C5,_8), N(D5,_8), N(C5,_8), N(B4,_8)
/* "life" (47-48, and 31-32) */
#define LD_LIFE_C  N(C5,_2), N(D5,_8), N(C5,_8), N(B4,_2d)
#define LD_LIFE_B  N(B4,_2), N(D5,_8), N(C5,_8), N(B4,_2d)
/* chorus "And if you | go, | I want to | go with you" (49-52) */
#define LD_IFYOU   LD_F3, N(C5,_8), N(C5,_8), N(C5,_8), N(B4,_2d),         \
                   LD_G3, N(B4,_8), N(B4,_8), N(B4,_8)

static const uint8_t k_lonely_day[] =
{
  LD_RIFF, LD_RIFF,
  /* verse 1 */
  LD_SUCH, LD_MINE, LD_MOST, LD_LIFE_C,          /* such a lonely day, and it's mine, the most loneliest day of my life */
  LD_SUCH, LD_EXIST, LD_NEVER,                   /* such a lonely day, should be banned, it's a day that I can't stand */
  LD_MOST, LD_LIFE_C, LD_MOST, LD_LIFE_B,        /* the most loneliest day of my life (x2) */
  /* verse 2 (bars 33-48) */
  N(A4,_2), N(C5,_8), N(A4,_8), N(C5,_8), N(A4,_8), N(B4,_2),
  LD_EXIST, LD_NEVER,                            /* shouldn't exist, it's a day that I'll never miss */
  LD_SUCH, LD_MINE, LD_MOST, LD_LIFE_C,          /* such a lonely day, and it's mine, the most loneliest day in my life */
  /* chorus (49-61) */
  LD_IFYOU, N(C5,_8), N(B4,_8), N(A4,_2),        /* and if you go, I want to go with you */
  LD_IFYOU, N(C5,_8), N(D5,_8), N(C5,_2),        /* and if you die, I want to die with you */
  LD_F3, N(C5,_4d), TIE(_4d), N(C5,_4d),         /* take your */
  N(B4,_4d), N(B4,_4d), N(D5,_4d), N(D5,_4d),    /* hand and walk a- */
  N(C5,_2d),                                     /* way */
  /* (62-64) */
  N(C5,_8), N(B4,_8), N(A4,_8), N(Gs4,_4), N(A4,_8),
  N(Gs4,_2), R(_8), N(C5,_8),
  N(B4,_4), N(Gs4,_8), N(D5,_4d),
  /* solo (65-76) */
  N(C5,_16), N(B4,_16), N(C5,_16), N(D5,_8d), N(C5,_16), N(B4,_16), N(C5,_16), N(E5,_8d),
  N(C5,_16), N(B4,_16), N(C5,_16), N(F5,_8d), N(C5,_16), N(B4,_16), N(C5,_16), N(G5,_8d),
  N(A5,_8), N(G5,_8), N(F5,_8), N(E5,_8), N(F5,_8), N(E5,_8),
  N(F5,_8), N(E5,_8), N(D5,_8), N(D5,_8), N(E5,_8), N(E5,_8),
  N(E5,_4), N(B5,_16), N(B5,_16), N(B5,_16), N(B5,_16), N(B5,_16), N(B5,_16), N(B5,_16), N(B5,_16),
  N(A5,_16), N(A5,_16), N(B5,_16), N(G5,_16), N(G5,_16), N(A5,_16),
  N(F5,_16), N(F5,_16), N(G5,_16), N(E5,_16), N(E5,_16), N(F5,_16),
  N(G5,_16), N(F5,_16), N(E5,_16), N(D5,_16), N(C5,_16), N(B4,_16),
  N(C5,_16), N(D5,_16), N(E5,_16), N(E5,_16), N(D5,_16), N(C5,_16),
#define LD_RUN N(C5,_16), N(D5,_16), N(E5,_16), N(F5,_16), N(E5,_16), N(D5,_16)
  LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN, LD_RUN,
  /* the most loneliest day of my life, up an octave (77-80) */
  N(A5,_2), N(A5,_16), N(A5,_8d),
  N(A5,_8), N(B5,_8), N(C6,_8), N(D6,_8), N(C6,_8), N(B5,_8),
  N(C6,_2), N(D6,_8), N(C6,_8), N(B5,_2d),
  /* (81-84) */
  LD_MOST, LD_LIFE_B,
  /* (85-92) */
  LD_AH, N(A5,_16), N(A5,_8d),
  N(A5,_8), N(A5,_8), N(A5,_8), N(A5,_8), N(B5,_8), N(C6,_8),
  N(B5,_16), N(A5,_16), N(G5,_2), N(E5,_8),
  N(A5,_8), N(G5,_2), N(D5,_8),
  N(C5,_4d), N(A4,_4d), N(B4,_4d), N(G4,_4d), N(A4,_4d), N(E4,_4d), N(E4,_2d),
  /* last verse (93-100): such a lonely day, and it's mine, it's a day that I'm glad I survived */
  LD_SUCH, LD_MINE,
  LD_AH, N(A4,_16), N(A4,_8d),
  N(D5,_4), N(C5,_16), N(C5,_16), N(D5,_4), N(C5,_16), N(B4,_16),
  N(C5,_16), N(B4,_16), N(A4,_2), N(C5,_8),
  N(B4,_16), N(A4,_16), N(Gs4,_2), TIE(_8),
  LD_R1, N(A4,_2d),
};
#undef LD_RUN

/* ===================================================== 2. Happy Birthday
 * 3/4, in C, two octaves up. */
#undef LO
#undef SHIFT
#define LO    G4
#define SHIFT 24
static const uint8_t k_happy_birthday[] =
{
  N(G4,_8d), N(G4,_16), N(A4,_4), N(G4,_4), N(C5,_4), N(B4,_2), R(_4),
  N(G4,_8d), N(G4,_16), N(A4,_4), N(G4,_4), N(D5,_4), N(C5,_2), R(_4),
  N(G4,_8d), N(G4,_16), N(G5,_4), N(E5,_4), N(C5,_4), N(B4,_4), N(A4,_2), R(_4),
  N(F5,_8d), N(F5,_16), N(E5,_4), N(C5,_4), N(D5,_4), N(C5,_2d),
};

/* ===================================================== 3. Jingle Bells
 * Verse and chorus, in C, two octaves up. */
#undef LO
#undef SHIFT
#define LO    G4
#define SHIFT 24
#define JB_JINGLE N(E5,_8), N(E5,_8), N(E5,_4), N(E5,_8), N(E5,_8), N(E5,_4), \
                  N(E5,_8), N(G5,_8), N(C5,_8d), N(D5,_16), N(E5,_2),          \
                  N(F5,_8), N(F5,_8), N(F5,_8d), N(F5,_16), N(F5,_8), N(E5,_8), N(E5,_8), N(E5,_16), N(E5,_16)
static const uint8_t k_jingle_bells[] =
{
  /* dashing through the snow */
  N(G4,_8), N(E5,_8), N(D5,_8), N(C5,_8), N(G4,_4d), N(G4,_16), N(G4,_16),
  N(G4,_8), N(E5,_8), N(D5,_8), N(C5,_8), N(A4,_2),
  N(A4,_8), N(F5,_8), N(E5,_8), N(D5,_8), N(B4,_2),
  N(G5,_8), N(G5,_8), N(F5,_8), N(D5,_8), N(E5,_2),
  N(G4,_8), N(E5,_8), N(D5,_8), N(C5,_8), N(G4,_2),
  N(G4,_8), N(E5,_8), N(D5,_8), N(C5,_8), N(A4,_4d), N(A4,_8),
  N(A4,_8), N(F5,_8), N(E5,_8), N(D5,_8), N(G5,_8), N(G5,_8), N(G5,_8), N(G5,_8),
  N(A5,_8), N(G5,_8), N(F5,_8), N(D5,_8), N(C5,_2),
  /* jingle bells */
  JB_JINGLE, N(E5,_8), N(D5,_8), N(D5,_8), N(E5,_8), N(D5,_4), N(G5,_4),
  JB_JINGLE, N(G5,_8), N(G5,_8), N(F5,_8), N(D5,_8), N(C5,_2d),
};

/* ===================================================== 4. We Wish You a Merry Christmas
 * 3/4, written in G, played in C (up 2 octaves and a fourth). */
#undef LO
#undef SHIFT
#define LO    D4
#define SHIFT 29
#define WW_WISH N(D4,_4),                                                    \
  N(G4,_4), N(G4,_8), N(A4,_8), N(G4,_8), N(Fs4,_8), N(E4,_4), N(E4,_4), N(E4,_4), \
  N(A4,_4), N(A4,_8), N(B4,_8), N(A4,_8), N(G4,_8), N(Fs4,_4), N(D4,_4), N(D4,_4), \
  N(B4,_4), N(B4,_8), N(C5,_8), N(B4,_8), N(A4,_8), N(G4,_4), N(E4,_4), N(D4,_8), N(D4,_8), \
  N(E4,_4), N(A4,_4), N(Fs4,_4), N(G4,_2)
static const uint8_t k_we_wish_you[] =
{
  WW_WISH, R(_4),
  /* good tidings we bring */
  N(D4,_4), N(G4,_4), N(G4,_4), N(G4,_4), N(Fs4,_2), N(Fs4,_4),
  N(G4,_4), N(Fs4,_4), N(E4,_4), N(D4,_2), N(A4,_4),
  N(B4,_4), N(A4,_4), N(G4,_4), N(D5,_4), N(D4,_4), N(D4,_8), N(D4,_8),
  N(E4,_4), N(A4,_4), N(Fs4,_4), N(G4,_2), R(_4),
  WW_WISH, TIE(_4),
};

/* ===================================================== 5. Last Christmas
 * Wham!, chorus, written in C, two octaves up. By ear. */
#undef LO
#undef SHIFT
#define LO    A4
#define SHIFT 24
#define LC_CHORUS                                                                \
  N(E5,_4d), N(E5,_8), N(D5,_4), R(_8), N(A4,_8),                                 \
  N(E5,_8), N(E5,_8), N(F5,_8), N(D5,_8), TIE(_4), R(_8), N(B4,_8),              \
  N(B4,_8), N(E5,_8), N(E5,_8), N(F5,_8), N(D5,_4), R(_8), N(C5,_8),              \
  N(D5,_8), N(C5,_8), N(B4,_8), N(C5,_8), N(A4,_4d), R(_8),                       \
  N(E5,_4d), N(E5,_8), N(D5,_4), R(_8), N(A4,_8),                                 \
  N(E5,_8), N(E5,_8), N(F5,_8), N(D5,_8), TIE(_4), R(_8), N(B4,_8),              \
  N(C5,_8), N(D5,_8), N(C5,_8), N(B4,_8), N(C5,_8), N(B4,_8), N(A4,_8), N(B4,_8), \
  N(A4,_2d), R(_4)
static const uint8_t k_last_christmas[] = { LC_CHORUS, LC_CHORUS };

/* ===================================================== 6. Carol of the Bells
 * 3/4, G minor, two octaves up. */
#undef LO
#undef SHIFT
#define LO    G4
#define SHIFT 24
#define CB_BELL  N(As4,_4), N(A4,_8), N(As4,_8), N(G4,_4)
#define CB_HARK  N(D5,_4), N(C5,_8), N(D5,_8), N(As4,_4)
#define CB_HIGH  N(G5,_4), N(F5,_8), N(G5,_8), N(D5,_4)
static const uint8_t k_carol_of_the_bells[] =
{
  CB_BELL, CB_BELL, CB_BELL, CB_BELL,
  CB_HARK, CB_HARK, CB_HARK, CB_HARK,
  CB_HIGH, CB_HIGH, CB_HIGH, CB_HIGH,
  /* merry merry merry merry Christmas */
  N(G5,_8), N(G5,_8), N(G5,_8), N(F5,_8), N(Ds5,_8), N(D5,_8),
  N(C5,_8), N(C5,_8), N(C5,_8), N(As4,_8), N(A4,_8), N(G4,_8),
  N(G5,_8), N(G5,_8), N(G5,_8), N(F5,_8), N(Ds5,_8), N(D5,_8),
  N(C5,_8), N(C5,_8), N(C5,_8), N(As4,_8), N(A4,_8), N(G4,_8),
  /* ding dong, ding dong */
  N(D5,_4), N(A4,_4), N(D5,_4), N(D5,_4), N(A4,_4), N(D5,_4),
  CB_BELL, CB_BELL, CB_BELL, CB_BELL,
  N(G4,_2d),
};

/* ===================================================== 9. Deck the Halls
 * Written in C, played in F (up an octave and a fourth). */
#undef LO
#undef SHIFT
#define LO    B4
#define SHIFT 17
#define DH_LINE N(G5,_4d), N(F5,_8), N(E5,_4), N(D5,_4), N(C5,_4), N(D5,_4), N(E5,_4), N(C5,_4)
#define DH_FALA N(D5,_8), N(E5,_8), N(F5,_8), N(D5,_8), N(E5,_4d), N(D5,_8), N(C5,_4), N(B4,_4), N(C5,_2)
static const uint8_t k_deck_the_halls[] =
{
  DH_LINE, DH_FALA,
  DH_LINE, DH_FALA,
  N(D5,_4d), N(E5,_8), N(F5,_4), N(D5,_4), N(E5,_4d), N(F5,_8), N(G5,_4), N(D5,_4),
  N(E5,_8), N(Fs5,_8), N(G5,_4), N(A5,_8), N(B5,_8), N(C6,_4), N(B5,_4), N(A5,_4), N(G5,_2),
  DH_LINE,
  N(A5,_8), N(A5,_8), N(A5,_8), N(A5,_8), N(G5,_4d), N(F5,_8), N(E5,_4), N(D5,_4), N(C5,_2),
};

/* ===================================================== 11. Santa Claus Is Coming to Town
 * Written in C, three octaves up. */
#undef LO
#undef SHIFT
#define LO    B3
#define SHIFT 36
#define SC_VERSE                                                                 \
  N(G4,_8), N(E4,_8), N(F4,_8), N(G4,_4), N(G4,_4), R(_8),        /* you better watch out */ \
  N(G4,_8), N(A4,_8), N(B4,_8), N(C5,_4), N(C5,_4), R(_8),        /* you better not cry */   \
  N(E4,_8), N(F4,_8), N(G4,_8), N(G4,_4), N(G4,_4), R(_8),        /* you better not pout */  \
  N(A4,_8), N(G4,_8), N(F4,_8), N(F4,_4), N(F4,_4), R(_8),        /* I'm telling you why */  \
  N(E4,_4), N(G4,_4), N(C4,_4), N(E4,_4), N(D4,_4), N(F4,_4), N(B3,_4), N(C4,_2), R(_4) /* Santa Claus is coming to town */
static const uint8_t k_santa_claus[] = { SC_VERSE, SC_VERSE };

/* ===================================================== 12. The Best of Both Worlds
 * Hannah Montana, 2006. Vocal line of the piano/vocal/guitar score Nika
 * sent (MuseScore), notes read out of the PDF. 4/4, quarter = 124. Played:
 * intro 1-4, verse 1 (5-16), chorus (17-23), second ending and bridge
 * (29-50), last chorus up a step (51-56, 59-63); verse 2 and the repeats are
 * left out. The shouted "Best! Best!" (39-44) are short A notes. Written
 * pitch three octaves up. */
#undef LO
#undef SHIFT
#define LO    A3
#define SHIFT 36
#define BB_HEY  R(_4), N(A4,_8), R(_8), R(_4), N(A4,_8), R(_8)      /* (Best! Best!) */
#define BB_BOTH R(_8), N(A4,_8), N(A4,_8), N(A4,_8), N(A4,_8), N(A4,_8), N(A4,_4)
static const uint8_t k_best_of_both[] =
{
  /* intro (piano) */
  N(D4,_8), N(E4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), R(_4),
  N(D4,_8), N(E4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), R(_4),
  N(D4,_8), N(E4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), N(A3,_8), N(C4,_8),
  TIE(_2), R(_8), N(C4,_8), N(C4,_8), N(C4,_8),                          /* you get the */
  /* verse */
  N(G4,_8), N(C4,_8), N(C4,_4), N(C4,_4), R(_4),                          /* limo out front */
  R(_2), R(_4), N(C4,_8), N(C4,_8),                                       /* hottest */
  N(C4,_4), N(D4,_8), N(E4,_8), N(D4,_8), N(C4,_8), N(B3,_8), N(B3,_8),   /* styles, every shoe, every col- */
  TIE(_8), N(C4,_4d), R(_8), N(C4,_8), N(C4,_8), N(C4,_8),                /* -or. Yeah, when you're */
  N(G4,_8), N(C4,_8), N(C4,_8), N(A3,_8), N(C4,_8), N(C4,_8), N(A3,_8), N(C4,_8), /* famous, it can be kind of fun */
  TIE(_4), R(_4), R(_8), N(C4,_8), N(C4,_8), N(C4,_8),                    /* it's really */
  N(C4,_8), N(C4,_8), N(E4,_8), N(E4,_8), N(D4,_8), N(C4,_8), N(B3,_8), N(B3,_8), /* you, but no one ever discov- */
  TIE(_8), N(C4,_4d), R(_2),                                              /* -ers */
  R(_8), N(C4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), /* in some ways you're just like */
  N(D4,_8), N(C4,_4), N(C4,_4d), R(_4),                                   /* all your friends */
  R(_8), N(C4,_8), N(D4,_4), N(D4,_8), N(D4,_8), N(C4,_8), N(E4,_8),      /* but on stage you're a star */
  TIE(_2), R(_8), N(D4,_8), N(D4,_8), N(D4,_8),                           /* you get the */
  /* chorus, D major */
  N(A4,_2d), N(G4,_8), N(Fs4,_8),                                         /* best of both */
  TIE(_8), N(E4,_4d), R(_4), N(E4,_8), N(E4,_8),                          /* worlds. Chill it */
  N(Fs4,_8), N(Fs4,_8), N(Fs4,_8), N(G4,_8), TIE(_4), N(D4,_8), N(B3,_8),  /* out, take it slow, then you */
  N(D4,_8), N(D4,_8), N(Fs4,_8), N(E4,_8), R(_8), N(D4,_8), N(D4,_8), N(D4,_8), /* rock out the show. You get the */
  N(A4,_2d), N(G4,_8), N(Fs4,_8),                                         /* best of both */
  TIE(_8), N(E4,_4d), R(_2),                                              /* worlds */
  N(B3,_8), N(D4,_8), N(D4,_8), N(D4,_8), N(E4,_8), N(Fs4,_8), N(A3,_8), N(A3,_8), /* mix it all together and you */
  /* second ending */
  N(B3,_8), N(D4,_8), N(D4,_8), N(D4,_8), N(Fs4,_8), N(B3,_8), N(D4,_4),  /* know that it's the best of both */
  R(_8), N(B3,_8), N(D4,_8), N(D4,_8), N(E4,_8), N(B3,_8), N(D4,_4),      /* you know, the best of both */
  N(Fs4,_4), N(E4,_4), R(_2),                                             /* worlds */
  R(_8), N(D4,_8), N(D4,_8), N(E4,_8), N(E4,_8), N(D4,_8), N(D4,_4),      /* pictures and autographs */
  R(_2), R(_8), N(D4,_8), N(D4,_8), N(E4,_8),                             /* you get your */
  N(Fs4,_8), N(E4,_8), N(E4,_8), N(D4,_8), N(E4,_8), N(B3,_8), N(D4,_4),  /* face in all the magazines */
  R(_1),
  R(_8), N(D4,_8), N(E4,_4), N(E4,_8), N(D4,_8), N(D4,_4),                /* the best part is that */
  R(_8), N(E4,_8), N(E4,_8), N(D4,_8), N(E4,_8), N(D4,_8), N(E4,_8), N(D4,_8), /* you get to be whoever */
  N(Fs4,_8), N(A4,_8), N(Fs4,_8), N(B4,_8), TIE(_8), N(A4,_4), N(B4,_8),  /* you wanna be */
  BB_HEY, BB_BOTH, BB_HEY, BB_BOTH, BB_HEY, BB_BOTH,                      /* (Best! Best!) yeah, the best of both */
  /* bridge */
  R(_8), N(D4,_8), N(D4,_8), N(C4,_8), N(D4,_4), N(D4,_8), N(C4,_8),      /* who would have thought that a */
  N(D4,_8), N(C4,_4), N(C4,_8), TIE(_4), R(_8), N(D4,_8),                 /* girl like me would */
  N(D4,_8), N(C4,_8), N(D4,_8), N(C4,_8), N(D4,_8), N(D4,_4), N(E4,_8),   /* double as a superstar */
  TIE(_2), N(Gs4,_2),
  N(Fs4,_4), N(G4,_8), N(Gs4,_8), N(A4,_8), N(B4,_4d),                    /* whoa! */
  R(_8), N(E4,_8), N(E4,_8), N(E4,_8),                                    /* (2/4) you get the */
  /* last chorus, E major */
  N(B4,_2d), N(A4,_8), N(Gs4,_8),                                         /* best of both */
  TIE(_8), N(Fs4,_4d), R(_4), N(Fs4,_8), N(Fs4,_8),                       /* worlds. Chill it */
  N(Gs4,_8), N(Gs4,_8), N(Gs4,_8), N(A4,_8), TIE(_4), N(E4,_8), N(Cs4,_8), /* out, take it slow, then you */
  N(E4,_8), N(E4,_8), N(Gs4,_8), N(Fs4,_8), R(_8), N(E4,_8), N(E4,_8), N(E4,_8), /* rock out the show. You get the */
  N(B4,_2d), N(A4,_8), N(Gs4,_8),                                         /* best of both */
  TIE(_8), N(Fs4,_4d), R(_2),                                             /* worlds */
  N(Cs4,_8), N(E4,_8), N(E4,_8), N(E4,_8), N(Fs4,_8d), N(Gs4,_16), N(Gs4,_4), /* mix it all together */
  R(_8), N(Gs4,_8), N(Fs4,_8), N(E4,_8), TIE(_4), R(_8), N(E4,_8),        /* oh yeah, it's */
  N(B4,_4), N(E4,_4), N(E4,_8), N(B3,_8), N(B3,_8), N(B3,_8),             /* so much better, 'cause you */
  N(Cs4,_8), N(E4,_8), N(E4,_8), N(Cs4,_8), N(Gs4,_8), N(Cs4,_8), N(E4,_4), /* know you've got the best of both */
  N(E4,_4), R(_4), R(_2),                                                 /* worlds */
};
#undef BB_HEY
#undef BB_BOTH

/* ===================================================== catalogue */
#undef LO
#undef SHIFT

#define SONG_AT(title, arr, lo, shift, ms, beat) \
  { title, arr, (uint16_t)sizeof(arr), ms, (uint8_t)((lo) + (shift)), beat }

static const SongDef k_songs[SONG_COUNT] =
{
  [SONG_LONELY_DAY]         = SONG_AT("Lonely Day",          k_lonely_day,         E4,  23, 132U, 6U),
  [SONG_HAPPY_BIRTHDAY]     = SONG_AT("Happy Birthday",      k_happy_birthday,     G4,  24, 150U, 4U),
  [SONG_JINGLE_BELLS]       = SONG_AT("Jingle Bells",        k_jingle_bells,       G4,  24, 115U, 4U),
  [SONG_WE_WISH_YOU]        = SONG_AT("We Wish You",         k_we_wish_you,        D4,  29, 107U, 4U),
  [SONG_LAST_CHRISTMAS]     = SONG_AT("Last Christmas",      k_last_christmas,     A4,  24, 139U, 4U),
  [SONG_CAROL_OF_THE_BELLS] = SONG_AT("Carol of the Bells",  k_carol_of_the_bells, G4,  24, 90U,  4U),
  [SONG_DECK_THE_HALLS]     = SONG_AT("Deck the Halls",      k_deck_the_halls,     B4,  17, 125U, 4U),
  [SONG_SANTA_CLAUS]        = SONG_AT("Santa Claus",         k_santa_claus,        B3,  36, 110U, 4U),
  [SONG_BEST_OF_BOTH]       = SONG_AT("Best of Both Worlds", k_best_of_both,       A3,  36, 121U, 4U),
};

/* Titles for every id, also the ones left out (no data: song_def NULL). */
static const char *const k_titles[SONG_COUNT] =
{
  "Lonely Day", "Happy Birthday", "Jingle Bells", "We Wish You", "Last Christmas",
  "Carol of the Bells", "All I Want", "Feliz Navidad", "Deck the Halls", "Let It Snow",
  "Santa Claus", "Best of Both Worlds",
};

/* New Year rotation, in the priority order. */
static const uint8_t k_xmas[] =
{
  SONG_JINGLE_BELLS, SONG_WE_WISH_YOU, SONG_LAST_CHRISTMAS, SONG_CAROL_OF_THE_BELLS,
  SONG_DECK_THE_HALLS, SONG_SANTA_CLAUS,
};

static const uint8_t k_menu[] = { SONG_LONELY_DAY, SONG_BEST_OF_BOTH };

const SongDef *song_def(SongId id)
{
  if ((unsigned)id >= (unsigned)SONG_COUNT) { return NULL; }
  return (k_songs[id].notes != NULL) ? &k_songs[id] : NULL;
}

const char *song_title(SongId id)
{
  return ((unsigned)id < (unsigned)SONG_COUNT) ? k_titles[id] : "";
}

uint32_t song_length_ms(SongId id)
{
  const SongDef *d = song_def(id);
  uint32_t n16 = 0U;
  if (d == NULL) { return 0U; }
  for (uint16_t i = 0U; i < d->count; i++) { n16 += song_ev_dur16(d->notes[i]); }
  return n16 * d->sixteenth_ms;
}

uint8_t song_menu_count(void)       { return (uint8_t)sizeof(k_menu); }
SongId  song_menu_at(uint8_t i)     { return (i < sizeof(k_menu)) ? (SongId)k_menu[i] : SONG_LONELY_DAY; }
uint8_t song_xmas_count(void)       { return (uint8_t)sizeof(k_xmas); }
SongId  song_xmas_at(uint8_t i)     { return (i < sizeof(k_xmas)) ? (SongId)k_xmas[i] : SONG_JINGLE_BELLS; }

uint8_t song_xmas_pick(uint8_t last, uint32_t random)
{
  uint8_t n = song_xmas_count();
  if (n <= 1U)    { return 0U; }
  if (last >= n)  { return (uint8_t)(random % n); }
  uint8_t k = (uint8_t)(random % (uint32_t)(n - 1U));   /* one of the others */
  return (k >= last) ? (uint8_t)(k + 1U) : k;
}
