/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* (tests/smk_base_daw_test.c) TIMER4's 24 MHz count, moved by the test */
#pragma once
#include <stdint.h>
#define FM1_TICKS_PER_US 24u
static uint32_t sim_ticks;
static inline uint32_t fm1_ticks(void) { return sim_ticks; }
