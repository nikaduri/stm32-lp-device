/**
 * @file    song_data.c
 * @brief   See music.h (catalogue). STUB: music workstream.
 */
#include "music.h"

const char *song_title(SongId id)       { (void)id; return "Lonely Day"; }
uint32_t    song_length_ms(SongId id)   { (void)id; return 0U; }
uint8_t     song_menu_count(void)       { return 1U; }
SongId      song_menu_at(uint8_t i)     { (void)i; return SONG_LONELY_DAY; }
uint8_t     song_xmas_count(void)       { return 0U; }
SongId      song_xmas_at(uint8_t i)     { (void)i; return SONG_JINGLE_BELLS; }
uint8_t     song_xmas_pick(uint8_t last, uint32_t random) { (void)last; (void)random; return 0U; }
