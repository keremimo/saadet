/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* DAW mode on the SMK-37 (firmware/src/daw.c, docs/smk37-ux/daw-mode.html) on the host: < and > held switch it, the
 * render hands the notes over and stays silent; the scan's tick (daw_tick, here called by hand, 25 us apart) makes the
 * MIDI: the pads' eight banks with the MPC Sample's map and its wrap past 127, the SCALE bank, the PROG bank (Bank
 * Select and a program change a pad, set by holding it and turning K1, K2 and K3), the keys through the note
 * path (QNT, the arp) with no voice started, the knobs ABS and BINARY, the faders, the CC buttons, Start / Stop and the
 * clock, NOTE REPEAT, pressure; the pickers take the pads from the tick; a switch ends every note that went out; the
 * screens pass the lint; the settings come back from the store. Not the scan or the jack: those are the board's
 * (fm1-base's, tools/base_overlay.py), and nothing here measures latency on a unit. UI_PNG=dir saves the screens. */
#include <assert.h>
#define MELODEE_FLASH 1                            /* (the store: what DAW mode writes, and when) */
#include "ui_harness.c"

static int bad;
static uint32_t out[4096], nout;                   /* MIDI OUT since the last take: USB-MIDI packets */
static void drain(void)                            /* (the host's ring holds 64: kept here as it fills) */
{
    while (mo_r != mo_w) {
        if (nout < 4096u) out[nout++] = midi_out_q[mo_r % MQ];
        mo_r++;
    }
}
static void take(void)
{
    nout = 0;
    drain();
}
static uint32_t pk(uint32_t st, uint32_t d1, uint32_t d2) { return st >> 4 | st << 8 | d1 << 16 | d2 << 24; }
static uint32_t rt(uint32_t st) { return 0x0Fu | st << 8; }
static int has(uint32_t p)
{
    for (uint32_t i = 0; i < nout; i++)
        if (out[i] == p) return 1;
    return 0;
}
static uint32_t count(uint32_t p)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < nout; i++) n += out[i] == p;
    return n;
}
static uint32_t msgs(void)                         /* what went out but real time (the clock runs on) */
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < nout; i++) n += (out[i] & 0xFu) != 0xFu;
    return n;
}
static uint32_t notes_on(void)                     /* note-ons with a velocity */
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < nout; i++) n += (out[i] & 0xF00Fu) == 0x9009u && (out[i] >> 24);
    return n;
}
static daw_in_t in;
static void ticks(uint32_t n)                      /* the scan's tick n times, 25 us apart; MIDI OUT taken */
{
    nout = 0;
    for (uint32_t i = 0; i < n; i++) {
        host_ticks += 25u;
        daw_tick(&in);
        in.hit = 0;
        in.retrig = 0;
        for (uint32_t k = 0; k < 8u; k++) in.enc[k] = 0;
        drain();
    }
}
static void hit(uint32_t p, uint32_t vel) { in.pads |= 1u << p; in.hit |= 1u << p; in.pvel[p] = (uint8_t)vel; }
static void lift(uint32_t p) { in.pads &= ~(1u << p); }
static void lint(const char *where, const char *png)
{
    char w[64];
    snprintf(w, sizeof w, "DAW %s", where);
    bad |= check(w, lint_check(w) == 0u);
    ui_png(png);
}
static uint32_t stop_named(uint32_t p, const char *obj, const char *page)
{
    ui_place_t pl = place_of(p);
    for (uint32_t i = 0; i < pl.n; i++)
        if (str_eq(pl.stop[i].obj, obj) && str_eq(pl.stop[i].page, page)) return i;
    return 0;
}
static void arrows(void)                           /* < and > held for the HOLD time, then let go */
{
    smk_in.extra |= SMK_X_LEFT;
    frame();
    smk_in.extra |= SMK_X_RIGHT;
    frames(HOLD_MS[settings_hold % 4u] + 64u);
    smk_in.extra &= ~(uint32_t)SMK_X_ARROWS;
    frame();
}

int main(void)
{
    power_on();
    frames(2000);                                  /* (past the power-on check for DAW mode) */
    usb.config = 1;
    take();

    /* ---- the switch ---- */
    ui_open(PL_HOME);
    frame();
    {
        uint32_t preset = TSEL->preset;
        arrows();
        bad |= check("< and > held: DAW mode, kept for power-on before it starts", daw_req == 1u && settings_daw_on == 1u &&
                     persist_saved.favorites.factory[13][24] == 0xD5u && (persist_saved.favorites.factory[13][25] & 1u));
        bad |= check(".. the first arrow's sound step taken back", TSEL->preset == preset || !uix.br.on);
    }
    bad |= check(".. not yet the render's: the tick waits for it", (ticks(4), !daw_active && nout == 0u));
    bad |= check(".. the render hands over and is silent", daw_render() == 1 && daw_active == 1u);
    frames(2000);
    {   /* nothing is written while it is on: the settings wait, the store refuses, the state stays */
        uint32_t saved = syn_saved;
        settings_daw_keys = 2;
        settings_save();
        frames(5000);
        bad |= check("in DAW mode: a setting changed waits, nothing written", persist_pending != 0u &&
                     persist_saved.favorites.factory[13][26] == 1u && syn_saved == saved);
        bad |= check(".. the store refuses any write", st_save(OBJ_SETTINGS, &set_rec, sizeof set_rec.p) == -10);
        settings_daw_keys = 1;
    }
    bad |= check(".. the screen: DAW, the bank, its notes", lint_has("DAW") && lint_has("A") && lint_has("NOTES 36-51"));
    lint("home", "daw_home");

    /* ---- the pads: the MPC Sample's map ---- */
    ticks(2);                                      /* (the first tick sees where the buttons and faders stand) */
    settings_daw_bank = 1;                         /* B */
    hit(14u, 96u);                                 /* the bottom row's seventh: pad 07 */
    ticks(1);
    bad |= check("pad B07: note 58 on channel 10 at its velocity", has(pk(0x99, 58, 96)) && nout == 1u);
    lift(14u);
    ticks(1);
    bad |= check(".. let go: its note-off", has(pk(0x89, 58, 0)));
    settings_daw_bank = 5;                         /* F: 116..127, then 0..3 */
    hit(3u, 80u);                                  /* the top row's fourth: pad 12 */
    hit(4u, 80u);                                  /* pad 13: past 127, round to 0 */
    ticks(1);
    bad |= check("bank F: pad 12 is 127, pad 13 is 0", has(pk(0x99, 127, 80)) && has(pk(0x99, 0, 80)));
    lift(3u); lift(4u);
    ticks(1);
    settings_daw_bank = 7;                         /* H: 20..35, Saadet's own MPC mode's bank */
    hit(8u, 100u);                                 /* pad 01, bottom left */
    hit(7u, 100u);                                 /* pad 16, top right */
    ticks(1);
    bad |= check("bank H: pad 01 is 20, pad 16 is 35", has(pk(0x99, 20, 100)) && has(pk(0x99, 35, 100)));
    lift(8u); lift(7u);
    ticks(1);
    frames(32);
    lint("bank H", "daw_bank_h");

    /* ---- the SCALE bank: a degree a pad, pad 02 on DEG, on KEYS CH ---- */
    settings_daw_bank = DAW_SCALE;
    TSEL->p[P_SCALE] = 2;                          /* MIN */
    TSEL->p[P_ROOT] = 0;
    TSEL->p[P_MPCDEG] = 1;
    hit(9u, 90u);                                  /* pad 02: the root */
    hit(12u, 90u);                                 /* pad 05: the fourth degree, F */
    ticks(1);
    bad |= check("SCALE: pad 02 the root (C4), pad 05 F4, on channel 1", has(pk(0x90, 60, 90)) && has(pk(0x90, 65, 90)));
    lift(9u); lift(12u);
    ticks(1);
    frames(32);
    bad |= check(".. its screen names the scale", lint_has("SCALE"));
    lint("scale", "daw_scale");

    /* ---- the PROG bank: Bank Select and a program change a pad, each its own; held, K1 its program, K2 its channel
     * and K3 its bank ---- */
    settings_daw_bank = DAW_PROG;
    frames(32);
    bad |= check("PROG: its screen, the pads' programs 1..16", lint_has("PROGRAMS") && lint_has("16") &&
                 lint_has("HOLD: K1 PROG, K2 CH, K3 BANK"));
    lint("prog", "daw_prog");
    hit(8u, 90u);                                  /* pad 01: bank 0, program 1 (sent as 0), on KEYS CH */
    ticks(1);
    bad |= check("PROG: pad 01 sends CC 0 0, CC 32 0, then program 0 on KEYS CH, and only that", msgs() == 3u &&
                 out[0] == pk(0xB0, 0, 0) && out[1] == pk(0xB0, 32, 0) && out[2] == pk(0xC0, 0, 0));
    smk_in.pads = in.pads;                         /* (the bridge's, each pass) */
    frame();
    bad |= check(".. held: the knobs are the pad's, not the tick's", smk_daw_editing() && !daw.knobs);
    turn(EN_K1, 3);
    ticks(1);
    bad |= check(".. K1 +3: program 3 (shown 4), sent at once", settings_daw_prog[0] == 3u && has(pk(0xC0, 3, 0)) &&
                 msgs() == 3u && lint_has("CHANNEL") && lint_has("4") && lint_has("BANK"));
    lint("prog edit", "daw_prog_edit");
    turn(EN_K2, 2);
    ticks(1);
    bad |= check(".. K2 +2: channel 2, sent there", settings_daw_pch[0] == 2u && has(pk(0xC1, 3, 0)));
    turn(EN_K2, -5);
    ticks(1);
    bad |= check(".. K2 down past 1: KEYS CH again", settings_daw_pch[0] == 0u && has(pk(0xC0, 3, 0)) && lint_has("KEYS"));
    turn(EN_K1, -9);
    ticks(1);
    bad |= check(".. K1 down past 1: program 1, no further", settings_daw_prog[0] == 0u && has(pk(0xC0, 0, 0)));
    turn(EN_K1, 3);
    ticks(1);
    turn(EN_K3, 2);
    ticks(1);
    bad |= check(".. K3 +2: bank 2, CC 0 then CC 32 then the program, in that order", settings_daw_pbank[0] == 2u &&
                 msgs() == 3u && out[0] == pk(0xB0, 0, 0) && out[1] == pk(0xB0, 32, 2) && out[2] == pk(0xC0, 3, 0));
    lint("prog bank", "daw_prog_bank");
    turn(EN_K3, -5);
    ticks(1);
    bad |= check(".. K3 down past 0: bank 0, no further", settings_daw_pbank[0] == 0u && out[1] == pk(0xB0, 32, 0));
    settings_daw_pbank[0] = 16383;                 /* (the top: both halves 127) */
    turn(EN_K3, 1);
    ticks(1);
    bad |= check(".. the top, 16383: CC 0 127, CC 32 127, no further", settings_daw_pbank[0] == 16383u && msgs() == 0u);
    turn(EN_K3, -254);                             /* 16129 = 126 x 128 + 1 */
    ticks(1);
    bad |= check(".. 16129: CC 0 126, CC 32 1 (a receiver counts 16129 x 128 + 3)", settings_daw_pbank[0] == 16129u &&
                 out[0] == pk(0xB0, 0, 126) && out[1] == pk(0xB0, 32, 1) && out[2] == pk(0xC0, 3, 0));
    settings_daw_pbank[0] = 1;                     /* (bank 1, program 4: Melodee's preset 132) */
    turn(EN_K4, 1);
    ticks(1);
    bad |= check(".. K4: nothing (no CC while a pad is held)", msgs() == 0u && settings_daw_prog[0] == 3u);
    lift(8u);
    ticks(1);
    smk_in.pads = in.pads;
    frame();
    bad |= check(".. let go: nothing to end, the knobs the tick's again", msgs() == 0u && !smk_daw_editing() && daw.knobs);
    hit(12u, 90u);                                 /* pad 05: program 5 (sent as 4) */
    ticks(1);
    bad |= check("PROG: pad 05 sends bank 0 and program 4", has(pk(0xC0, 4, 0)) && has(pk(0xB0, 32, 0)) && msgs() == 3u);
    lift(12u);
    ticks(1);
    frames(32);
    bad |= check(".. the last sent shown", lint_has("PAD 05  PROG 5  CH 1"));
    hit(8u, 90u);
    ticks(1);
    bad |= check("PROG: pad 01 again, bank 1: CC 32 1 first", msgs() == 3u && out[0] == pk(0xB0, 0, 0) &&
                 out[1] == pk(0xB0, 32, 1) && out[2] == pk(0xC0, 3, 0));
    lift(8u);
    ticks(1);
    frames(32);
    bad |= check(".. shown with its bank (no room for the channel)", lint_has("PAD 01  BANK 1  PROG 4"));
    lint("prog sent bank", "daw_prog_sent_bank");
    settings_daw_prog[0] = 0;
    settings_daw_pbank[0] = 0;
    settings_daw_bank = 0;

    /* ---- the keys: the note path, no voice ---- */
    {
        uint32_t k = 11u + 5u;                     /* the keybed's 17th key from C3: E4 */
        in.keys |= 1ull << k; in.vel[k] = 100;
        ticks(1);
        bad |= check("a key: E4 on channel 1 at once", has(pk(0x90, 64, 100)));
        bad |= check(".. and no voice: the engines are off", gates() == 0u);
        in.keys &= ~(1ull << k);
        ticks(1);
        bad |= check(".. let go: its note-off", has(pk(0x80, 64, 0)));
        TSEL->p[P_QUANT] = Q_WHITE;                /* C minor on the white keys: E4 is the third degree, D#4 */
        in.keys |= 1ull << k;
        ticks(1);
        bad |= check("QNT WHITE: E4 sends D#4 (63), the engine's note", has(pk(0x90, 63, 100)));
        in.keys &= ~(1ull << k);
        ticks(1);
        in.keys |= 1ull << (k - 4u);               /* C4 + 0: a black key under WHITE is silent: C#4 */
        ticks(1);
        bad |= check(".. a black key: nothing", notes_on() == 0u);
        in.keys &= ~(1ull << (k - 4u));
        ticks(1);
        TSEL->p[P_QUANT] = Q_OFF;
        TSEL->p[P_AMODE] = 1;                      /* the arp: its notes go out, the key's do not */
        TSEL->p[P_ARATE] = 3;
        in.keys |= 1ull << k;
        ticks(1);
        {
            uint32_t first = notes_on();
            ticks(40000);                          /* a second */
            bad |= check("ARP: the key's note does not go, the arp's do", first <= 1u && notes_on() >= 4u &&
                         gates() == 0u);
        }
        in.keys &= ~(1ull << k);
        ticks(4000);
        TSEL->p[P_AMODE] = 0;
        ticks(8);
        frames(32);
        lint("after the arp", "daw_arp");
    }

    /* ---- the knobs, the faders ---- */
    daw.knobs = 1;
    in.enc[1] = 3;
    ticks(1);
    bad |= check("K2 ABS: CC 71 on CC CH, 64 + 3", has(pk(0xB0, 71, 67)));
    settings_daw_knobs = 1;
    in.enc[0] = -2;
    ticks(1);
    bad |= check("K1 BINARY: CC 70 at 64 - 2 (Binary offset)", has(pk(0xB0, 70, 62)));
    settings_daw_knobs = 0;
    settings_daw_kbank = 1;
    in.enc[7] = 1;
    ticks(1);
    bad |= check("KNOBS 2: K8 is CC 109", has(pk(0xB0, 109, 65)));
    settings_daw_kbank = 0;
    in.fader[0] = 96;
    ticks(1);
    bad |= check("fader 1: CC 28 = 96, where it stands", has(pk(0xB0, 28, 96)));
    frames(32);
    bad |= check(".. its card a moment", lint_has("CC 28"));
    lint("fader", "daw_fader");
    frames(2000);

    /* ---- the buttons ---- */
    in.btn |= 1u << DAW_BX_FX;
    ticks(1);
    bad |= check("FX down: CC 118 127", has(pk(0xB0, 118, 127)));
    in.btn &= ~(1u << DAW_BX_FX);
    ticks(1);
    bad |= check(".. up: CC 118 0", has(pk(0xB0, 118, 0)));
    song.g[G_BPM] = 120;
    song.g[G_CLOCK] = 0;
    in.btn |= 1u << DAW_BX_PLAY;
    ticks(1);
    bad |= check("SEQ PLAY: Start, then the first clock", out[0] == rt(0xFA) && has(rt(0xF8)));
    in.btn &= ~(1u << DAW_BX_PLAY);
    ticks(40000);                                  /* a second at 120: two beats, 48 clocks */
    bad |= check(".. the clock: 24 a beat (48 in a second at 120)", count(rt(0xF8)) >= 47u && count(rt(0xF8)) <= 49u);
    in.btn |= 1u << DAW_BX_PLAY;
    ticks(1);
    bad |= check("SEQ PLAY again: Stop", has(rt(0xFC)));
    in.btn &= ~(1u << DAW_BX_PLAY);
    settings_daw_clock = 0;
    ticks(40000);
    bad |= check("CLOCK OUT off: no clock", count(rt(0xF8)) == 0u);
    settings_daw_clock = 1;

    /* ---- NOTE REPEAT, pressure ---- */
    settings_daw_bank = 0;
    TSEL->p[P_ARATE] = 2;                          /* 1/16 (N_DIV: 1/4, 1/8, 1/16, 1/32 ..) */
    in.btn |= 1u << DAW_BX_REPEAT;
    hit(8u, 110u);                                 /* A01: 36 */
    ticks(1);
    ticks(40000);                                  /* a second at 120: eight sixteenths */
    bad |= check("NOTE REPEAT: the held pad again on each 1/16", count(pk(0x99, 36, 110)) >= 7u && count(pk(0x99, 36, 110)) <= 9u);
    in.btn &= ~(1u << DAW_BX_REPEAT);
    settings_daw_press = 1;
    in.press[8] = 40;
    ticks(1);
    bad |= check("pressure POLY: aftertouch on the pad's note", has(pk(0xA9, 36, 40)));
    lift(8u);
    ticks(1);
    settings_daw_press = 0;

    /* ---- a picker takes the pads from the tick ---- */
    smk_in.extra |= SMK_X_BOTH;
    frames(32);
    bad |= check("both BANK buttons: the pad banks, the pads the UI's", smk.pick == 3u && daw.ui_pads == 1u && !daw.knobs);
    lint("picker", "daw_pick_pads");
    hit(2u, 100u);
    ticks(1);
    bad |= check(".. a pad there plays nothing", nout == 0u);
    smk_in.pads = in.pads;
    smk_pads_poll();                               /* (the bridge's, each pass of the main loop) */
    frame();
    bad |= check(".. it picks bank C", settings_daw_bank == 2u);
    lift(2u);
    ticks(1);
    smk_in.pads = in.pads;
    smk_pads_poll();
    smk_in.extra &= ~(uint32_t)SMK_X_BOTH;
    frames(32);
    bad |= check(".. let go: the pads play again", smk.pick == 0u && daw.ui_pads == 0u);

    /* ---- GLOBAL > DAW ---- */
    {
        ui_place_t pl = place_of(PL_GLO);
        for (uint32_t i = 0; i < pl.n; i++)
            if (str_eq(pl.stop[i].page, "DAW") || str_eq(pl.stop[i].page, "DAW OUT") || str_eq(pl.stop[i].page, "LATENCY")) {
                char name[32];
                ui_open(PL_GLO);
                uix.stop[PL_GLO] = (uint8_t)i;
                frame();
                snprintf(name, sizeof name, "daw_global_%u", (unsigned)i);
                lint(pl.stop[i].page, name);
            }
        bad |= check("GLOBAL: the knobs are the UI's there", !daw.knobs);
        settings_daw_knobs = 1;                    /* KNOBS BINARY (64 + the step): the name fits its cell */
        ui_open(PL_GLO);
        uix.stop[PL_GLO] = (uint8_t)stop_named(PL_GLO, "", "DAW OUT");
        frame();
        bad |= check("GLOBAL > DAW OUT: KNOBS BINARY", lint_has("BINARY") && !lint_has("REL"));
        lint("knobs binary", "daw_global_binary");
        settings_daw_knobs = 0;
        ui_open(PL_HOME);
        frame();
    }

    /* ---- out again: every note ends ---- */
    bad |= check("the picker's pad chose C, and stayed", settings_daw_bank == 2u);
    settings_daw_bank = 0;
    hit(8u, 100u);
    ticks(1);
    take();
    arrows();
    take();
    bad |= check("< and > held again: out, a held pad's note ends", !daw_req && has(pk(0x89, 36, 0)));
    frames(500);
    bad |= check(".. the settings written once it is off: DAW off in the store", persist_pending == 0u &&
                 !(persist_saved.favorites.factory[13][25] & 1u));
    bad |= check(".. the render runs the notes again at once (the scan's tick is off)", !daw_active && daw_render() == 0);
    {   /* the store says off again: the bytes once written are written back (an Elite powered on in DAW mode, 2026-11-27) */
        static persist_t q;
        memset(&q, 0, sizeof q);
        settings_daw_stored = 0;
        settings_daw_on = 1;
        settings_export(&q);
        bad |= check(".. kept on: the store says on", q.favorites.factory[13][24] == 0xD5u && (q.favorites.factory[13][25] & 1u));
        settings_daw_on = 0;
        settings_export(&q);
        bad |= check(".. out again: the store says off", q.favorites.factory[13][24] == 0xD5u && !(q.favorites.factory[13][25] & 1u));
    }
    ticks(1);
    lift(8u);

    /* ---- power-on: back in DAW mode (AT BOOT LAST), unless < or > is held ---- */
    settings_daw_on = 1;
    smk.daw_booted = 0;
    smk_in.extra = SMK_X_LEFT;
    frame();
    bad |= check("power-on with < held: a synth, and DAW mode forgotten", !daw_req && settings_daw_on == 0u);
    smk_in.extra = 0;
    settings_daw_on = 1;
    smk.daw_booted = 0;
    frame();
    bad |= check("power-on, nothing held: DAW mode again", daw_req == 1u);
    arrows();
    frames(500);
    bad |= check(".. and out", !daw_req);

    /* ---- GLOBAL > DAW > MODE: K1 takes it in and out, as the arrows do ---- */
    ui_open(PL_GLO);
    uix.stop[PL_GLO] = (uint8_t)stop_named(PL_GLO, "", "DAW");
    frame();
    turn(EN_K1, 1);
    frames(200);
    bad |= check("GLOBAL > DAW > MODE up: DAW mode", daw_req == 1u);
    daw_render();
    ui_open(PL_GLO);
    frame();
    bad |= check(".. GLOBAL again: the knobs are the UI's", !daw.knobs && uix.place == PL_GLO && ui_stop(PL_GLO) == stop_named(PL_GLO, "", "DAW"));
    turn(EN_K1, -1);
    frames(200);
    bad |= check(".. MODE down: out", daw_req == 0u);
    ui_open(PL_HOME);
    frame();

    /* ---- GLOBAL > AUTOSAVE: K1 on its page, as a player sets it ---- */
    {
        uint32_t saved;
        ui_open(PL_GLO);
        uix.stop[PL_GLO] = (uint8_t)stop_named(PL_GLO, "", "AUTOSAVE");
        frame();
        bad |= check("GLOBAL > AUTOSAVE: its page", lint_has("AUTOSAVE") && lint_check("autosave page") == 0u);
        ui_png("global_autosave");
        frames(5000);
        saved = syn_saved;
        turn(EN_K1, -1);
        bad |= check(".. K1 down: OFF", settings_autosave == 0u);
        TSEL->p[P_LEVEL] = TSEL->p[P_LEVEL] > 50 ? 40 : 60;
        frames(5000);
        bad |= check("AUTOSAVE OFF: a rest saves no state", syn_saved == saved);
        turn(EN_K1, 1);
        frames(5000);
        bad |= check("AUTOSAVE ON: the next rest saves it", settings_autosave == 1u && syn_saved != saved);
        ui_open(PL_HOME);
        frame();
    }

    /* ---- the settings come back ---- */
    {
        static persist_t p;
        memset(&p, 0, sizeof p);
        settings_daw_keys = 3; settings_daw_pads = 11; settings_daw_cc = 5; settings_daw_knobs = 1; settings_daw_press = 2;
        settings_daw_clock = 0; settings_daw_rs = 0; settings_daw_boot = 1; settings_daw_bank = 8; settings_daw_kbank = 2;
        settings_daw_fbank = 1; settings_daw_on = 1;
        settings_export(&p);
        settings_daw_keys = 1; settings_daw_pads = 10; settings_daw_cc = 1; settings_daw_knobs = 0; settings_daw_press = 0;
        settings_daw_clock = 1; settings_daw_rs = 1; settings_daw_boot = 0; settings_daw_bank = 0; settings_daw_kbank = 0;
        settings_daw_fbank = 0; settings_daw_on = 0;
        settings_import(&p, (int)sizeof p);
        bad |= check("the store: every DAW setting back", settings_daw_keys == 3u && settings_daw_pads == 11u &&
                     settings_daw_cc == 5u && settings_daw_knobs == 1u && settings_daw_press == 2u && !settings_daw_clock &&
                     !settings_daw_rs && settings_daw_boot == 1u && settings_daw_bank == 8u && settings_daw_kbank == 2u &&
                     settings_daw_fbank == 1u && settings_daw_on == 1u);
        memset(p.favorites.factory[13] + 24, 0, 8);
        settings_import(&p, (int)sizeof p);
        bad |= check(".. a store without them: the defaults", settings_daw_keys == 1u && settings_daw_pads == 10u &&
                     settings_daw_clock == 1u && settings_daw_rs == 1u && !settings_daw_on);
    }
    {   /* the PROG bank's programs and channels, and the bank itself */
        static persist_t p;
        memset(&p, 0, sizeof p);
        memset(favorites.factory[13], 0xFF, 24);   /* (a store with something else there, as the store came: left alone
                                                    * at the defaults) */
        settings_daw_progs_stored = 0;
        settings_export(&p);
        memset(favorites.factory[13], 0, 24);
        bad |= check("PROG, defaults, never set: the store's bytes untouched", p.favorites.factory[13][0] == 0xFFu &&
                     p.favorites.factory[13][23] == 0xFFu && p.favorites.factory[13][30] != 0xD6u);
        settings_import(&p, (int)sizeof p);
        bad |= check(".. and read back as the defaults", settings_daw_prog[5] == 5u && settings_daw_pch[5] == 0u &&
                     !settings_daw_progs_stored);
        settings_daw_prog[0] = 3; settings_daw_pch[0] = 2;
        settings_daw_prog[15] = 127; settings_daw_pch[15] = 16;
        settings_daw_prog[6] = 64; settings_daw_pch[6] = 9;
        settings_daw_bank = DAW_PROG;
        settings_export(&p);
        settings_daw_prog[0] = 0; settings_daw_pch[0] = 0; settings_daw_prog[15] = 15; settings_daw_pch[15] = 0;
        settings_daw_prog[6] = 6; settings_daw_pch[6] = 0; settings_daw_bank = 0;
        settings_import(&p, (int)sizeof p);
        bad |= check("PROG: every pad's program and channel back, the bank too", settings_daw_prog[0] == 3u &&
                     settings_daw_pch[0] == 2u && settings_daw_prog[15] == 127u && settings_daw_pch[15] == 16u &&
                     settings_daw_prog[6] == 64u && settings_daw_pch[6] == 9u && settings_daw_prog[1] == 1u &&
                     settings_daw_pch[1] == 0u && settings_daw_bank == DAW_PROG);
        p.favorites.factory[13][16] |= 0x0Fu;      /* pad 01's channel 15 | 16 = 31: not ours */
        p.favorites.factory[13][0] |= 0x80u;
        settings_import(&p, (int)sizeof p);
        bad |= check(".. a channel past 16: the defaults", settings_daw_prog[0] == 0u && settings_daw_pch[0] == 0u &&
                     settings_daw_prog[15] == 15u);
        settings_daw_bank = 0;
    }
    {   /* the PROG bank's banks: row 4, two bytes a pad, tagged by their top bits */
        static persist_t p;
        memset(&p, 0, sizeof p);
        memset(favorites.factory[4], 0xFF, 32);    /* (an erased row: not ours, left alone) */
        settings_daw_pbanks_stored = 0;
        settings_export(&p);
        memset(favorites.factory[4], 0, 32);
        bad |= check("PROG banks, all 0, never set: the store's row 4 untouched", p.favorites.factory[4][0] == 0xFFu &&
                     p.favorites.factory[4][31] == 0xFFu);
        settings_import(&p, (int)sizeof p);
        bad |= check(".. and read back as 0", settings_daw_pbank[0] == 0u && settings_daw_pbank[15] == 0u &&
                     !settings_daw_pbanks_stored);
        settings_daw_pbank[0] = 1; settings_daw_pbank[6] = 16383; settings_daw_pbank[15] = 15360;
        settings_export(&p);
        bad |= check(".. bank 1 on pad 01: its low half first, tagged", p.favorites.factory[4][0] == 0x81u &&
                     p.favorites.factory[4][1] == 0u && p.favorites.factory[4][31] == 120u);
        settings_daw_pbank[0] = settings_daw_pbank[6] = settings_daw_pbank[15] = 0;
        settings_import(&p, (int)sizeof p);
        bad |= check(".. every pad's bank back", settings_daw_pbank[0] == 1u && settings_daw_pbank[6] == 16383u &&
                     settings_daw_pbank[15] == 15360u && settings_daw_pbank[1] == 0u && settings_daw_pbanks_stored);
        settings_daw_pbank[0] = settings_daw_pbank[6] = settings_daw_pbank[15] = 0;
        settings_export(&p);
        bad |= check(".. back to 0 once stored: written too", p.favorites.factory[4][0] == 0x80u &&
                     p.favorites.factory[4][13] == 0u && p.favorites.factory[4][12] == 0x80u);
        p.favorites.factory[4][3] |= 0x80u;        /* (a second byte with its top bit: not ours) */
        settings_daw_pbank[2] = 9;
        settings_import(&p, (int)sizeof p);
        bad |= check(".. a row not ours: every bank 0", settings_daw_pbank[2] == 0u && !settings_daw_pbanks_stored);
        memset(favorites.factory[4], 0, 32);
        settings_daw_pbanks_stored = 0;
    }
    printf(bad ? "DAW TEST FAILED\n" : "DAW test passed\n");
    return bad;
}
