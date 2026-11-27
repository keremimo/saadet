/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* Program change (docs/UI.md, Program change): Bank Select kept per channel and doing nothing alone; the place
 * (MSB x 128 + LSB) x 128 + the program, the user slots first, then the factory sounds in LIBRARY's order; IN CH part
 * A's, B CH part B's; a burst loads only its last; a note waits for its part's sound, in order; PC OUT sends a panel pick
 * as CC 0, CC 32 and the PC on the part's channel, and never a sound a program change loaded; the setting comes back
 * from the store; GLOBAL > MIDI shows it. UI_PNG=dir saves the MIDI page. */
#include <assert.h>
#define MELODEE_FLASH 1
#include "ui_harness.c"

static int bad;
static uint32_t out[512], nout;                    /* MIDI OUT since the last take: USB-MIDI packets */
static void take(void)
{
    nout = 0;
    while (mo_r != mo_w) {
        if (nout < 512u) out[nout++] = midi_out_q[mo_r % MQ];
        mo_r++;
    }
}
static uint32_t pk(uint32_t st, uint32_t d1, uint32_t d2) { return st >> 4 | st << 8 | d1 << 16 | d2 << 24; }
static void msg(uint32_t st, uint32_t d1, uint32_t d2) { midi_event(st & 0xF0u, st & 15u, d1, d2); }
static void pc(uint32_t ch, uint32_t msb, uint32_t lsb, uint32_t prog)   /* as Melodee sends it */
{
    msg(0xB0u | ch, 0, msb);
    msg(0xB0u | ch, 32, lsb);
    msg(0xC0u | ch, prog, 0);
}
static void queue(uint32_t st, uint32_t d1, uint32_t d2) { midi_enqueue(pk(st, d1, d2), 1u); }   /* (USB in) */
static void block(void) { int32_t o[CTL * 2]; mix_block(o, CTL); }
static void rest(uint32_t ms) { fm1_ms += ms; lib_pc_poll(fm1_ms); }
static int on(uint32_t tr, uint32_t eng, uint32_t idx)   /* part tr plays factory sound idx of eng */
{
    return trk[tr].user == 0u && trk[tr].eng_req == eng && trk[tr].preset == idx;
}
static uint32_t factory_n(void)                    /* the factory sounds, every engine one can pick */
{
    uint32_t n = 0;
    for (uint32_t e = 0; e < NENG_SHOWN; e++) n += ENGINES[eng_vis(e)]->npresets;
    return n;
}
static void ready(void)
{
    memset(nor, 255, sizeof nor);
    memset(&lib, 0, sizeof lib);
    memset(&uix, 0, sizeof uix); uix.held = PL_N; uix.hot = 4;
    boot_work.state = 0;
    power_on(); persist_boot();
    frames(800);
    usb.config = 1;
    settings_pc_out = 1;
    engine_load_of(TSEL, ENGI_FM6, 2);             /* U001: FM6's third */
    assert(up_store(0, "PLACE 0") == 0);
    engine_load_of(TSEL, ENGI_J106, 5);            /* U130: JUNO-106's sixth (bank 1, program 1, shown 2) */
    assert(up_store(129, "PLACE 129") == 0);
    engine_load_of(&trk[0], ENGI_PROPHET, 1);      /* (where part A starts) */
    engine_load_of(&trk[1], ENGI_PROPHET, 2);
    mi_r = mi_w = 0;
    take();
}

static void places(void)
{
    lib_item_t it;
    uint32_t n = factory_n(), place, okay = 1;
    ready();
    msg(0xB0, 0, 5);
    msg(0xB0, 32, 7);
    bad |= check("Bank Select alone asks for nothing", !midi_pc_want[0] && !midi_pc_want[1]);
    pc(0, 1, 2, 3);
    bad |= check("place = (MSB x 128 + LSB) x 128 + the program", midi_pc_want[0] == 16384u + 256u + 3u + 1u);
    bad |= check(".. not loaded in the audio path", on(0, ENGI_PROPHET, 1));
    rest(MIDI_PC_REST_MS);
    bad |= check(".. past the last sound: nothing loads", !midi_pc_want[0] && on(0, ENGI_PROPHET, 1));
    pc(0, 0, 1, 1);
    rest(MIDI_PC_REST_MS - 1u);
    bad |= check("bank 1, program 1: U130, once it has rested", on(0, ENGI_PROPHET, 1) && midi_pc_want[0] == 130u);
    rest(1);
    bad |= check(".. loaded", trk[0].user == 130u && trk[0].eng_req == ENGI_J106 && !midi_pc_want[0]);
    msg(0xC0, 0, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. the bank kept: program 0 is U129, empty: nothing loads", trk[0].user == 130u);
    pc(0, 0, 0, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check("bank 0, program 0: U001", trk[0].user == 1u && trk[0].eng_req == ENGI_FM6);
    msg(0xB1, 32, 1);                              /* (channel 2's bank: channel 1 keeps its own) */
    msg(0xC0, 1, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. a bank is the channel's own: program 1 of bank 0 is U002, empty", trk[0].user == 1u);
    pc(0, 0, 3, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check("bank 3, program 0: the first factory sound", on(0, eng_vis(0), 0));
    for (place = UP_SLOTS; place < UP_SLOTS + n; place++)
        okay &= lib_place_item(place, &it) && !it.user && lib_item_place(&it) == (int32_t)place;
    bad |= check("every factory sound has its own place, from 384 on, and back", okay && !lib_place_item(UP_SLOTS + n, &it));
    for (place = 0, okay = 1; place < UP_SLOTS; place++)
        okay &= lib_place_item(place, &it) == (place == 0u || place == 129u) &&
                (!lib_place_item(place, &it) || (it.user == 1u && lib_item_place(&it) == (int32_t)place));
    bad |= check("the user slots: their own number, the empty ones none", okay);
    it.user = 0; it.eng = ENGI_HYDRA; it.idx = 3;
    place = (uint32_t)lib_item_place(&it);
    pc(0, place >> 14, (place >> 7) & 127u, place & 127u);
    rest(MIDI_PC_REST_MS);
    bad |= check("a factory sound deep in the list by its place (HYDRA's fourth)", on(0, ENGI_HYDRA, 3));
    it.user = 2; it.eng = 0; it.idx = 0;
    bad |= check("a performance has no place", lib_item_place(&it) < 0);
}

static void parts(void)
{
    ready();
    song.g[G_PMODE] = PT_MULTI; song.g[G_PCH2] = 2; song.g[G_ROUTE] = 1;
    pc(1, 0, 1, 1);
    rest(MIDI_PC_REST_MS);
    bad |= check("MULTI: B CH picks part B's sound", trk[1].user == 130u && on(0, ENGI_PROPHET, 1));
    pc(0, 0, 0, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. IN CH part A's", trk[0].user == 1u && trk[1].user == 130u);
    pc(2, 0, 3, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. another channel: nothing", trk[0].user == 1u && trk[1].user == 130u && !midi_pc_want[0]);
    song.g[G_PMODE] = PT_LAYER;
    pc(1, 0, 3, 0);
    rest(MIDI_PC_REST_MS);
    bad |= check("LAYER: B CH part B's too", on(1, eng_vis(0), 0) && trk[0].user == 1u);
    song.g[G_PMODE] = PT_ONE;
    pc(1, 0, 1, 1);
    rest(MIDI_PC_REST_MS);
    bad |= check("one part: B CH is not IN CH, nothing", trk[0].user == 1u && !midi_pc_want[1]);
    song.g[G_ROUTE] = 0;
    pc(1, 0, 1, 1);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. IN CH OMNI: any channel picks part A's", trk[0].user == 130u);
}

static void burst(void)
{
    uint32_t i, still = 1;
    ready();
    for (i = 0; i < 20u; i++) {                    /* a knob sending a program change a step, 5 ms apart */
        pc(0, 0, 3, i);
        rest(5);
        still &= on(0, ENGI_PROPHET, 1);
    }
    bad |= check("a burst: nothing loads while it runs", still);
    rest(MIDI_PC_REST_MS);
    bad |= check(".. then only its last", on(0, eng_vis(0), 19) && !midi_pc_want[0]);
    pc(0, 0, 3, 30);
    rest(MIDI_PC_REST_MS + 10u);
    pc(0, 0, 3, 31);
    rest(MIDI_PC_REST_MS + 10u);
    bad |= check("two apart: each loads", on(0, eng_vis(0), 31));
}

static void note_waits(void)
{
    ready();
    queue(0xB0, 0, 0); queue(0xB0, 32, 1); queue(0xC0, 1, 0); queue(0x90, 60, 100);
    block();
    bad |= check("a note after a program change waits for the sound", !midi_held_count(0) && midi_pc_want[0] == 130u &&
                 midi_pc_hurry && mi_r + 1u == mi_w);
    lib_pc_poll(fm1_ms);                           /* (no rest: the note asked for it) */
    bad |= check(".. which loads at once", trk[0].user == 130u && !midi_pc_hurry);
    block();
    bad |= check(".. then the note plays, on it", midi_held_count(0) == 1u && mi_r == mi_w);
    queue(0x80, 60, 0); block();
    queue(0xC0, 0, 0); queue(0x90, 62, 100);
    block();
    bad |= check("a main loop that does not come: the note waits", !midi_held_count(0));
    fm1_ms += MIDI_PC_WAIT_MS;
    block();
    bad |= check(".. MIDI_PC_WAIT_MS at most, then plays on the sound there is", midi_held_count(0) == 1u &&
                 trk[0].user == 130u);
    queue(0x80, 62, 0); block();
    queue(0xB0, 0, 0); queue(0xB0, 32, 0); queue(0xC0, 0, 0);
    block();
    bad |= check(".. CCs and the program change pass: only a note waits", mi_r == mi_w && midi_pc_want[0] == 1u);
}

static void sending(void)
{
    lib_item_t it;
    ready();
    song.g[G_DRUMCH] = 3;                          /* OUT CH 3 */
    assert(lib_place_item(129, &it));
    lib_load(&it);
    take();
    bad |= check("PC OUT: a pick sends CC 0, CC 32, then the program change on OUT CH", nout == 3u &&
                 out[0] == pk(0xB2, 0, 0) && out[1] == pk(0xB2, 32, 1) && out[2] == pk(0xC2, 1, 0) && trk[0].user == 130u);
    assert(lib_place_item(UP_SLOTS + 200u, &it));
    lib_load(&it);
    take();
    bad |= check(".. a factory sound by its place (584: bank 4, program 72)", nout == 3u && out[0] == pk(0xB2, 0, 0) &&
                 out[1] == pk(0xB2, 32, 4) && out[2] == pk(0xC2, 72, 0));
    song.g[G_PMODE] = PT_MULTI; song.g[G_PCH2] = 5;
    track_select(1);
    assert(lib_place_item(0, &it));
    lib_load(&it);
    take();
    bad |= check(".. part B's on B CH", nout == 3u && out[2] == pk(0xC4, 0, 0) && trk[1].user == 1u);
    track_select(0);
    song.g[G_PMODE] = PT_ONE;
    it.user = 2; it.eng = 0; it.idx = 0;
    lib_pc_send(0, &it);
    take();
    bad |= check(".. a performance: nothing", nout == 0u);
    settings_pc_out = 0;
    assert(lib_place_item(0, &it));
    lib_load(&it);
    take();
    bad |= check(".. PC OUT off: nothing", nout == 0u && trk[0].user == 1u);
    settings_pc_out = 1;
    pc(0, 0, 1, 1);
    rest(MIDI_PC_REST_MS);
    take();
    bad |= check("a sound a program change loaded never goes back out", trk[0].user == 130u && nout == 0u);
    ui_open(PL_LIB);                               /* the panel's own path: LIBRARY's USER list, K1, at rest */
    uix.stop[PL_LIB] = LIB_USER;
    frame();
    lib.at[LIB_USER] = 1;                          /* (U130) */
    turn(EN_K1, -1);
    frames(LOAD_MS + 100u);
    take();
    bad |= check("LIBRARY: K1 to U001, at rest: loaded and sent", trk[0].user == 1u && nout == 3u &&
                 out[2] == pk(0xC2, 0, 0));
#ifdef SAADET_SMK37
    daw_req = 1;
    pc(0, 0, 1, 1);
    rest(MIDI_PC_REST_MS);
    lib_load(&it);
    take();
    bad |= check("DAW mode: nothing loads by program change, nothing goes out", trk[0].user == 1u && nout == 0u &&
                 !midi_pc_want[0]);
    daw_req = 0;
#endif
}

static void settings_and_page(void)
{
    static persist_t p;
    ui_place_t pl;
    uint32_t i;
    ready();
    settings_pc_out = 0;
    settings_export(&p);
    bad |= check("PC OUT off: kept tagged", p.favorites.factory[15][26] == PC_OUT_OFF_TAG);
    settings_pc_out = 1;
    settings_import(&p, (int)sizeof p);
    bad |= check(".. and read back", settings_pc_out == 0u);
    p.favorites.factory[15][26] = 0xA1u;           /* (Melodee's retired USB audio byte) */
    settings_import(&p, (int)sizeof p);
    bad |= check(".. a store from before it: ON", settings_pc_out == 1u);
    settings_export(&p);
    bad |= check(".. ON leaves a byte not ours as it came", p.favorites.factory[15][26] == 0xA1u);
    p.favorites.factory[15][26] = PC_OUT_OFF_TAG;
    settings_import(&p, (int)sizeof p);
    settings_pc_out = 1;                           /* (turned ON again) */
    settings_export(&p);
    bad |= check(".. turned ON again: its own tag cleared", p.favorites.factory[15][26] == 0u);
    ui_open(PL_GLO);
    pl = place_of(PL_GLO);
    for (i = 0; i < pl.n && !str_eq(pl.stop[i].page, "MIDI"); i++)
        ;
    uix.stop[PL_GLO] = (uint8_t)i;
    frame();
    bad |= check("GLOBAL > MIDI: K4 PC OUT, ON", i < pl.n && lint_has("PC OUT") && lint_has("ON"));
    bad |= check(".. the page passes the lint", lint_check("midi pc out") == 0u);
    ui_png("midi_pc_out");
}

int main(void)
{
    places();
    parts();
    burst();
    note_waits();
    sending();
    settings_and_page();
    printf(bad ? "PROGRAM CHANGE TEST FAILED\n" : "Program change test passed\n");
    return bad;
}
