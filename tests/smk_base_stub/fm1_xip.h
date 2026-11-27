/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* (tests/smk_base_daw_test.c) no factory record: the stock default curves */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
static const uint8_t sim_xip[64];
FM1_INLINE const uint8_t *fm1_xip_ptr(uint32_t off) { (void)off; return sim_xip; }
