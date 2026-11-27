/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* (tests/smk_base_daw_test.c) UART1's TX: a byte takes 320 us at 31,250 baud; the bytes kept */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
#include "fm1_time.h"
static uint8_t sim_tx[4096];
static uint32_t sim_ntx, sim_tx_t;
FM1_INLINE void fm1_uart1_tx_init(void) {}
FM1_INLINE int fm1_uart1_tx_ready(void) { return !sim_ntx || sim_ticks - sim_tx_t >= 320u * FM1_TICKS_PER_US; }
FM1_INLINE void fm1_uart1_tx_byte(uint8_t b)
{
    if (sim_ntx < sizeof sim_tx) sim_tx[sim_ntx++] = b;
    sim_tx_t = sim_ticks;
}
