/**
 * @file    ui.h
 * @brief   Ui "class": every screen, the navigation between them, drawing.
 *
 * Owner: graphics and UI workstream. Pure logic: the app feeds it button
 * events and a UiEnv snapshot each frame; the Ui answers through UiOutput
 * and draws into the Canvas. It never touches hardware or other modules'
 * state directly, which keeps it fully host-testable (tests can dump
 * frames as PBM images to check layouts).
 *
 * Screens (UI/UX doc): home (frog + status bar battery), menu carousel
 * (Party again on event days, Music, Brightness, Home), music list, now
 * playing, brightness, low battery notice, please charge, empty-battery
 * icon, charging screen (dim), clock error, hidden clock fix, goodnight.
 */
#ifndef APP_UI_H
#define APP_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "buttons.h"
#include "battery.h"
#include "calendar.h"
#include "datetime.h"
#include "settings.h"
#include "frog.h"
#include "music.h"
#include "show.h"
#include "gfx.h"

/* How the device came up; decides the first screen. */
typedef enum
{
  UI_START_HOME = 0,      /* normal BTN1 wake */
  UI_START_SHOW,          /* midnight alarm, or BTN1 wake on an event day */
  UI_START_LOW_NOTICE,    /* BTN1 wake below 20 %: notice, then home */
  UI_START_EMPTY_ICON,    /* BTN1 wake at 0 %: 1 s empty battery, then off */
  UI_START_PLEASE_CHARGE, /* just reached 0 %: frog lies down, then off */
  UI_START_CHARGING,      /* woken by the USB poll at 0 % */
  UI_START_CLOCK_ERROR,   /* clock not trusted */
} UiStart;

/* Screens (ui_screen() reports which one is active). */
typedef enum
{
  UI_SCR_HOME = 0,
  UI_SCR_MENU,
  UI_SCR_MUSIC,          /* music list */
  UI_SCR_PLAYING,        /* now playing */
  UI_SCR_BRIGHTNESS,
  UI_SCR_LOW_NOTICE,
  UI_SCR_EMPTY_ICON,
  UI_SCR_PLEASE_CHARGE,
  UI_SCR_CHARGING,
  UI_SCR_CLOCK_ERROR,
  UI_SCR_CLOCK_FIX,
  UI_SCR_GOODNIGHT,
  UI_SCR_SHOW,
  UI_SCR_SOUND,          /* volume and interaction sounds */
  UI_SCR_COUNT,
} UiScreen;

/* Cards of the menu carousel. */
typedef enum
{
  UI_MENU_PARTY = 0,     /* event days only, first */
  UI_MENU_MUSIC,
  UI_MENU_BRIGHTNESS,
  UI_MENU_HOME,
  UI_MENU_SOUND,         /* shown after Brightness */
} UiMenuItem;

/* Read-only snapshot the app passes in every frame. */
typedef struct
{
  uint8_t    battery_percent;
  BattState  battery_state;
  EventKind  today;              /* EVENT_NONE when the clock is not trusted */
  uint16_t   show_number;        /* age or year for today's event */
  bool       clock_trusted;
  DateTime   now;                /* for the hidden clock fix screen only */
  Brightness brightness;
  bool       brightness_locked;  /* BATT_LOW */
  uint8_t    last_xmas_song;     /* Settings.last_xmas_song, for song_xmas_pick */
  Volume     volume;             /* Settings.volume */
  bool       click_sound;        /* Settings.click_sound: press clicks and the giggle */
} UiEnv;

/* Requests from the Ui to the app, cleared by the app after each frame. */
typedef struct
{
  bool       set_brightness;     /* live preview or save */
  Brightness brightness;
  bool       save_settings;
  int16_t    clock_adjust_min;   /* hidden clock fix: +/- minutes */
  bool       sleep_now;          /* goodnight / please charge finished */
  bool       dim;                /* charging screen wants low contrast */
  bool       busy;               /* song, show or clock fix: no idle timeout */
  bool       set_contrast;       /* fades and the dim charging screen: send */
  uint8_t    contrast;           /*   this panel contrast (wins over set_brightness) */
  bool       xmas_song_set;      /* a New Year show picked a song: store it in */
  uint8_t    xmas_song;          /*   Settings.last_xmas_song */
  FrogSfx    sfx;                /* the frog wants a sound (giggle on a boop) */
  bool       sound_set;          /* Sound screen changed a setting: apply and save */
  Volume     volume;             /*   both values, the unchanged one too */
  bool       click_sound;
} UiOutput;

typedef struct
{
  Frog        *frog;
  MusicPlayer *music;
  Show        *show;
  uint32_t     rng;
  uint32_t     priv[24];         /* screen state, owned by ui.c */
} Ui;

void ui_init(Ui *u, Frog *frog, MusicPlayer *music, Show *show,
             UiStart start, const UiEnv *env, uint32_t seed, uint32_t now_ms);
void ui_button(Ui *u, ButtonEvent ev, const UiEnv *env, uint32_t now_ms);
/* The power policy's decision (PP_CHARGE_SCREEN, PP_GOODNIGHT, ...). Returns
 * false when the UI cannot act on it now (busy); call pp_refused() then. */
bool ui_power_action(Ui *u, uint8_t power_action, uint32_t now_ms);
/* Midnight of an event day passed while awake (clock_event_began): start
 * today's show from whatever screen is up (a song stops, the goodnight
 * fade is cancelled), except on the empty-battery screens. env->today and
 * env->show_number must already be the new day's. */
void ui_event_began(Ui *u, const UiEnv *env, uint32_t now_ms);
void ui_update(Ui *u, const UiEnv *env, UiOutput *out, uint32_t now_ms);
void ui_draw(const Ui *u, const UiEnv *env, Canvas *c, uint32_t now_ms);

/* State queries (tests, logging). */
UiScreen   ui_screen(const Ui *u);
UiMenuItem ui_menu_selected(const Ui *u);
uint8_t    ui_list_selected(const Ui *u);       /* music list row; the last row is Back */
Brightness ui_brightness_selected(const Ui *u);

#endif /* APP_UI_H */
