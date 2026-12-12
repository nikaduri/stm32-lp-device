# Application firmware (the frog device)

The UI/UX is specified in the doc "Tato's frog device: UI and UX". This folder is the
application built on top of the bring-up drivers in `src/` and `inc/`.

```sh
make test               # host unit tests (any gcc on the PC)
make test FILTER=clock  # only tests whose name contains "clock"
make app                # build/app/frog.hex for the board
make flash-app
```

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
| Main loop | `hw/app_main.c`, `config.h` | Integration |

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

## How one wake-up runs (`hw/app_main.c`)

1. Boot and wake reason (cold, BTN1, RTC).
2. VDD_SW on, settings from the RV-3028, clock read and validated.
3. RTC wakes that are not a real event (the monthly false alarm, the empty-battery USB poll
   without USB) go straight back to Shutdown with the screen off.
4. Rested battery reading before the OLED and buzzer turn on.
5. First screen chosen, then the 30 fps loop until the Ui asks to sleep.
6. Settings saved, RTC alarm (and the poll countdown at 0 %) armed, Shutdown.
