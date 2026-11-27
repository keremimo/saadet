/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* (tests/smk_base_daw_test.c) the converter: a conversion takes sim_conv_us; it reads the reading the test set for the
 * mux and the address latched when it started. The board's tables as the board has them (bsp boards/smk37/fm1_adc.h) */
#pragma once
#include <stdint.h>
#include "fm1_gpio.h"
#include "fm1_time.h"
enum { FM1_ADC_MUX_A = 1, FM1_ADC_MUX_C = 2, FM1_ADC_MUX_B = 8 };
#define FM1_ADC_CON(div, delay) ((uint32_t)((div) & 7u) | 8u | ((uint32_t)((delay) & 15u) << 12))
#define FM1_ADC_CON_SDK FM1_ADC_CON(6, 15)
static const uint8_t FM1_ADC_PAD_OF[8] = {1, 2, 3, 0, 4, 7, 5, 6};
static const uint8_t FM1_ADC_FADER_OF[4] = {1, 2, 3, 0};
enum { FM1_ADC_C_PITCH = 4, FM1_ADC_C_MOD = 5, FM1_ADC_C_PEDAL = 6, FM1_ADC_C_BATT = 7 };
static uint32_t sim_conv_us = 40u;                /* a conversion's time (the stock setting's ~40 us) */
static uint16_t sim_an[3][8];                      /* the readings: mux A, B, C by address */
static uint32_t sim_latched, sim_an_t0, sim_an_n, sim_an_moved;   /* the word latched last; a conversion's start; how
                                                                   * many; latches that moved its address mid-way */
static uint8_t sim_an_busy, sim_an_mux, sim_an_addr;
static void fm1_adc_init(void) {}
static void fm1_adc_start(uint32_t ch, uint32_t con)
{
    (void)con;
    sim_an_busy = 1;
    sim_an_t0 = sim_ticks;
    sim_an_mux = (uint8_t)(ch == FM1_ADC_MUX_A ? 0u : ch == FM1_ADC_MUX_B ? 1u : 2u);
    sim_an_addr = (uint8_t)((sim_latched >> 3) & 7u);
    sim_an_n++;
}
static inline int fm1_adc_done(void) { return sim_an_busy && sim_ticks - sim_an_t0 >= sim_conv_us * FM1_TICKS_PER_US; }
static inline uint32_t fm1_adc_take(void) { sim_an_busy = 0; return sim_an[sim_an_mux][sim_an_addr]; }
static inline void fm1_adc_abort(void) { sim_an_busy = 0; }
static inline void sim_latch(uint32_t w)           /* (FM1_SR_LATCH_TRACE) */
{
    if (sim_an_busy && ((w >> 3) & 7u) != sim_an_addr)
        sim_an_moved++;
    sim_latched = w;
}
