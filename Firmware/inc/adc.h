/**
 * @file    adc.h
 * @brief   Register-level ADC1: single software-triggered conversions,
 *          12-bit, 160.5-cycle sampling (high-impedance VBAT divider).
 */
#ifndef ADC_H
#define ADC_H

#include <stdint.h>

#define ADC_CH_VREFINT 12U

void     adc_init(void);       /* regulator on, calibrate, enable */
void     adc_deinit(void);     /* disable, regulator off (for low power) */
uint16_t adc_read(uint32_t channel, uint32_t samples);   /* averaged raw value, 0 on error */
uint32_t adc_vdda_mv(void);    /* VDDA from VREFINT and its factory calibration */
uint32_t adc_raw_to_mv(uint32_t raw, uint32_t vdda_mv);

#endif /* ADC_H */
