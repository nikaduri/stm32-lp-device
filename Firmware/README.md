# Birthday device: bring-up firmware

Register-level test firmware for the STM32U031K8U6 board (PCB_Bottom + PCB_Top).
No HAL and no CubeMX: only the CMSIS device headers, a startup file, a linker
script and a Makefile. The build is about **12 KB of flash and 2.2 KB of RAM**
(64 KB / 12 KB available).

The firmware tests every part on both boards. It reports results on the UART
log and on the OLED, so you can bring the board up step by step when it arrives.

## Build and flash

```sh
cd Firmware
make            # build/bringup.elf, .hex, .bin
make flash      # STM32_Programmer_CLI over SWD (CON1)
```

`make bottom` builds `build/bottom/bringup_bottom.hex` for a bottom board without the top
board (no OLED, buttons or coin cell). It skips the OLED and button tests, beeps the buzzer once
for 1 s, never waits for a button, then logs clock, VBAT and charger state every second.

`make minimal` builds `build/minimal/bringup_minimal.hex` from `test/minimal.c`: the smallest
possible life sign (4 MHz MSI, no interrupts). It sounds the buzzer for 1 s, then prints
`HELLO n` on CON5 at 115200 forever. Use it when the full bring-up shows nothing.

You need `arm-none-eabi-gcc` in your PATH (the STM32CubeIDE toolchain or the Arm GNU toolchain).
To use STM32CubeIDE instead, create an empty C project for STM32U031K8Ux and add `src/`,
`inc/`, `startup/`, `linker/` and `Drivers/CMSIS` to it.

**Debug connector CON1** (2 mm pitch): 1 GND, 2 SWDIO, 3 SWCLK, 4 NRST.
**Log connector CON5**: 1 UART_LOG (MCU TX), 2 GND. Use 115200 8N1, 3.0 V logic.

## What is on the board (read from the Altium schematics)

| Ref | Part | Connection to the MCU | Tested by |
|---|---|---|---|
| U1 | STM32U031K8U6 | | everything |
| U5 | TPS7A0230 3.0 V LDO (VBAT to +3) | VDDA, measured with VREFINT | `vdda` |
| U4 | TPS22860 load switch +3 to VDD_SW (OLED, I2C pull-ups, buzzer) | PA4 (R6 1M pull-down) | `vdd_sw` |
| U3 | TPS22860 load switch VBAT to R2/R3 divider | PA5 (R7 1M pull-down), PA6 = ADC1_IN10 | `vbat` |
| U7 | MCP73831 Li-ion charger, LD1 charge LED | STAT via R17/R16 to PB0 | `charger` |
| R18/R19 | VBUS_5V divider | PA9 | `charger` |
| J1 | USB-C (power only, CC 5.1k) | none | `charger` |
| U6 + J2 | BQ29700 + FDC6305N battery protection | none | (indirect, `vbat`) |
| U2 | RV-3028-C7 RTC, I2C 0x52 | PB6 SCL, PB7 SDA (R4/R5 4.7k to VDD_SW), INT to PA2 | `i2c_scan`, `rtc_id`, `rtc_tick`, `rtc_int` |
| BT1 | 1.5 V coin cell (top board) | RV-3028 VBACKUP | `rtc_id` (BSF flag) |
| Oled1 | SSD1306 30-pin OLED, 4-wire SPI (BS0..2 = GND) | PA7 MOSI, PB3 SCK, PB4 D/C, PB5 CS | `oled` |
| B1 | button BTN1 (top board) | PA0 = WKUP1 | `buttons`, `standby` |
| B2 | button BTN2 (top board) | PA15 | `buttons` |
| LS1 + Q1 | 4 kHz magnetic buzzer, DMG1012T driver | PA3 = TIM2_CH4 | `buzzer` |
| CON2/CON3 | board-to-board (SPI, BTN2 / RTC_1.5V, VDD_SW, BTN1) | | all of the above |

Unused MCU pins: PA1, PA8, PA11, PA12, PB1, PC14, PC15.

## Test sequence

At power-up the tests run in this order. Each one prints `PASS`, `FAIL`, `INFO` or `SKIP`.

1. **boot**: reset cause and wake-up source.
2. **vdda**: VDDA from VREFINT, expected 2.90 to 3.10 V.
3. **vdd_sw**: turns VDD_SW off and on and checks that SCL/SDA follow (they are pulled up from VDD_SW).
4. **vbat**: battery voltage through U3 and the divider, expected 3.0 to 4.35 V.
5. **charger**: USB present and STAT. Plug and unplug USB-C and run it again.
6. **i2c_scan**: only 0x52 should answer.
7. **rtc_id**: RV-3028 found, PORF/BSF flags. Sets the backup switchover (see below). On first power-up it sets the clock to the build time.
8. **rtc_tick**: the seconds count up, so the 32 kHz crystal is running.
9. **rtc_int**: a 2 s countdown pulls INT (PA2) low.
10. **oled**: full white, checkerboard, then text. Answer with BTN1 = yes or BTN2 = no.
11. **buttons**: press BTN1, then BTN2.
12. **buzzer**: three 4 kHz beeps and a 2 to 5 kHz sweep. Answer yes or no.

Then a summary appears, and after that a status screen with the clock, battery voltage and charger state.
On the status screen:

* **BTN1** starts the **standby** test. The OLED and VDD_SW turn off, the RTC is set to wake the
  board in 15 s, and the MCU enters Standby. Disconnect the debugger and measure the battery current
  now. The board wakes on the RTC or on BTN1 and reports which one woke it.
* **BTN2** runs all the tests again.

## Code layout

| File | What it does |
|---|---|
| `inc/board.h` | pin map and AF numbers, with the schematic net names |
| `src/sys.c` | HSI16 16 MHz clock, SysTick 1 ms, delays |
| `src/power.c` | GPIO setup, VDD_SW, battery/charger, buttons, wake reason, Standby |
| `src/log.c` | USART1 TX on PA10 (TX/RX swap) |
| `src/i2c.c`, `src/spi.c`, `src/adc.c`, `src/buzzer.c` | peripheral drivers |
| `src/rv3028.c` | RTC driver: time, countdown, date alarm, EEPROM backup config |
| `src/ssd1306.c`, `src/font5x7.c` | OLED driver, 1 KB frame buffer, 5x7 font |
| `src/fmt.c` | small `snprintf` (the newlib one would cost several KB) |
| `src/bringup.c` | the tests |
| `Drivers/CMSIS` | Arm CMSIS-Core and ST STM32U0 device headers (Apache-2.0) |

## Assumptions and things to check on the hardware

* **UART log on PA10.** PA10 is only USART1_RX in the AF table. The firmware swaps TX and RX
  (USART_CR2.SWAP) so it can transmit on PA10. PA9 stays free for 5V_DETECT.
* **No LSE crystal** on the MCU (PC14/PC15 are not connected). The RV-3028 keeps the time.
  The MCU runs from HSI16.
* **I2C pull-ups are on VDD_SW.** The RTC can only be reached while PA4 is high. This is fine for
  the product (INT still wakes the MCU with VDD_SW off), but every I2C access must turn VDD_SW on first.
* **No external pull-ups** on BTN1, BTN2 or RTC INT. The firmware uses the internal ones. In Standby
  it keeps them with PWR_PUCRA (PA0, PA2).
* **RV-3028 backup cell is 1.5 V.** Level switching mode needs VBACKUP above 2.0 V, so the firmware
  sets **direct switching mode** (BSM = 01) and turns the **trickle charger off** (TCE = 0, BT1 is
  not rechargeable). This is written to the RTC EEPROM once. Check the coin cell type: the RV-3028
  keeps time down to about 1.1 V.
* **OLED size** is taken to be 128x64 (the 30-pin SSD1306 footprint is also used for 128x32
  panels). If yours is 128x32, change `SSD1306_HEIGHT`. RES# comes from an RC network (R2/C3/D1),
  not from the MCU, so the panel only resets when VDD_SW is switched on.
* **Charger STAT** reads about 2.1 V when charging is done (VBAT through 100k/100k). That is right at
  the input-high threshold of a 3.0 V MCU. If `charger` reports the wrong state, read PB0 with
  ADC1_IN17 instead.
* **Connector comments.** CON1/CON2/CON3 on the bottom board have the comment
  "CON_1x6_2mm" but use 5-pin footprints. The netlist matches between the two boards.
* **Expected Standby current** with VDD_SW off: the RV-3028 (about 45 nA), the TPS7A02 LDO (about
  25 nA), the 1M pull-downs (0 when off) and the MCU in Standby with two pull-ups. The RV-3028
  INT line and the buttons are high in Standby, so their pull-ups draw no current.

## Notes for the final firmware

* The RV-3028 alarm compares minute, hour and date, but **not the month**. For a yearly wake-up,
  set a date alarm (`RV3028_SetDateAlarm`) for the birthday's day of month. The MCU then wakes
  once a month, checks the month and goes back to Standby if it is not the birthday month. Another
  option is the 1/60 Hz countdown timer (up to 4095 minutes).
* Wake-up sources in the product: WKUP4 (PA2, RTC INT) for the birthday, WKUP1 (PA0, BTN1) for the
  button. BTN2 (PA15) is not a wake-up pin, so it can only be read while the MCU is awake.
* `power_enter_standby()` already does the Standby entry with both wake-up pins and the pull-ups.
