# Application firmware (the frog device)

The UI/UX is specified in the doc "Tato's frog device: UI and UX". This folder is the
application built on top of the bring-up drivers in `src/` and `inc/`.

```sh
make test               # host unit tests (any gcc on the PC)
make test FILTER=clock  # only tests whose name contains "clock"
make app                # build/app/frog.hex for the board, with the UART log
make app LOG=0          # production: build/app_nolog/frog.hex, no UART log
make flash-app          # (LOG=0 works here and for settime too)
make settime             # RTC := NTP time in Georgia (UTC+4), over SWD
```

UART log (CON5 pin 1 = PA10, pin 2 = GND; 115200 8N1, 3.0 V logic): boot and
wake cause, settings, the RTC time and battery once a second with the screen
and idle time, every button, screen change and power decision, and the sleep.
It is `APP_LOG()` in `hw/app_log.h`, switched by `CFG_UART_LOG` in `config.h`.

BTN2 long press (0.8 s, `BTN_HOME`): from the menu, any list, Sound,
Brightness (the preview is undone) or a song, straight home; a show is
skipped; on the home screen the frog says goodnight and the device shuts
down. Holding both buttons is still only the 10 s clock-fix secret.

Sound menu (Menu > Sound): Volume Low / Medium / High sets the buzzer PWM duty
(`CFG_VOL_SHIFT_*`, plays a giggle sample), Clicks On / Off mutes the button
clicks and the boop giggle. Songs and the show always play. Both are saved
with the other settings.

## Rules

* **Tests first.** Write the failing tests in `test/host/test_<module>.c`, then the code.
  See `test/host/test.h`.
* **`app/*.c` is pure logic.** No register access and no `stm32u0xx.h`, so it builds on the PC.
  Hardware is reached only through the port structs (`RtcPort`, `NvPort`, `TonePort`,
  `DisplayPort`) and `app/hw/hw.h`. Host tests use fakes in `test/host/fake_*.c`.
* **`app/hw/*.c` is target only**, register level, no HAL (CMSIS headers and the drivers in `src/`).
* **"Classes" in C:** one struct per module, functions named `<prefix>_<verb>(Struct *self, ...)`,
  private state in the struct's `priv` fields or in the `.c` file. No dynamic memory.
* **Low power:** the device lives in Shutdown. Awake, the loop sleeps (WFI) between frames.
  Never busy-wait for long, never leave VDD_SW, the ADC or a timer on when not needed.
* **Headers are the contract between workstreams.** Change another workstream's header only
  together with its owner (say so in your thread). Adding functions to your own header is fine.
* **Budgets** (64 KB flash, 12 KB RAM; drivers and skeleton use about 5 KB flash and 3.5 KB RAM):
  songs 6 KB, frog and show art 20 KB, fonts and UI 8 KB, everything else 10 KB, 10 KB spare.

## Modules and owners

| Module | Files | Workstream |
|---|---|---|
| DateTime, calendar, Clock, settime | `datetime.*`, `calendar.*`, `clock.*`, `settime.*`, `hw/hw_rtc.c`, `tools/settime.py` | RTC and calendar |
| BatteryGauge | `battery.*` | Battery |
| Buttons, PowerPolicy, Settings, board | `buttons.*`, `power_policy.*`, `settings.*`, `hw/hw_board.c`, `hw/hw_nv.c`, `src/power.c` | Power, input, persistence |
| MusicPlayer, songs | `music.*`, `song_data.c`, `hw/hw_tone.c`, `src/buzzer.c` | Music |
| Canvas, fonts, Ui | `gfx.*`, `gfx_font.c`, `ui.*`, `hw/hw_display.c`, `src/ssd1306.c` | Graphics and UI |
| Frog, Show | `frog.*`, `show.*`, `tools/img2c.py`, art | Frog and shows |
| Main loop and its decisions | `hw/app_main.c`, `appcore.*`, `config.h` | Integration |

## Graphics and UI notes

* Fonts are generated: edit `tools/fontgen.py` (the medium font is drawn there as ASCII art,
  the big digits as stroke shapes), then `python tools/fontgen.py` rewrites `app/gfx_font.c`.
  `python tools/fontgen.py --preview build/fonts.png` renders a specimen.
* Bitmaps with `GFX_BMP_RLE` use the format in `gfx.h`; `tools/gfx_rle.py` is the reference
  encoder (`pack_rows`, `rle_encode`) for `tools/img2c.py`.
* `make test` dumps every UI screen to `build/test/ui_*.pbm`;
  `python tools/pbm_sheet.py build/screens.png` puts them on one contact sheet.
* The Ui drives the frog (`frog_update`) and the show (`show_update`) itself, sends panel
  contrast for fades through `UiOutput.set_contrast`, and reports the New Year song pick in
  `UiOutput.xmas_song_set` so the app can store it.

## Clock and calendar notes

* The RV-3028 keeps Georgian local time. `make settime` resets the board over SWD (so it is awake),
  then writes a `SetTimeMailbox` at `g_settime_mailbox` (`.noinit`, start of RAM, address read from
  the .map). The awake firmware applies it with `clock_set()` and clears the magic; the tool checks that.
  `python tools/settime.py --dry-run` shows the time and words without a probe.
* The date alarm has no month, so the birthday alarm also fires on the 24th of every month;
  `clock_wake_cause()` returns `CLOCK_WAKE_FALSE_ALARM` for those and the app sleeps again.
* Less than `CFG_EVENT_NEAR_S` before an event, `clock_arm_for_sleep()` uses the 1 Hz countdown
  instead of the alarm, so arming can never race the alarm minute.
* If the device is awake at midnight, `clock_event_began()` reports the start once after the
  refresh that crossed it: the main loop must start the show then. If nobody took it, the next
  `clock_arm_for_sleep()` wakes the device again within a second as an RTC event wake.
* Untrusted clock (PORF, bad fields, year outside 2026..2099): no alarm is armed. Dec 1..23 2026
  is trusted although Tato is 21; `clock_age()` returns false then and no show can be due.
* Tests: `make test FILTER=clock_sim` runs the 2026..2099 sleep/wake simulations on the
  simulated RV-3028 in `test/host/fake_rtc.c`.

## How one wake-up runs (`hw/app_main.c`, decisions in `appcore.c`)

1. Boot and wake reason (cold, BTN1, RTC). The countdown's INT is only a 7.8 ms pulse, so when
   Shutdown wiped the wake-up flags a countdown wake can look like BTN1: with BTN1 up and AF/TF
   set in the RV-3028 it counts as an RTC wake (`app_wake_resolve`, `clock_rtc_fired`).
2. VDD_SW on, settings from the RV-3028, clock read and validated.
3. RTC wakes that need no screen (the monthly false alarm, the USB poll without USB, an event on
   an empty battery) go straight back to Shutdown with the screen off (`app_wake_is_silent`).
4. Rested battery reading before the OLED and buzzer turn on.
5. First screen chosen (`app_choose_start`), then the 30 fps loop until the Ui asks to sleep.
   Once a second: clock refresh, and a loaded battery reading with the current estimated from
   panel contrast, lit pixels and the buzzer (`app_load_ma`, constants `CFG_LOAD_*`).
   If midnight of an event day passes while awake, `clock_event_began` reports it and
   `ui_event_began` starts the show. A boop's giggle plays through `mp_giggle`.
6. Settings saved, then up to 2 s for BTN1 to be let go. If it is still down (a button squashed
   in a bag), BTN1 is left out of the wake-up pins and the RTC countdown wakes the device a minute
   later to look again. RTC alarm (and the countdown) armed, Shutdown.

A held button keeps the device awake only for `CFG_BTN_STUCK_MS` (20 s), and the hidden clock
fix screen leaves by itself after 2 minutes without a press, so nothing pressed in a bag can keep
the screen on for hours.
