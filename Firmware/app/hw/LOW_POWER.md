# Sleep current: budget and how to measure it

The device sleeps in STM32U031 **Shutdown** (`src/power.c`, `power_enter_shutdown()`).
Only BTN1 (PA0, WKUP1) and the RV-3028 INT (PA2, WKUP4) wake it. BTN2 and USB plug-in
cannot (PA15 and PA9 are not wake-up pins).

## What is on in Shutdown

| Part | State in Shutdown | Typical draw |
|---|---|---|
| STM32U031 (U1) | Shutdown, PA0/PA2 pull-ups held (no current while released) | 16 nA (datasheet, 25 °C, 3 V) |
| RV-3028 (U2) | timekeeping from +3 V, INT high, backup switch-over on (DSM), CLKOUT off | 95 nA (DSM) |
| TPS7A0230 LDO (U5) | always on, almost no load | 25 nA |
| TPS22860 x2 (U3, U4) | off (1M pull-downs R6, R7, plus PWR pull-downs) | a few nA |
| OLED, buzzer, I2C pull-ups, VBAT divider | unpowered (VDD_SW and U3 off) | 0 |
| MCP73831 charger (U7) | no USB: reverse leakage from VBAT | 0.25 µA typ, 2 µA max |
| BQ29700 protection (U6) | normal mode, always on | **4 µA typ**, 5.5 µA max |

The **+3 V domain** (MCU, RTC, LDO) is about **0.1 µA**, which meets the target.
The **whole board at the battery** is about **4.4 µA**, set almost entirely by the
battery protection IC (BQ29700), which the firmware cannot turn off. 4.4 µA is about
39 mAh a year, less than the cell's own self-discharge (a few % a month).

To get the board itself near 0.1 µA the protection IC would need a lower-current part
(a hardware change, not firmware).

## How to measure

You need an ammeter that reads nA to µA without its burden voltage resetting the board.
A Nordic PPK2 (ampere-meter mode), a Joulescope, or a µCurrent Gold into a multimeter all
work. A plain multimeter on its µA range also works for the static value: start it on the
mA range while the board is awake, then switch down once it sleeps.

1. Disconnect the ST-Link (SWD keeps parts of the debug logic powered) and USB.
2. Flash with `make flash-app`, then unplug the programmer and power-cycle.
3. **Whole board:** put the meter in series with the battery (between the cell and CON4).
   Expect about 4–5 µA.
4. **The +3 V domain only** (MCU + RTC + LDO, what the firmware controls): measure the
   current from the LDO output instead, e.g. lift the +3 V jumper or a 0 Ω link if the
   board has one, or power +3 V directly from the PPK2 at 3.0 V with the battery removed
   (the protection IC and charger are then out of the path). Expect about 0.1 µA.
5. Wait a couple of seconds after the goodnight animation for the reading to settle.
6. Press BTN1: the board should wake (current rises to mA), and fall back to the sleep
   value after the idle timeout.

If the reading is much higher than this:

* **About 75 µA:** a wake-up pin is held low (BTN1 stuck, or the RV-3028 INT still
  asserted because a flag was not cleared). The PA0/PA2 pull-ups are about 40 kΩ.
* **Hundreds of µA:** the MCU did not reach Shutdown (a debugger is attached, or a
  wake-up pin was active at entry; the firmware then resets and tries again).
* **About 1–2 mA:** VDD_SW (PA4) stayed on, so the OLED is still powered.

## Things the firmware does for the sleep current

* The RV-3028 leaves the factory with CLKOUT running at 32.768 kHz, which costs about 1 µA
  (C × V × f). The first `make settime` turns it off for good (EEPROM 35h: CLKOE = 0, FD = 111),
  together with the coin-cell switch-over (EEPROM 37h). Before that first run, expect about 1 µA
  more on the +3 V domain.
* A BTN1 held down when the device goes to sleep would keep WKUP1 low and draw 75 µA through
  the pull-up. The firmware then sleeps with BTN1 out of the wake-up pins and its pull-up off,
  and the RTC countdown wakes it once a minute to look again.
