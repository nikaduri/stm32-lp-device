/**
 * @file    main.c
 * @brief   Birthday device bring-up firmware entry point.
 *          Register level (CMSIS headers only, no HAL, no CubeMX).
 */
#include "board.h"
#include "sys.h"
#include "power.h"
#include "buzzer.h"
#include "bringup.h"

int main(void)
{
  sys_clock_init();     /* HSI16, SysTick 1 ms */
  board_gpio_init();    /* rails off, OLED CS high, buttons/RTC INT pulled up */
  buzzer_init();        /* PA3 low: Q1 off */
  bringup_run();        /* never returns */
}

/* Any fault: park with the load switches off. */
void HardFault_Handler(void)
{
  GPIOA->BRR = (1UL << VDD_SW_EN_PIN) | (1UL << VBAT_MEAS_EN_PIN);
  for (;;) { }
}
