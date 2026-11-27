/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* DAW mode's part of the board layer on the host (tools/base_overlay.py smk37_daw): the overlaid scan (bsp
 * boards/smk37/fm1_input.h, its registers a plain array, the rows, the converter and the clock simulated in
 * tests/smk_base_stub) and the TRS jack's queues (device/midi_trs_out.c, the UART simulated). The scan at 40 kHz judges a
 * key on the tick its second contact's column is read, keeps its velocity's units, lets it go in two frames, takes a
 * button on its first closed reading; the converter's turns read the pads first, every 1 ms, hold the mux address
 * through a conversion and slow down if the converter does; a pad hit sounds at its peak; a fader follows at once. The
 * jack sends real time between any bytes, notes before controllers, a controller's latest value only, and running status.
 * What it is not: the hardware's timing (the rows' settling, the converter's real time, the UART), only a unit shows it.
 * tests/run_smk37_tests.sh builds it from the overlaid base. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fm1_adc.h"
static volatile uint32_t sim_regs[16384];          /* the absolute registers the scan writes (the chain's SPI, the LEDs) */
static volatile uint32_t *sim_reg(uint32_t a) { return &sim_regs[(a >> 2) & 16383u]; }
#define FM1_SR_LATCH_TRACE() sim_latch(fm1__sr_word_ram)
#define FM1_INPUT_TRIM 0
#include "fm1_input.h"
#define RING_PUBLISH() ((void)0)
#include "midi_trs_out.c"

static int fails;
static void want(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

/* ---- the matrix: cells closed (column << 4 | row), seen by the tick that reads their column ---- */
static uint8_t sim_closed[16];
static void close_cell(uint32_t c) { sim_closed[c >> 4] |= (uint8_t)(1u << (c & 15u)); }
static void open_cell(uint32_t c) { sim_closed[c >> 4] &= (uint8_t)~(1u << (c & 15u)); }
static void rows_for(uint32_t col)
{
    static const uint8_t PA_BIT[5] = {2, 5, 6, 7, 9}, PH_BIT[3] = {6, 8, 9};
    uint32_t r = sim_closed[col & 15u], a = 0xFFFFFFFFu, h = 0xFFFFFFFFu, i;
    for (i = 0; i < 5u; i++)
        if ((r >> i) & 1u) a &= ~(1u << PA_BIT[i]);
    for (i = 0; i < 3u; i++)
        if ((r >> (5u + i)) & 1u) h &= ~(1u << PH_BIT[i]);
    FM1_PR(FM1_PA, FM1_IN) = a;
    FM1_PR(FM1_PH, FM1_IN) = h;
}
static uint32_t tick_us(void) { return fm1_daw ? 25u : 100u; }
static void tick(void)                             /* one TIMER5 tick: the scan, then the jack */
{
    rows_for(fm1__tick_col);
    fm1_input_tick();
    trs_out_tick();
    sim_ticks += tick_us() * FM1_TICKS_PER_US;
}
static void run_us(uint32_t us) { for (uint32_t t = 0; t < us; t += tick_us()) tick(); }
static int held(uint32_t k) { return (int)fm1__key_held(k); }
/* ticks from closing key k's second contact (its first held 3 ms before) to its note, and its velocity */
static uint32_t strike(uint32_t k, uint32_t *vel)
{
    uint32_t n = 0;
    close_cell(FM1_KEY_C1[k]);
    run_us(3000);
    close_cell(FM1_KEY_C2[k]);
    while (!held(k) && n < 100u) { tick(); n++; }
    *vel = fm1_in.key_vel[k];
    return n;
}
static uint32_t lift(uint32_t k)                   /* ticks from both contacts opening to the key's release */
{
    uint32_t n = 0;
    open_cell(FM1_KEY_C1[k]);
    open_cell(FM1_KEY_C2[k]);
    while (held(k) && n < 400u) { tick(); n++; }
    return n;
}

static void scan_tests(void)
{
    uint32_t vel_n, vel_d, n, i, k = 12u, b = 0u, p, prev;
    fm1_input_init();
    fm1_an.con = (uint16_t)FM1_ADC_CON(5, 4);
    for (i = 0; i < 8u; i++)
        sim_an[0][i] = sim_an[1][i] = 100u;      /* the pads at rest */
    for (i = 0; i < 4u; i++)
        sim_an[2][i] = 400u;
    run_us(20000);

    printf("the keys\n");
    n = strike(k, &vel_n);
    want("normal scan: the note at a frame's end, up to two frames after the contact (32 ticks of 100 us)",
         n <= 32u && held(k));
    lift(k);
    run_us(5000);
    fm1_daw = 1;
    run_us(5000);
    n = strike(k, &vel_d);
    want("DAW scan: the note within a frame of 16 ticks of 25 us (0.4 ms)", n <= 16u && held(k));
    want(".. on the tick that read its second contact's column", fm1__tick_col == ((FM1_KEY_C2[k] >> 4) + 1u) % 16u);
    {   /* 3 ms between the contacts: the stock's 0.1 ms units, 30 give or take a DAW frame (4) */
        uint32_t hi = fm1__curve(0x3FFu - (10u + 26u), fm1_curve_key[k]), lo = fm1__curve(0x3FFu - (10u + 34u), fm1_curve_key[k]);
        want(".. its velocity from the time between the contacts, in the stock's units", vel_d >= lo && vel_d <= hi);
        (void)vel_n;
    }
    n = lift(k);
    want("DAW scan: let go in two frames (0.8 ms) and a column's wait", n >= 8u && n <= 48u);
    for (k = 0; k < FM1_NKEY37; k++) {          /* every key: its note within a frame */
        uint32_t v;
        if (strike(k, &v) > 16u || !held(k)) break;
        lift(k);
        run_us(2000);
    }
    want("DAW scan: every one of the 37 keys sounds within a frame", k == FM1_NKEY37);

    printf("the buttons\n");
    close_cell(FM1_BTN[b]);
    for (n = 0; !(fm1_in.buttons & 1u) && n < 100u; n++) tick();
    want("DAW scan: a button on its first closed reading (a frame at most)", n <= 16u);
    open_cell(FM1_BTN[b]);
    run_us(2000);
    want(".. its bounce ignored: open 2 ms, still down", fm1_in.buttons & 1u);
    run_us(6000);
    want(".. open 5.2 ms: up", !(fm1_in.buttons & 1u));

    printf("the converter\n");
    sim_an_moved = 0;
    prev = sim_an_n;
    run_us(100000);
    want("DAW: a conversion every 50 us (2000 in 100 ms)", sim_an_n - prev >= 1990u && sim_an_n - prev <= 2010u);
    want(".. the mux address held through every conversion", sim_an_moved == 0u);
    want(".. none late", fm1_an.timeouts == 0u);
    p = FM1_ADC_PAD_OF[2];                         /* mux A, address 2: a top pad */
    sim_an[0][2] = 600u;
    for (n = 0; !(fm1_in.pads & (1u << p)) && n < 400u; n++) tick();
    want("DAW: a pad hit sounds within 3 ms (its readings 1 ms apart, the peak or the third)", n * 25u <= 3000u);
    want(".. its velocity the peak's, through its curve", fm1_in.pad_vel[p] == fm1__curve(600u, fm1_curve_pad[p]));
    sim_an[0][2] = 100u;
    run_us(10000);
    want(".. let go", !(fm1_in.pads & (1u << p)));
    sim_an[0][3] = 700u;                           /* a hit that falls at once: sounds at its second reading */
    p = FM1_ADC_PAD_OF[3];
    for (n = 0; !(fm1_in.pads & (1u << p)) && n < 400u; n++) {
        tick();
        if (fm1_in.pst[p] == 1u) sim_an[0][3] = 300u;
    }
    want(".. a hit that falls: at the next reading (2 ms at most)", n * 25u <= 2000u && fm1_in.pad_vel[p] == fm1__curve(700u, fm1_curve_pad[p]));
    sim_an[0][3] = 100u;
    run_us(10000);
    i = FM1_ADC_FADER_OF[1];
    sim_an[2][1] = 808u;                           /* mux C address 1: a fader, to 101 */
    for (n = 0; fm1_in.fader[i] != 101u && n < 800u; n++) tick();
    want("DAW: a fader follows a move within two readings (4 ms), no smoother", n * 25u <= 4500u);
    sim_an[2][1] = 816u;                           /* one step up, the same way: it passes */
    run_us(8000);
    want(".. one step on the same way passes the dead band", fm1_in.fader[i] == 102u);
    sim_conv_us = 60u;                             /* a converter slower than 50 us */
    run_us(20000);
    prev = sim_an_n;
    sim_an_moved = 0;
    run_us(100000);
    want("DAW: a slow converter: a turn every 100 us after the first late one", fm1__daw_conv == 4u &&
         sim_an_n - prev >= 990u && sim_an_n - prev <= 1010u && sim_an_moved == 0u);
    sim_conv_us = 40u;
    fm1_daw = 0;
    sim_an_moved = 0;
    run_us(50000);
    want("normal scan again: the address held there too", sim_an_moved == 0u);
}

/* ---- the jack ---- */
static uint32_t pkt(uint32_t st, uint32_t d1, uint32_t d2) { return st >> 4 | st << 8 | d1 << 16 | d2 << 24; }
static void drain(void) { for (uint32_t i = 0; i < 4000u; i++) { trs_out_tick(); sim_ticks += 25u * FM1_TICKS_PER_US; } }
static int bytes_are(const uint8_t *b, uint32_t n)
{
    if (sim_ntx != n) { printf("    (%u bytes:", (unsigned)sim_ntx); for (uint32_t i = 0; i < sim_ntx; i++) printf(" %02X", sim_tx[i]); printf(")\n"); return 0; }
    return !memcmp(sim_tx, b, n);
}
static void trs_tests(void)
{
    static const uint8_t RS[] = {0xF8, 0x90, 0x3C, 0x64, 0x40, 0x64, 0x3C, 0x00, 0xB0, 0x40, 0x7F, 0x46, 0x14};
    static const uint8_t FULL[] = {0x90, 0x3C, 0x64, 0x90, 0x40, 0x64, 0x80, 0x3C, 0x00, 0xB0, 0x46, 0x14};
    printf("the TRS jack\n");
    fm1_daw = 1;
    plat_trs_running(1);
    sim_ntx = 0;
    trs_lat_n = 0;
    trs_out_put(pkt(0x90, 60, 100));
    trs_out_put(pkt(0xB0, 70, 10));
    trs_out_put(pkt(0xB0, 70, 20));                /* the same controller again: its latest value only */
    trs_out_put(pkt(0x90, 64, 100));
    trs_out_put(0x0Fu | 0xF8u << 8);               /* real time */
    trs_out_put(pkt(0x80, 60, 0));
    trs_out_put(pkt(0xB0, 64, 127));               /* the pedal: in order with the notes */
    drain();
    want("real time first; the notes, then the pedal, in order; the controller's latest last; running status, a note-off "
         "as a note-on at 0", bytes_are(RS, sizeof RS));
    want(".. five messages timed from the queue to their last byte", trs_lat_n == 5u);
    sim_ntx = 0;
    plat_trs_running(0);
    trs_out_put(pkt(0x90, 60, 100));
    trs_out_put(pkt(0xB0, 70, 20));
    trs_out_put(pkt(0x90, 64, 100));
    trs_out_put(pkt(0x80, 60, 0));
    drain();
    want("running status off: every status, a note-off as it is", bytes_are(FULL, sizeof FULL));
    plat_trs_running(1);
    sim_ntx = 0;
    for (uint32_t v = 0; v < 128u; v++)            /* a fader swept while a note waits behind it */
        trs_out_put(pkt(0xB0, 28, v));
    trs_out_put(pkt(0x90, 60, 100));
    drain();
    want("a fader sweep: one message, and the note goes first", sim_ntx == 6u && sim_tx[0] == 0x90 && sim_tx[5] == 127u);
    sim_ntx = 0;
    trs_out_put(pkt(0x90, 60, 100));
    for (uint32_t i = 0; i < 3u; i++) { trs_out_tick(); sim_ticks += 25u * FM1_TICKS_PER_US; }
    trs_out_put(0x0Fu | 0xF8u << 8);               /* a clock while a note is on the wire: between its bytes */
    drain();
    want("a clock between a note's bytes, at once", sim_ntx == 4u && sim_tx[0] == 0x90 && sim_tx[1] == 0xF8);
}

int main(void)
{
    scan_tests();
    trs_tests();
    printf(fails ? "SMK BASE DAW TEST FAILED\n" : "smk base DAW test passed\n");
    return fails != 0;
}
