/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* The SMK-37's own controls (docs/SMK37_UX.md): knob and fader banks, the 16 pads and their lights, the bank picker, the
 * header's tag, a fader's pickup. A bank is four existing fields, so a bank's edit is a knob's edit: the editor and the
 * native SysEx see it the same way. Included by ui.c. The pads never double the keybed: where you play they are chords,
 * where you choose a sound they are sounds; a held button lends them to what it lists.
 *
 * smk_in is what the bridge reads each pass (platform/instrument.c; the host tests fill it themselves), smk_pad_out what
 * the pads show. Pads 0..7 are the top row, 8..15 the bottom, left to right. */
/* BK_KNOBS8 is the knobs' alone: all eight, K5..K8 too (MASTER, SELECT, ALGORITHM and PRESETS give way), and last, so
 * the faders' banks are the eight before it */
enum { BK_PAGE, BK_MACROS, BK_FILTER, BK_ENV, BK_LFO, BK_ARP, BK_CHORD, BK_MIX, BK_KNOBS8, BK_N };
static const char *const BK_NAME[BK_N] = {"PAGE", "MACROS", "FILTER", "ENV", "LFO", "ARP", "CHORD", "MIX", "8 KNOBS"};
enum { PM_CHORDS, PM_SOUNDS, PM_FAVS, PM_PARTS, PM_N };   /* the pad bank */
static const char *const PM_NAME[PM_N] = {"CHORDS", "SOUNDS", "FAVS", "PARTS"};
/* what the pads are this moment */
enum { PMAP_CHORDS, PMAP_SOUNDS, PMAP_PICK, PMAP_WAIT, PMAP_LIST, PMAP_FAVS, PMAP_PIANO, PMAP_NAME, PMAP_PARTS, PMAP_DAW };
enum { PS_OFF, PS_ON, PS_FILLED, PS_ACTIVE, PS_WAIT, PS_NONE };
#define SMK_X_KBANK 1u
#define SMK_X_FBANK 2u
#define SMK_X_BOTH (SMK_X_KBANK | SMK_X_FBANK)
#define SMK_X_LEFT 4u
#define SMK_X_RIGHT 8u
#define SMK_STRIP_MS 1500u                         /* a bank's cards after a turn on HOME, a fader's anywhere */
#define SMK_NAME_MS 1000u                          /* SAVE's letters: another tap this soon cycles the same letter */
#define SMK_X_ARROWS (SMK_X_LEFT | SMK_X_RIGHT)
#define SMK_TINT_DAW 255u                          /* a pad in DAW mode's colour (smk_rgb) */
#define T_DAW (ux.mono ? T_ENG(0) : (uint16_t)0xFAF5u)   /* DAW mode's pink (255, 92, 168): no engine's */
#include "daw.c"
static void smk_daw_pick_step(int32_t d);

static struct {
    uint32_t extra, pads, pads_hit;                /* the four buttons, the pads down, hit since the last pass */
    uint8_t vel[16], press[16], fader[4];
    int32_t k5;                                    /* K5's detents while the 8 KNOBS bank has it (smk_k5_lent) */
} smk_in;
static uint32_t smk_pad_out[16];                   /* 0xRRGGBB */
static uint32_t smk_led_extra;                     /* the four buttons' LEDs (SMK_X_*), bit 4 PLAY's red */
static struct {
    uint8_t kbank, fbank, pick, pick_sel, pad_both, pad_tap, pad_was, picked, fader_hot, pad_key[16], name_pad, name_i, mom_n, mom_back, last_ok;
    int16_t seen[4], mom_v[4];
    ui_field_t mom_f[4];
    uint8_t last[4];
    uint32_t pads_was, extra_was, bank_t[2], pad_t, fader_t, fader_t0, name_t, snd_t, master_was;
    uint8_t bank_tap[2];
    struct { uint8_t eng, now; } snd[16];
    uint16_t snd_page;
    uint8_t snd_src;
    uint8_t arrows, arrows_done, daw_booted;       /* < and > down together; the switch made; DAW mode at power-on */
    int8_t arrow_d;                                /* the last arrow's step, taken back when the other joins it */
    uint32_t arrows_t, arrow_t, daw_fseq, daw_fader_t, daw_kseq, daw_knob_t, daw_lat_t;
    uint32_t daw_edit_t;                           /* DAW mode's PROG: K1, K2 or K3 turned last (fm1_ms | 1), for its card */
    uint8_t daw_edit_k;
} smk = {.fbank = BK_ENV, .snd_src = 255u, .master_was = 0xFFFFFFFFu};

static void vm_col_of(vm_col_t *c, const ui_field_t *f);   /* ui.c */

/* ----------------------------------------------------------- the banks --- */
static const ui_stop_t *smk_stop(const ui_stop_t *s, uint32_t n, const char *obj, const char *page)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (str_eq(s[i].obj, obj) && str_eq(s[i].page, page))
            return &s[i];
    return 0;
}
/* the operator EDIT shows, or the first: FM6's ENV bank follows it */
static uint32_t smk_fm6_op(void)
{
    uint32_t s = uix.stop[PL_EDIT];
    return s >= 1u && s <= 36u ? (s - 1u) / 6u : 0u;
}
/* field i of a bank (0..3; 0..7 on 8 KNOBS), for the sound playing; 0: the engine has nothing there */
static const ui_field_t *smk_bank_field(uint32_t bank, uint32_t i)
{
    static ui_field_t f;
    const ui_stop_t *st = 0;
    uint32_t e = eng_tint(TSEL->eng_req);
    if (bank == BK_KNOBS8)
        return &HOME_F[e][i & 7u];
    i &= 3u;
    switch (bank) {
    case BK_MACROS: return home_field(i);
    case BK_FILTER:
        st = e == 0u ? smk_stop(ST_EDIT_P5, NELEM(ST_EDIT_P5), "FILTER", "CUTOFF") :
             e == 2u ? smk_stop(ST_EDIT_CZ, NELEM(ST_EDIT_CZ), "LINE 1", "WAVES") :
             e == 3u ? smk_stop(ST_EDIT_J106, NELEM(ST_EDIT_J106), "VCF", "CUTOFF") :
             e == 4u ? smk_stop(ST_EDIT_HY, NELEM(ST_EDIT_HY), "FILTER 1", "CUTOFF") :
#if SAADET_PPG
             e == 5u ? smk_stop(ST_EDIT_PPG, NELEM(ST_EDIT_PPG), "FILTER", "LOW-PASS") :
#endif
             0;
        break;
    case BK_ENV:
        if (e == 1u) {
            f = (ui_field_t){FK_FM6OP, (uint8_t)(FP_R1 + i), 0, (uint8_t)smk_fm6_op()};
            return &f;
        }
        st = e == 0u ? smk_stop(ST_ENV_P5, NELEM(ST_ENV_P5), "AMP ENV", "SHAPE") :
             e == 2u ? smk_stop(ST_ENV_CZ, NELEM(ST_ENV_CZ), "DCA 1", "RATES 1-4") :
             e == 3u ? smk_stop(ST_ENV_J106, NELEM(ST_ENV_J106), "ENV", "SHAPE") :
#if SAADET_PPG
             e == 5u ? smk_stop(ST_ENV_PPG, NELEM(ST_ENV_PPG), "ENV 2", "SHAPE") :   /* (the loudness's, as P5's AMP ENV) */
#endif
             smk_stop(ST_ENV_HY, NELEM(ST_ENV_HY), "ENV 1", "SHAPE");
        break;
    case BK_LFO: st = e == 0u ? &ST_LFO_P5[0] : e == 1u ? &ST_LFO_FM6[0] : e == 2u ? &ST_LFO_CZ[0] : e == 3u ? &ST_LFO_J106[0] :
#if SAADET_PPG
                      e == 5u ? &ST_LFO_PPG[0] :
#endif
                      &ST_LFO_HY[0]; break;
    case BK_ARP: st = &ST_ARP[0]; break;
    case BK_CHORD: st = &ST_SEQ[0]; break;
    case BK_MIX: {
        static const ui_field_t MIX[4] = {FT(P_LEVEL, "LEVEL"), FT(P_PAN, "PAN"), FT(P_SPRD, "SPREAD"), FD(DEV_MASTER, "MASTER")};
        return &MIX[i];
    }
    }
    return st ? &st->f[i] : 0;
}
static int smk_bank_has(uint32_t bank) { return bank == BK_PAGE || smk_bank_field(bank, 0) != 0; }
/* a bank the knobs (w 0) or the faders (1) can take */
static int smk_bank_ok(uint32_t w, uint32_t bank) { return bank < (w ? BK_KNOBS8 : BK_N) && smk_bank_has(bank); }
static uint32_t smk_bank_next(uint32_t w, uint32_t b, int32_t dir)
{
    uint32_t i, n = w ? BK_KNOBS8 : BK_N;
    for (i = 0; i < n; i++) {
        b = (uint32_t)((int32_t)b + dir + (int32_t)n) % n;
        if (smk_bank_ok(w, b))
            break;
    }
    return b;
}
/* the settings, the library and SAVE keep their own four: what they edit is not the sound */
static int smk_place_banked(void) { return uix.place != PL_LIB && uix.place != PL_SAVE && uix.place != PL_GLO; }
/* HOME plays, so the bank stays there. A page you open shows its own four, or its controls could not be reached: the bank
 * takes over only when it is chosen on that page, until the page changes */
static int smk_knob_banked(void)
{
    return smk.kbank != BK_PAGE && smk_place_banked() && !uix.br.on && (uix.place == PL_HOME || smk_knob_here);
}
static const ui_field_t *smk_knob_field(uint32_t k)
{
    static const ui_field_t none = F0;
    const ui_field_t *f = k < 4u || smk.kbank == BK_KNOBS8 ? smk_bank_field(smk.kbank, k) : 0;
    return f ? f : &none;
}
/* the 8 KNOBS bank, on: K5..K8 are the sound's (ui_input), and the board lends K5 (platform/instrument.c) */
static int smk_knobs8(void) { return smk.kbank == BK_KNOBS8 && smk_knob_banked(); }
/* DAW mode's PROG bank: a pad held on HOME, its program on K1 and its channel on K2 (every knob the UI's meanwhile) */
static int smk_daw_editing(void)
{
    uint32_t p = daw.prog_pad;
    return daw_req && settings_daw_bank % DAW_BANKS == DAW_PROG && p < 16u && ((smk_in.pads >> p) & 1u) &&
           uix.place == PL_HOME && !smk.pick && !uix.br.on && !(uix.held < PL_N && uix.reveal);
}
static int smk_k5_lent(void) { return daw_req ? daw.knobs || smk_daw_editing() : smk_knobs8(); }   /* (DAW mode: K5 is a
                                                                                                    * CC knob) */
/* the held PROG pad: K1 its program, K2 its channel (KEYS, 1..16), K3 its bank (0..16383: quick turns go further) */
static void smk_daw_edit(uint32_t k, int32_t s)
{
    uint32_t p = daw.prog_pad & 15u, i = daw_pad_num(p) - 1u, dt = fm1_ms - (smk.daw_edit_t & ~1u);
    int32_t v, quick = smk.daw_edit_k == k && smk.daw_edit_t;
    if (k > 2u)
        return;
    if (k == 0u) {
        v = clamp((int32_t)settings_daw_prog[i] + s * (quick && dt < 60u ? 4 : 1), 0, 127);
        if (v != settings_daw_prog[i]) settings_daw_prog[i] = (uint8_t)v; else v = -1;
    } else if (k == 1u) {
        v = clamp((int32_t)settings_daw_pch[i] + s, 0, 16);
        if (v != settings_daw_pch[i]) settings_daw_pch[i] = (uint8_t)v; else v = -1;
    } else {
        v = clamp((int32_t)settings_daw_pbank[i] + s * (quick && dt < 25u ? 16 : quick && dt < 60u ? 4 : 1), 0, 16383);
        if (v != settings_daw_pbank[i]) settings_daw_pbank[i] = (uint16_t)v; else v = -1;
    }
    smk.daw_edit_t = fm1_ms | 1u;
    smk.daw_edit_k = (uint8_t)k;
    if (v < 0)
        return;
    fm1_irq_off();                                 /* (the tick sends it: it alone writes MIDI in this mode) */
    daw.prog_send |= 1u << p;
    fm1_irq_on();
    settings_save();                               /* (once DAW mode is off: nothing is written in it) */
}
/* the pad bank. HOME's is the player's and stays, saved when the buttons let go; on a page it lasts until the page changes */
static void smk_pad_bank(uint32_t m)
{
    smk.pick_sel = (uint8_t)m;
    smk.pad_tap = 0;
    if (uix.place == PL_HOME) settings_pad_bank = (uint8_t)m;
    else smk_pad_here = (uint8_t)(m + 1u);
    smk.snd_t = 0;
    ui_say("PADS ", PM_NAME[m]);
}
/* a turn goes to the picker while it is up (K1 walks it): 1 = taken */
static int smk_knob_taken(uint32_t k, int32_t s)
{
    smk.fader_t = 0;                               /* (the strip is the knobs' again) */
    if (smk_daw_editing()) {                       /* DAW mode's PROG: a held pad's program, channel and bank */
        smk_daw_edit(k, s);
        return 1;
    }
    if (!smk.pick)
        return 0;
    if (daw_req) {                                 /* DAW mode's pickers: K1 walks them */
        if (!k)
            smk_daw_pick_step(s > 0 ? 1 : -1);
        return 1;
    }
    if (smk.pick == 3u) {
        if (!k)
            smk_pad_bank((smk.pick_sel + (s > 0 ? 1u : PM_N - 1u)) % PM_N);
        return 1;
    }
    if (!k)
        smk.pick_sel = (uint8_t)smk_bank_next(smk.pick - 1u, smk.pick_sel, s > 0 ? 1 : -1);
    if (smk.pick == 1u) { smk.kbank = smk.pick_sel; smk_knob_here = 1; } else smk.fbank = smk.pick_sel;
    smk.picked = 0;
    return 1;
}
static int smk_faders_up(void) { return smk.fader_t && fm1_ms - (smk.fader_t & ~1u) < SMK_STRIP_MS; }
/* ------------------------------------------------------------- DAW mode --- */
static void smk_daw_say(uint32_t w)              /* a bank chosen: 0 the knobs', 1 the faders', 2 the pads' */
{
    char n[8];
    if (w == 2u) {
        uint32_t b = settings_daw_bank % DAW_BANKS;
        n[0] = DAW_BANK_LETTER[b];
        n[1] = 0;
        ui_say("PADS ", b == DAW_SCALE ? "SCALE" : b == DAW_PROG ? "PROG" : n);
        return;
    }
    fmt_int(n, (int32_t)(w ? settings_daw_fbank : settings_daw_kbank) + 1);
    ui_say(w ? "FADERS " : "KNOBS ", n);
}
static void smk_daw_bank(uint32_t b)             /* the pads' bank: A..H, SCALE, PROG */
{
    settings_daw_bank = (uint8_t)(b % DAW_BANKS);
    smk.pick_sel = settings_daw_bank;
    smk.pad_tap = 0;                               /* (picked: letting the buttons go is no tap) */
    smk_daw_say(2u);
}
static void smk_daw_pick_step(int32_t d)        /* a picker up: the next or the one before */
{
    if (smk.pick == 3u)
        smk_daw_bank((settings_daw_bank + (d > 0 ? 1u : DAW_BANKS - 1u)) % DAW_BANKS);
    else if (smk.pick == 1u)
        smk.pick_sel = settings_daw_kbank = (uint8_t)((settings_daw_kbank + (d > 0 ? 1u : DAW_KBANKS - 1u)) % DAW_KBANKS);
    else if (smk.pick == 2u)
        smk.pick_sel = settings_daw_fbank = (uint8_t)((settings_daw_fbank + (d > 0 ? 1u : DAW_FBANKS - 1u)) % DAW_FBANKS);
}
static int smk_daw_faders_up(void) { return smk.daw_fader_t && fm1_ms - (smk.daw_fader_t & ~1u) < SMK_STRIP_MS; }
/* the DAW pads' bank, a pad's note, from the core: the screen's and the lights' */
static void smk_daw_view(ui_vm_t *v);

/* a field set to a value: a knob's steps, so ranges, enums and everything a knob's edit does apply */
static void smk_field_to(const ui_field_t *f, int32_t target)
{
    uint32_t n;
    for (n = 0; n < 32u; n++) {
        int32_t cur = field_get(f);
        if (cur == target || !field_step(f, target - cur))
            break;
    }
}

/* ---------------------------------------------------------- the faders --- */
static const ui_field_t *smk_fader_field(uint32_t i)
{
    static const ui_field_t none = F0;
    const ui_field_t *f;
    if (smk.fbank == BK_PAGE) {                    /* the page's four, on a page of the sound */
        if (!smk_place_banked())
            return &none;
        f = uix.place == PL_HOME ? home_field(i) : &place_of(uix.place).stop[ui_stop(uix.place)].f[i];
    } else {
        f = smk_bank_field(smk.fbank, i);
    }
    return f ? f : &none;
}
static int32_t smk_fader_value(const ui_field_t *f)   /* its value as 0..127, -1: nothing there */
{
    const param_desc_t *d = field_desc(f);
    if (!d || d->max <= d->min)
        return -1;
    return (field_get(f) - d->min) * 127 / (d->max - d->min);
}
/* NOTE REPEAT held: a fader's edit lasts as long as the button */
static void smk_momentary_take(const ui_field_t *f)
{
    uint32_t i;
    if (!(fm1_in.buttons & ui_btn_bit(B_LFO)))
        return;
    if (uix.held == PL_LFO) {
        uix.jumped = 1;                            /* (the release turns no page, shows no list) */
        if (!smk.mom_n && uix.held_new)
            smk.mom_back = (uint8_t)(smk_place_before + 1u);
    }
    for (i = 0; i < smk.mom_n; i++)
        if (smk.mom_f[i].kind == f->kind && smk.mom_f[i].id == f->id && smk.mom_f[i].sub == f->sub)
            return;
    if (smk.mom_n < 4u) {
        smk.mom_f[smk.mom_n] = *f;
        smk.mom_v[smk.mom_n++] = (int16_t)field_get(f);
    }
}
static void smk_momentary_poll(void)
{
    uint32_t i, back = smk.mom_back;
    if (!smk.mom_n || (fm1_in.buttons & ui_btn_bit(B_LFO)))
        return;
    for (i = 0; i < smk.mom_n; i++)
        smk_field_to(&smk.mom_f[i], smk.mom_v[i]);
    smk.mom_n = smk.mom_back = 0;
    if (back)
        ui_open(back - 1u);
}
/* A fader is away after anything moves its value under it (a bank, a load, a knob, the editor): it takes over crossing the
 * value or coming next to it, and never jumps there. */
static void smk_faders(void)
{
    uint32_t i;
    if (!smk.fader_t0)                             /* the clock is running long before the first call */
        smk.fader_t0 = fm1_ms | 1u;
    if (fm1_ms - (smk.fader_t0 & ~1u) < 1000u) {   /* (the first readings settle: a fader stands where it stands) */
        for (i = 0; i < 4u; i++)
            smk.last[i] = smk_in.fader[i];
        return;
    }
    for (i = 0; i < 4u; i++) {
        int32_t v = smk_in.fader[i], prev = smk.last[i], moved = v != prev;
        const ui_field_t *f = smk_fader_field(i);
        const param_desc_t *d = field_desc(f);
        int32_t cur = smk_fader_value(f);
        smk.last[i] = (uint8_t)v;
        if (cur != smk.seen[i]) {
            smk.seen[i] = (int16_t)cur;
            smk.picked &= (uint8_t)~(1u << i);
        }
        if (moved) {
            smk.fader_t = fm1_ms | 1u;
            smk.fader_hot = (uint8_t)i;
        }
        if (!moved || cur < 0)
            continue;
        if (!((smk.picked >> i) & 1u)) {
            if ((prev - cur) * (v - cur) > 0 && v - cur != 1 && cur - v != 1)
                continue;
            smk.picked |= (uint8_t)(1u << i);
        }
        smk_momentary_take(f);
        smk_field_to(f, d->min + (d->max - d->min) * v / 127);
        smk.seen[i] = (int16_t)smk_fader_value(f);
    }
}

/* ------------------------------------------------------------ the pads --- */
static uint32_t smk_mode_auto(void) { return uix.place == PL_LIB ? PM_SOUNDS : PM_CHORDS; }
static uint32_t smk_mode_now(void)
{
    if (uix.place == PL_HOME)
        return settings_pad_bank % PM_N;
    return smk_pad_here ? smk_pad_here - 1u : smk_mode_auto();
}
static uint32_t smk_map(void)
{
    if (smk.pick)
        return PMAP_PICK;
    if (sx_staged() || lib.deleting || lib.erase || uix.erasing)
        return PMAP_WAIT;
    if (uix.held < PL_N && uix.reveal)
        return uix.held == PL_HOME ? PMAP_FAVS : uix.held == PL_SCL ? PMAP_PIANO : PMAP_LIST;
    if (uix.place == PL_SAVE)
        return PMAP_NAME;
    if (daw_req)
        return PMAP_DAW;                           /* (the scan's tick plays them: daw.c) */
    return smk_mode_now() == PM_CHORDS ? PMAP_CHORDS : smk_mode_now() == PM_PARTS ? PMAP_PARTS : PMAP_SOUNDS;
}
/* the PARTS pads. Top row: the two parts, then the four modes on the right. Bottom row: the first eight performances */
#define SMK_PART_MODE0 4u
static int smk_pads_sounds(void) { return smk_mode_now() == PM_SOUNDS || smk_mode_now() == PM_FAVS; }
/* the sounds on the pads: FAVS the favourites; in LIBRARY the list it has open; elsewhere the engine's own */
static uint32_t smk_list(void)
{
    uint32_t s;
    if (smk_mode_now() == PM_FAVS)
        return LIB_FAV;
    if (uix.place != PL_LIB)
        for (s = LIB_P5; s < LIB_PERF; s++)
            if (lib_engine(s) == (uint32_t)TSEL->eng_req)
                return s;
    return ui_stop(PL_LIB);
}
static const char *const SMK_LETTERS[16] = {"ABC", "DEF", "GHI", "JKL", "MNO", "PQR", "STU", "VWX", "YZ", "123", "456", "789",
                                            "0.#", "&+/", "-", " "};   /* (every one of ui_lib.c LIB_CHARS) */
static void smk_name_tap(uint32_t p)
{
    const char *g = SMK_LETTERS[p & 15u];
    uint32_t n = str_len(g), i = p == smk.name_pad && fm1_ms - smk.name_t < SMK_NAME_MS ? (smk.name_i + 1u) % n : 0u;
    if (str_len(lib.name) <= lib.cursor) {
        lib.name[lib.cursor] = ' ';
        lib.name[lib.cursor + 1u] = 0;
    }
    lib.name[lib.cursor] = g[i];
    lib.edited = 1;
    smk.name_pad = (uint8_t)p;
    smk.name_i = (uint8_t)i;
    smk.name_t = fm1_ms;
}
/* the piano of SCALE held: the pitch class of a pad, -1 none */
static int32_t smk_piano_pc(uint32_t p)
{
    static const int8_t PC[16] = {0, 2, 4, 5, 7, 9, 11, 0, 1, 3, -1, 6, 8, 10, -1, 1};
    return PC[p & 15u];
}
static void smk_pad_down(uint32_t p, uint32_t vel)
{
    uint32_t map = smk_map();
    smk.pad_key[p] = 0;
    switch (map) {
    case PMAP_CHORDS:
        if (p < 8u) {
            static const ui_field_t CH = FT(P_CHRD, "CHORD");
            const param_desc_t *d = field_desc(&CH);
            smk_field_to(&CH, (int32_t)p);
            if (d && uix.place != PL_SEQ) ui_say("CHORD ", N_CHRD[p]);
        } else {
            uint32_t k = KB_PAD0 + p - 8u;
            smk.pad_key[p] = (uint8_t)k;
            sd_kb_vel[k] = (uint8_t)(vel ? vel : 1u);
            fm1_irq_off();
            sd_kb_pads |= KB_BIT(k);
            fm1_irq_on();
        }
        break;
    case PMAP_SOUNDS: {
        uint32_t src = smk_list(), n = lib_count(src), idx = (n ? lib.at[src] % n : 0u) / 16u * 16u + p;
        lib_item_t it;
        if (idx < n && lib_item(src, idx, &it)) {
            lib.at[src] = (uint16_t)idx;
            lib.pending = 0;
            lib_load(&it);
            smk.snd_t = 0;
        }
        break;
    }
    case PMAP_PICK:
        if (daw_req) {                             /* DAW mode: the top row A..H, the next pads SCALE and PROG; the knobs'
                                                    * four, the faders' two */
            if (smk.pick == 3u && p < DAW_BANKS)
                smk_daw_bank(p);
            else if (smk.pick == 1u && p < DAW_KBANKS)
                smk.pick_sel = settings_daw_kbank = (uint8_t)p;
            else if (smk.pick == 2u && p < DAW_FBANKS)
                smk.pick_sel = settings_daw_fbank = (uint8_t)p;
        } else if (smk.pick == 3u) {
            if (p < PM_N)
                smk_pad_bank(p);
        } else if (smk_bank_ok(smk.pick - 1u, p)) {
            smk.pick_sel = (uint8_t)p;
            if (smk.pick == 1u) { smk.kbank = (uint8_t)p; smk_knob_here = 1; } else smk.fbank = (uint8_t)p;
            smk.picked = 0;
        }
        break;
    case PMAP_LIST: {
        uint8_t s[KB_LIST];
        uint32_t cur, n = held_entries(uix.held, s, &cur);
        if (p < n) {
            uix.stop[uix.held] = s[p];
            ui_open(uix.held);
            uix.jumped = 1;
        }
        break;
    }
    case PMAP_FAVS: {
        lib_item_t it;
        if (lib_item(LIB_FAV, p, &it)) {
            lib_load(&it);
            uix.jumped = 1;
            smk.snd_t = 0;
        }
        break;
    }
    case PMAP_PIANO: {
        static const ui_field_t ROOT = FT(P_ROOT, "ROOT");
        int32_t pc = smk_piano_pc(p);
        if (pc >= 0) {
            smk_field_to(&ROOT, pc);
            uix.jumped = 1;
        }
        break;
    }
    case PMAP_NAME:
        smk_name_tap(p);
        break;
    case PMAP_PARTS:
        if (p < NPART) {
            if (p < trk_n()) {
                track_select(p);
                ui_say("PART ", N_PART[p]);
            }
        } else if (p >= SMK_PART_MODE0 && p < SMK_PART_MODE0 + PT_N) {
            song.g[G_PMODE] = (int16_t)(p - SMK_PART_MODE0);
            ui_say("PARTS ", N_PMODE[p - SMK_PART_MODE0]);
        } else if (p >= 8u && perf_used(p - 8u)) {
            char n[PERF_NAME];
            perf_load(p - 8u);
            perf_name(p - 8u, n);
            ui_message(n);
        }
        break;
    default:                                       /* PMAP_WAIT: the question is the button's */
        break;
    }
}
static void smk_pad_up(uint32_t p)                 /* a pad lets go of what it pressed, whatever the pads are now */
{
    if (smk.pad_key[p]) {
        fm1_irq_off();
        sd_kb_pads &= ~KB_BIT(smk.pad_key[p]);
        fm1_irq_on();
        smk.pad_key[p] = 0;
    }
}
/* every pass, from the bridge: a pad struck plays now, not at the next frame */
static void smk_pads_poll(void)
{
    uint32_t hit = daw_req ? daw_take_ui_hits() : smk_in.pads_hit, up = smk.pads_was & ~smk_in.pads & ~hit, p;
    smk_in.pads_hit = 0;
    for (p = 0; p < 16u; p++) {
        if ((up >> p) & 1u)
            smk_pad_up(p);
        if ((hit >> p) & 1u)
            smk_pad_down(p, smk_in.vel[p]);
    }
    smk.pads_was = smk_in.pads | hit;
    for (p = 0; p < 8u; p++)
        sd_kb_press[p] = smk_in.press[8u + p];
}

/* ---------------------------------------------------- the four buttons --- */
static void smk_bank_apply(uint32_t which, uint32_t b)
{
    if (which) smk.fbank = (uint8_t)b; else { smk.kbank = (uint8_t)b; smk_knob_here = 1; }
    smk.picked = 0;
    ui_say(which ? "FADERS " : "KNOBS ", BK_NAME[b]);
}
static void smk_arrow(int32_t d)                 /* < or >: one step */
{
    if (daw_req) {                                 /* DAW mode: the pads' bank, A..H and round */
        uint32_t b = settings_daw_bank % DAW_BANKS;
        smk_daw_bank(b >= 8u ? (d > 0 ? 0u : 7u) : (b + (d > 0 ? 1u : 7u)) % 8u);
        return;
    }
    if (smk_pads_sounds() && !uix.br.on) {         /* the next 16 sounds; the chosen one follows, nothing loads */
        uint32_t src = smk_list(), n = lib_count(src), at = n ? lib.at[src] % n : 0u;
        if (n) {
            int32_t to = (int32_t)(at / 16u) * 16 + d * 16;
            lib.at[src] = (uint16_t)(to < 0 ? (n - 1u) / 16u * 16u : (uint32_t)to >= n ? 0u : (uint32_t)to);
            smk.snd_t = 0;
        }
    } else if (uix.place == PL_HOME || uix.br.on) {
        browse_turn(0, d);
    } else {
        ui_turn_page(uix.place, d);
    }
}
/* DAW mode's BANK buttons: KNOB BANK the knobs' four banks, FADER BANK the faders' two, both the pads' ten (A..H, SCALE,
 * PROG).
 * As ever: a tap the next, held the picker (on the screen and the pads), < > walk a held one */
static void smk_daw_buttons(uint32_t x, uint32_t hit, uint32_t gone, int32_t d, uint32_t now, uint32_t hold)
{
    uint32_t w;
    if (!smk.pad_both && (x & SMK_X_BOTH) == SMK_X_BOTH) {
        smk.pad_both = smk.pad_tap = 1;
        smk.pad_t = fm1_ms;
        smk.bank_tap[0] = smk.bank_tap[1] = 0;
        smk.pick = 3;
        smk.pick_sel = settings_daw_bank;
    }
    if (smk.pad_both) {
        if (d) {
            smk_daw_pick_step(d);
            smk.pad_tap = 0;
        }
        if (!(x & SMK_X_BOTH)) {
            if (smk.pad_tap && fm1_ms - smk.pad_t < hold)
                smk_daw_bank(settings_daw_bank + 1u);
            smk.pad_both = 0;
            smk.pick = 0;
            settings_save();
        }
        return;
    }
    for (w = 0; w < 2u; w++) {
        uint32_t bit = w ? SMK_X_FBANK : SMK_X_KBANK, nb = w ? DAW_FBANKS : DAW_KBANKS;
        uint8_t *bank = w ? &settings_daw_fbank : &settings_daw_kbank;
        if (hit & bit) {
            smk.bank_t[w] = now;
            smk.bank_tap[w] = 1;
        }
        if ((x & bit) && smk.bank_tap[w] && fm1_ms - (smk.bank_t[w] & ~1u) >= hold) {
            smk.bank_tap[w] = 0;
            smk.pick = (uint8_t)(w + 1u);
            smk.pick_sel = *bank;
        }
        if ((x & bit) && d) {
            smk.bank_tap[w] = 0;
            smk.pick = (uint8_t)(w + 1u);
            smk_daw_pick_step(d);
            d = 0;
        }
        if (gone & bit) {
            if (smk.bank_tap[w]) {
                *bank = (uint8_t)((*bank + 1u) % nb);
                smk_daw_say(w);
                settings_save();
            } else if (smk.pick == w + 1u) {
                smk_daw_say(w);
                settings_save();
            }
            smk.bank_tap[w] = 0;
            if (smk.pick == w + 1u)
                smk.pick = 0;
        }
    }
    if (d && !smk.pick) {
        smk_arrow(d);
        smk.arrow_d = (int8_t)d;
        smk.arrow_t = fm1_ms;
    }
}
static void smk_buttons(void)
{
    uint32_t now = fm1_ms | 1u, x = smk_in.extra, hit = x & ~smk.extra_was, gone = smk.extra_was & ~x, w;
    uint32_t hold = HOLD_MS[settings_hold % 4u];
    int32_t d = (int32_t)((hit & SMK_X_RIGHT) != 0u) - (int32_t)((hit & SMK_X_LEFT) != 0u);
    smk.extra_was = x;
    if ((x & SMK_X_ARROWS) == SMK_X_ARROWS || smk.arrows) {   /* < and > together, held: DAW mode in or out */
        if ((x & SMK_X_ARROWS) == SMK_X_ARROWS && !smk.arrows) {
            smk.arrows = 1;
            smk.arrows_t = fm1_ms;
            if (smk.arrow_d && fm1_ms - smk.arrow_t < 400u) {
                smk_arrow(-smk.arrow_d);           /* the first one's step, taken back: no sound loads, the list goes */
                lib.pending = 0;
                uix.br.on = 0;
            }
            smk.arrow_d = 0;
        } else if ((x & SMK_X_ARROWS) == SMK_X_ARROWS && !smk.arrows_done && fm1_ms - smk.arrows_t >= hold) {
            smk.arrows_done = 1;
            daw_switch(!daw_req);
        } else if (!(x & SMK_X_ARROWS)) {
            smk.arrows = smk.arrows_done = 0;
        }
        return;
    }
    if (daw_req) {
        smk_daw_buttons(x, hit, gone, d, now, hold);
        return;
    }
    if (!smk.pad_both && (x & SMK_X_BOTH) == SMK_X_BOTH) {   /* both down: the pad bank, whatever the first had begun */
        smk.pad_both = smk.pad_tap = 1;
        smk.pad_t = fm1_ms;
        smk.pad_was = settings_pad_bank;
        smk.bank_tap[0] = smk.bank_tap[1] = 0;
        smk.pick = 3;
        smk.pick_sel = (uint8_t)smk_mode_now();
    }
    if (smk.pad_both) {                                /* until both are up, neither is a BANK button */
        if (d) {
            smk_pad_bank((smk.pick_sel + (d > 0 ? 1u : PM_N - 1u)) % PM_N);
            d = 0;
        }
        if (!(x & SMK_X_BOTH)) {
            if (smk.pad_tap && fm1_ms - smk.pad_t < hold)
                smk_pad_bank((smk.pick_sel + 1u) % PM_N);
            smk.pad_both = 0;
            smk.pick = 0;
            if (smk_pads_sounds()) {                   /* the pads open on the page of the sound playing */
                uint32_t src = smk_list();
                int32_t at = lib_find_now(src);
                if (at >= 0) lib.at[src] = (uint16_t)at;
                smk.snd_t = 0;
            }
            if (settings_pad_bank != smk.pad_was)
                settings_save();
        }
        return;
    }
    for (w = 0; w < 2u; w++) {
        uint32_t bit = w ? SMK_X_FBANK : SMK_X_KBANK;
        if (hit & bit) {
            smk.bank_t[w] = now;
            smk.bank_tap[w] = 1;
        }
        if ((x & bit) && smk.bank_tap[w] && fm1_ms - (smk.bank_t[w] & ~1u) >= hold) {
            smk.bank_tap[w] = 0;
            smk.pick = (uint8_t)(w + 1u);
            smk.pick_sel = w ? smk.fbank : smk.kbank;
        }
        if ((x & bit) && d) {                      /* held: the arrows walk its banks */
            smk.bank_tap[w] = 0;
            smk.pick = (uint8_t)(w + 1u);
            smk.pick_sel = (uint8_t)smk_bank_next(w, w ? smk.fbank : smk.kbank, d);
            if (w) smk.fbank = smk.pick_sel; else { smk.kbank = smk.pick_sel; smk_knob_here = 1; }
            smk.picked = 0;
            d = 0;
        }
        if (gone & bit) {
            if (smk.bank_tap[w]) {
                /* on a page showing its own four, the first tap brings the bank picked back; then the next */
                uint32_t resume = !w && smk.kbank != BK_PAGE && !smk_knob_banked();
                smk_bank_apply(w, resume ? smk.kbank : smk_bank_next(w, w ? smk.fbank : smk.kbank, 1));
            }
            else if (smk.pick == w + 1u)
                ui_say(w ? "FADERS " : "KNOBS ", BK_NAME[w ? smk.fbank : smk.kbank]);
            smk.bank_tap[w] = 0;
            if (smk.pick == w + 1u)
                smk.pick = 0;
        }
    }
    if (d) {
        smk_arrow(d);
        smk.arrow_d = (int8_t)d;
        smk.arrow_t = fm1_ms;
    }
}
static void smk_master_poll(void)                  /* K5: a moment in the header, as the octave */
{
    uint32_t m = SMK_MASTER_GET();
    if (smk.master_was != 0xFFFFFFFFu && m != smk.master_was && !(uix.place == PL_GLO)) {
        char b[8];
        fmt_int(b, (int32_t)(m * 100u / 4096u));
        str_cpy(b + str_len(b), "%", 2);
        ui_say("MASTER ", b);
    }
    smk.master_was = m;
}
/* the keys never choose on this keyboard, so any key down under ARP is the pedal's, not a tap of ARP */
/* DAW mode, each pass: which of the pads and the knobs are the UI's now, the cards' moments, the latency figures */
static void smk_daw_poll(void)
{
    if (daw.fader_seq != smk.daw_fseq || daw.knob_seq != smk.daw_kseq) {   /* the cards: whichever moved last */
        if (daw.knob_seq != smk.daw_kseq)
            smk.daw_knob_t = fm1_ms | 1u;
        smk.daw_fseq = daw.fader_seq;
        smk.daw_kseq = daw.knob_seq;
        smk.daw_fader_t = daw.fader_last ? fm1_ms | 1u : 0u;
    }
    daw.ui_pads = (uint8_t)(smk_map() != PMAP_DAW);
    daw.knobs = (uint8_t)(uix.place == PL_HOME && !smk.pick && !uix.br.on && !(uix.held < PL_N && uix.reveal) &&
                          !smk_daw_editing());
#ifdef SAADET_FM1_BASE
    sd_daw_knobs(daw.knobs);
    if (fm1_ms - smk.daw_lat_t >= 1000u) {
        smk.daw_lat_t = fm1_ms;
        sd_midi_lat(daw_lat);
    }
#endif
}
static void smk_input(void)
{
    if (!smk.daw_booted && fm1_ms > 1500u) {       /* power-on: DAW mode again if it was on (AT BOOT LAST), once the */
        smk.daw_booted = 1;                        /* scan's readings have settled. < or > held, or a start that failed */
        if (settings_daw_on && !settings_daw_boot && !daw_req) {   /* before: a synth, and it stays one */
            if ((smk_in.extra & SMK_X_ARROWS) || bootguard.failed) {
                smk.extra_was = smk_in.extra;      /* (the arrows held for this are no presses) */
                settings_daw_on = 0;
                settings_save();
                ui_message("SYNTH");
            } else {
                daw_switch(1);
            }
        }
    }
    smk_buttons();
    if (daw_req) {
        smk_daw_poll();
    } else {
        smk_faders();
        smk_momentary_poll();
    }
    smk_master_poll();
    if (uix.held == PL_ARP && KB_KEYS())
        uix.jumped = 1;
}

/* ---------------------------------------------------------- the lights --- */
static uint32_t smk_rgb(uint32_t st, uint32_t tint)
{
    static const uint8_t LV[LIGHTS_N] = {0, 2, 4, 6, 8};
    static const uint8_t BR[8] = {255, 176, 128, 100, 92, 100, 128, 176};
    uint32_t h = tint == SMK_TINT_DAW ? T_DAW : T_ENG(tint), r = (h >> 11) * 255u / 31u, g = ((h >> 5) & 63u) * 255u / 63u, b = (h & 31u) * 255u / 31u;
    uint32_t lv = LV[settings_pad_lights % LIGHTS_N];
    switch (st) {
    case PS_ON: r = 70u + r * 2u / 5u; g = 20u + g * 2u / 5u; b = b * 2u / 5u; break;
    case PS_FILLED: break;
    case PS_ACTIVE: r = 190; g = 230; b = 255; break;
    case PS_WAIT: {
        uint32_t k = BR[(fm1_ms / 125u) & 7u];
        r = 255u * k >> 8; g = 110u * k >> 8; b = 0;
        break;
    }
    case PS_NONE: r = 30; g = 9; b = 0; break;
    default: r = 100; g = 34; b = 0; break;
    }
    return (r * lv >> 3) << 16 | (g * lv >> 3) << 8 | (b * lv >> 3);
}
/* a list's 16 sounds around the chosen one, read a few times a second: a scan walks every slot */
static void smk_snd_refresh(uint32_t src, uint32_t page)
{
    lib_item_t w[16];
    uint32_t i;
    if (smk.snd_t && src == smk.snd_src && page == smk.snd_page && fm1_ms - smk.snd_t < 125u)
        return;
    smk.snd_t = fm1_ms | 1u;
    smk.snd_src = (uint8_t)src;
    smk.snd_page = (uint16_t)page;
    lib_scan(src, (int32_t)page * 16, w, 16u);
    for (i = 0; i < 16u; i++) {
        smk.snd[i].eng = w[i].eng;
        smk.snd[i].now = w[i].eng != 255u && lib_item_now(&w[i]);
    }
}
static void smk_lights(void)
{
    uint32_t p, map = smk_map(), e = eng_tint(TSEL->eng_req);
    uint32_t held = smk_in.pads, cur = 255u, n = 0, list = 0;
    uint8_t s[KB_LIST];
    if (map == PMAP_LIST)
        n = held_entries(uix.held, s, &cur);
    if (map == PMAP_SOUNDS || map == PMAP_FAVS) {
        uint32_t c;
        list = map == PMAP_FAVS ? LIB_FAV : smk_list();
        c = lib_count(list);
        smk_snd_refresh(list, map == PMAP_FAVS || !c ? 0u : (lib.at[list] % c) / 16u);
    }
    for (p = 0; p < 16u; p++) {
        uint32_t st = PS_OFF, tint = e, down = (held >> p) & 1u;
        switch (map) {
        case PMAP_CHORDS:
            if (p < 8u) st = (uint32_t)TSEL->p[P_CHRD] == p ? PS_FILLED : PS_ON;
            else st = down ? PS_ACTIVE : p == 8u ? PS_FILLED : PS_ON;
            break;
        case PMAP_SOUNDS:
        case PMAP_FAVS:
            if (smk.snd[p].eng == 255u) { st = PS_OFF; break; }
            tint = eng_tint(smk.snd[p].eng);
            st = down ? PS_ACTIVE : smk.snd[p].now ? PS_FILLED : PS_ON;
            break;
        case PMAP_DAW: {
            uint32_t b = settings_daw_bank % DAW_BANKS;
            int32_t n = b == DAW_PROG ? 0 : daw_pad_note(b, p);
            tint = SMK_TINT_DAW;
            if (b == DAW_PROG) {                   /* PROG: full, the program each channel has now */
                st = down ? PS_ACTIVE : daw.prog_on[daw_ch(daw_prog_ch(p))] == p + 1u ? PS_FILLED : PS_ON;
                break;
            }
            st = n < 0 ? PS_OFF : down ? PS_ACTIVE :
                 b == DAW_SCALE && ((uint32_t)n + 120u - (uint32_t)TSEL->p[P_ROOT]) % 12u == 0u ? PS_FILLED : PS_ON;
            break;
        }
        case PMAP_PICK:
            if (daw_req) {
                uint32_t n = smk.pick == 3u ? DAW_BANKS : smk.pick == 1u ? DAW_KBANKS : DAW_FBANKS;
                tint = SMK_TINT_DAW;
                st = p >= n ? PS_NONE : p == smk.pick_sel ? PS_ACTIVE : PS_ON;
            } else if (smk.pick == 3u)
                st = p >= PM_N ? PS_NONE : p == smk.pick_sel ? PS_ACTIVE : PS_ON;
            else if (p < (smk.pick == 2u ? BK_KNOBS8 : BK_N))
                st = p == smk.pick_sel ? PS_ACTIVE : smk_bank_has(p) ? PS_ON : PS_OFF;
            else
                st = PS_NONE;
            break;
        case PMAP_WAIT: st = PS_WAIT; break;
        case PMAP_LIST:
            st = p >= n ? PS_NONE : down ? PS_ACTIVE : p == cur ? PS_FILLED : PS_ON;
            break;
        case PMAP_PIANO: {
            int32_t pc = smk_piano_pc(p);
            if (pc < 0) { st = PS_NONE; break; }
            {
                uint32_t rel = ((uint32_t)pc + 12u - (uint32_t)TSEL->p[P_ROOT] % 12u) % 12u;
                st = !rel ? PS_FILLED : (scale_mask(TSEL) >> rel) & 1u ? PS_ON : PS_OFF;
            }
            break;
        }
        case PMAP_NAME:
            st = down || (p == smk.name_pad && fm1_ms - smk.name_t < SMK_NAME_MS && smk.name_t) ? PS_ACTIVE : PS_ON;
            break;
        case PMAP_PARTS:
            if (p < NPART) {
                tint = eng_tint(trk[p].eng_req);
                st = p >= trk_n() ? PS_NONE : down ? PS_ACTIVE : p == song.sel ? PS_FILLED : PS_ON;
            } else if (p >= SMK_PART_MODE0 && p < SMK_PART_MODE0 + PT_N) {
                st = down ? PS_ACTIVE : p - SMK_PART_MODE0 == parts_mode() ? PS_FILLED : PS_ON;
            } else if (p >= 8u && perf_used(p - 8u)) {
                tint = eng_tint(perf_engine(p - 8u));
                st = down ? PS_ACTIVE : perf_now == p - 7u ? PS_FILLED : PS_ON;
            } else {
                st = PS_NONE;
            }
            break;
        }
        smk_pad_out[p] = smk_rgb(st, tint);
    }
    {
        uint32_t x = 0, x_in = smk_in.extra, blink = (fm1_ms / 125u) & 1u;
        if (x_in & SMK_X_KBANK ? blink : daw_req ? settings_daw_kbank != 0u : smk.kbank != BK_PAGE) x |= SMK_X_KBANK;
        if (x_in & SMK_X_FBANK ? blink : daw_req ? settings_daw_fbank != 0u : smk.fbank != BK_ENV) x |= SMK_X_FBANK;
        if (uix.erasing) x |= 16u;
        smk_led_extra = x;
    }
}

/* ------------------------------------------------------------ the view --- */
static void smk_tag(ui_vm_t *v)
{
    if (daw_req) {                                 /* DAW mode: the knobs' bank, or the faders' a moment */
        int up = smk_daw_faders_up();
        str_cpy(v->tag, up ? "FADER " : "KNOBS ", sizeof v->tag);
        fmt_int(v->tag + str_len(v->tag), (int32_t)(up ? settings_daw_fbank : settings_daw_kbank) + 1);
        return;
    }
    if (smk_faders_up())
        str_cpy(v->tag, "FADERS", sizeof v->tag);
    else if (smk_knob_banked())
        str_cpy(v->tag, BK_NAME[smk.kbank], sizeof v->tag);
    else if (smk_mode_now() != smk_mode_auto())
        str_cpy(v->tag, PM_NAME[smk_mode_now()], sizeof v->tag);
}
/* DAW mode: a bank's notes, "36-51" ("116-127, 0-3" where they pass 127) */
static void smk_daw_range(char *o, uint32_t n, uint32_t b)
{
    uint32_t lo = (36u + 16u * b) & 127u, hi = (lo + 15u) & 127u;
    fmt_int(o, (int32_t)lo);
    str_cpy(o + str_len(o), hi < lo ? "-127, 0-" : "-", n - str_len(o));
    fmt_int(o + str_len(o), (int32_t)hi);
}
/* a row of DAW mode's pickers: the pads' bank and its notes, a knobs' or faders' bank and its CCs */
static void smk_daw_row(char *o, uint32_t n, uint32_t pick, uint32_t i)
{
    const uint8_t *cc = pick == 1u ? DAW_KCC[i % DAW_KBANKS] : DAW_FCC[i % DAW_FBANKS];
    if (pick == 3u) {
        if (i == DAW_SCALE || i == DAW_PROG) {
            str_cpy(o, i == DAW_SCALE ? "SCALE" : "PROGRAM CHANGE", n);
            return;
        }
        o[0] = DAW_BANK_LETTER[i % 8u];
        o[1] = o[2] = ' ';
        smk_daw_range(o + 3, n - 3u, i);
        return;
    }
    str_cpy(o, "CC ", n);
    fmt_int(o + 3, cc[0]);
    str_cpy(o + str_len(o), "-", n - str_len(o));
    fmt_int(o + str_len(o), cc[pick == 1u ? 7 : 3]);
}
static void smk_daw_card(vm_col_t *c, uint32_t cc, int32_t val, int rel)
{
    memset(c, 0, sizeof *c);
    c->on = 1;
    str_cpy(c->label, "CC ", sizeof c->label);
    fmt_int(c->label + 3, (int32_t)cc);
    if (rel) {
        if (val > 0) str_cpy(c->val, "+", sizeof c->val);
        fmt_int(c->val + str_len(c->val), val);
        c->bar = BAR_NONE;
        return;
    }
    fmt_int(c->val, val);
    c->bar = BAR_FILL;
    c->b = (int16_t)(val * 50 / 127);
}
/* DAW mode's screen (ui_view.c vm_draw_daw) */
static void smk_daw_view(ui_vm_t *v)
{
    static const char *const BTN[4] = {"FX", "CHORD", "PARA", "BT"};
    uint32_t b = settings_daw_bank % DAW_BANKS, p, i, row, k = settings_daw_kbank % DAW_KBANKS, f = settings_daw_fbank % DAW_FBANKS;
    char *o;
    v->mode = VM_DAW;
    str_cpy(v->head, "DAW", sizeof v->head);
    if (b == DAW_PROG) {
        str_cpy(v->sub, "PROGRAMS", sizeof v->sub);
    } else {
        str_cpy(v->sub, "PADS CH ", sizeof v->sub);
        fmt_int(v->sub + 8, b == DAW_SCALE ? settings_daw_keys : settings_daw_pads);
    }
    v->dbank = (uint8_t)b;
    for (p = 0; p < 16u; p++) {
        int32_t n = b == DAW_PROG ? (int32_t)daw_prog_of(p) : daw_pad_note(b, p);
        v->dnote[p] = (uint8_t)(n < 0 ? 255 : n);
        if ((smk_in.pads >> p) & 1u)
            v->dheld |= (uint16_t)(1u << p);
        if (b == DAW_SCALE && n >= 0 && ((uint32_t)n + 120u - (uint32_t)TSEL->p[P_ROOT]) % 12u == 0u)
            v->droot |= (uint16_t)(1u << p);
        if (b == DAW_PROG && daw.prog_on[daw_ch(daw_prog_ch(p))] == p + 1u)   /* (the program each channel has now) */
            v->droot |= (uint16_t)(1u << p);
    }
    if (b == DAW_PROG) {
        str_cpy(v->drange, "HOLD: K1 PROG, K2 CH, K3 BANK", sizeof v->drange);
    } else if (b == DAW_SCALE) {
        str_cpy(v->drange, N_NOTE[TSEL->p[P_ROOT] % 12], sizeof v->drange);
        str_cpy(v->drange + str_len(v->drange), " ", sizeof v->drange - str_len(v->drange));
        str_cpy(v->drange + str_len(v->drange), N_SCALE[TSEL->p[P_SCALE] % SCALE_TOTAL], sizeof v->drange - str_len(v->drange));
        str_cpy(v->drange + str_len(v->drange), "  DEG ", sizeof v->drange - str_len(v->drange));
        fmt_int(v->drange + str_len(v->drange), mpc_degree(TSEL));
        str_cpy(v->drange + str_len(v->drange), "  KEYS CH ", sizeof v->drange - str_len(v->drange));
        fmt_int(v->drange + str_len(v->drange), settings_daw_keys);
    } else {
        str_cpy(v->drange, "NOTES ", sizeof v->drange);
        smk_daw_range(v->drange + 6, sizeof v->drange - 6u, b);
    }
    o = v->dlast;
    switch (daw.last.kind) {                       /* what went out last */
    case DL_PAD: {
        uint32_t num = daw_pad_num(daw.last.idx);
        o[0] = DAW_BANK_LETTER[daw.last.bank % DAW_BANKS];   /* (the bank it was struck in) */
        o[1] = (char)('0' + num / 10u);
        o[2] = (char)('0' + num % 10u);
        o[3] = 0;
        str_cpy(o + 3, "  NOTE ", sizeof v->dlast - 3u);
        fmt_int(o + str_len(o), daw.last.num);
        str_cpy(o + str_len(o), "  VEL ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.val);
        break;
    }
    case DL_NOTE:
        str_cpy(o, "NOTE ", sizeof v->dlast);
        fmt_int(o + 5, daw.last.num);
        str_cpy(o + str_len(o), "  VEL ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.val);
        str_cpy(o + str_len(o), "  CH ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.idx + 1);
        break;
    case DL_KNOB:
    case DL_FADER:
    case DL_BUTTON:
        if (daw.last.kind == DL_BUTTON) {
            uint32_t j;
            for (j = 0; j < 4u && DAW_BTN_CC[j][0] != daw.last.idx; j++)
                ;
            str_cpy(o, j < 4u ? BTN[j] : "", sizeof v->dlast);
        } else {
            o[0] = daw.last.kind == DL_KNOB ? 'K' : 'F';
            o[1] = (char)('1' + daw.last.idx % 8u);
            o[2] = 0;
        }
        str_cpy(o + str_len(o), "  CC ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.num);
        str_cpy(o + str_len(o), "  ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.val);
        break;
    case DL_PROG: {                                /* PAD 05  PROG 12  CH 1, or PAD 05  BANK 1  PROG 12 */
        uint32_t num = daw_pad_num(daw.last.idx);
        str_cpy(o, "PAD ", sizeof v->dlast);
        o[4] = (char)('0' + num / 10u);
        o[5] = (char)('0' + num % 10u);
        o[6] = 0;
        if (daw.last.pbank) {                      /* (a bank above 0 takes the channel's room: 220 px) */
            str_cpy(o + 6, "  BANK ", sizeof v->dlast - 6u);
            fmt_int(o + str_len(o), daw.last.pbank);
        }
        str_cpy(o + str_len(o), "  PROG ", sizeof v->dlast - str_len(o));
        fmt_int(o + str_len(o), daw.last.num + 1);
        if (!daw.last.pbank) {
            str_cpy(o + str_len(o), "  CH ", sizeof v->dlast - str_len(o));
            fmt_int(o + str_len(o), daw.last.val);
        }
        break;
    }
    case DL_START: str_cpy(o, "START", sizeof v->dlast); break;
    case DL_STOP: str_cpy(o, "STOP", sizeof v->dlast); break;
    default: str_cpy(o, "READY", sizeof v->dlast); break;
    }
    o = v->state;                                  /* what is on */
    o[0] = 0;
    if (TSEL->p[P_QUANT] != Q_OFF) {
        str_cpy(o, N_SCALE[TSEL->p[P_SCALE] % SCALE_TOTAL], sizeof v->state);
        str_cpy(o + str_len(o), " ", sizeof v->state - str_len(o));
        str_cpy(o + str_len(o), N_QUANT[TSEL->p[P_QUANT] % 5], sizeof v->state - str_len(o));
    }
    {
        static const char *const W[5] = {"ARP", "DRONE", "LATCH", "PLAYING", "REPEAT"};
        uint32_t on = (TSEL->p[P_AMODE] != 0) | (uint32_t)sustain_on() << 1 | (uint32_t)(TSEL->p[P_AHOLD] != 0) << 2 |
                      (uint32_t)daw.playing << 3 | (uint32_t)daw.repeat << 4;
        for (i = 0; i < 5u; i++)
            if ((on >> i) & 1u) {
                if (o[0]) str_cpy(o + str_len(o), "  ", sizeof v->state - str_len(o));
                str_cpy(o + str_len(o), W[i], sizeof v->state - str_len(o));
            }
        if (input_octave(TSEL)) {
            if (o[0]) str_cpy(o + str_len(o), "  ", sizeof v->state - str_len(o));
            str_cpy(o + str_len(o), input_octave(TSEL) > 0 ? "OCT +" : "OCT ", sizeof v->state - str_len(o));
            fmt_int(o + str_len(o), input_octave(TSEL));
        }
    }
    v->dstate_on = (uint8_t)(o[0] != 0);
    if (!o[0]) {
        str_cpy(o, "KEYS CH ", sizeof v->state);
        fmt_int(o + 8, settings_daw_keys);
        str_cpy(o + str_len(o), "  CC CH ", sizeof v->state - str_len(o));
        fmt_int(o + str_len(o), settings_daw_cc);
    }
    if (smk_daw_editing()) {                       /* PROG, a pad held: its program, its channel and its bank */
        uint32_t pp = daw.prog_pad & 15u, c = settings_daw_pch[daw_pad_num(pp) - 1u];
        memset(&v->col[0], 0, sizeof v->col[0]);
        v->col[0].on = 1;
        str_cpy(v->col[0].label, "PROG", sizeof v->col[0].label);
        fmt_int(v->col[0].val, (int32_t)daw_prog_of(pp) + 1);
        v->col[0].bar = BAR_FILL;
        v->col[0].b = (int16_t)((int32_t)daw_prog_of(pp) * 50 / 127);
        memset(&v->col[1], 0, sizeof v->col[1]);
        v->col[1].on = 1;
        str_cpy(v->col[1].label, "CHANNEL", sizeof v->col[1].label);
        if (c >= 1u && c <= 16u) fmt_int(v->col[1].val, (int32_t)c);
        else str_cpy(v->col[1].val, "KEYS", sizeof v->col[1].val);
        v->col[1].bar = BAR_NONE;
        memset(&v->col[2], 0, 2u * sizeof v->col[2]);
        v->col[2].on = 1;
        str_cpy(v->col[2].label, "BANK", sizeof v->col[2].label);
        fmt_int(v->col[2].val, (int32_t)daw_prog_bank(pp));
        v->col[2].bar = BAR_NONE;
        v->hot = smk.daw_edit_t && fm1_ms - (smk.daw_edit_t & ~1u) < SMK_STRIP_MS ? smk.daw_edit_k : 4u;
        return;
    }
    if (smk_daw_faders_up()) {                     /* the cards: the faders' a moment, else the knobs' row turned last */
        for (i = 0; i < 4u; i++)
            smk_daw_card(&v->col[i], DAW_FCC[f][i], daw.fv[f][i], 0);
        v->hot = daw.fhot < 4u ? daw.fhot : 4u;
        return;
    }
    row = daw.hot < 8u && daw.hot >= 4u ? 4u : 0u;
    for (i = 0; i < 4u; i++)
        smk_daw_card(&v->col[i], DAW_KCC[k][row + i], settings_daw_knobs ? daw.kd[row + i] : daw.kv[k][row + i],
                     settings_daw_knobs);
    v->hot = smk.daw_knob_t && fm1_ms - (smk.daw_knob_t & ~1u) < SMK_STRIP_MS && daw.hot < 8u ? daw.hot - row : 4u;
}
/* in or out of DAW mode (< and > held, GLOBAL > DAW's MODE, power-on) */
static void daw_switch(int on)
{
    if (!on == !daw_req)
        return;
    smk.pick = smk.pad_both = 0;
    smk.bank_tap[0] = smk.bank_tap[1] = 0;
    memset(smk.pad_key, 0, sizeof smk.pad_key);
    if (on) {                                      /* nothing is written in DAW mode: the mode itself before it starts */
        settings_daw_on = 1;
        settings_save_now();
        daw_enter();
    } else {
        daw_leave();
        settings_daw_on = 0;
        settings_save();                           /* (with whatever changed meanwhile, once it is quiet) */
    }
    ui_open(PL_HOME);
    ui_message(on ? "DAW MODE" : "SYNTH");
}
static void daw_apply(void)                        /* a DAW setting changed while it is on */
{
#ifdef SAADET_FM1_BASE
    if (daw_req)
        sd_trs_running(settings_daw_rs);
#endif
}
static int theme_daw(void)                        /* THEME takes DAW mode's colour; 1 = it changed */
{
    if (ux.eng == 254u && ux.theme == T_DAW)
        return 0;
    ux.eng = 254u;
    ux.theme = T_DAW;
    return 1;
}
/* a BANK button held: the banks as the held list, the current one marked, numbered as their pads */
static int smk_pick_view(ui_vm_t *v)
{
    uint32_t i, c = smk.pick_sel;
    if (!smk.pick)
        return 0;
    v->mode = VM_REVEAL;
    v->tag[0] = 0;
    if (daw_req) {                                 /* DAW mode's: the pads' nine, the knobs' four, the faders' two */
        uint32_t n = smk.pick == 3u ? DAW_BANKS : smk.pick == 1u ? DAW_KBANKS : DAW_FBANKS;
        str_cpy(v->head, smk.pick == 3u ? "PAD BANK" : smk.pick == 1u ? "KNOB BANK" : "FADER BANK", sizeof v->head);
        v->cur = (uint8_t)c;
        v->first = (uint8_t)(c > 3u && n > VM_ROWS ? (c - 3u < n - VM_ROWS ? c - 3u : n - VM_ROWS) : 0u);
        v->nrows = (uint8_t)(n - v->first < VM_ROWS ? n - v->first : VM_ROWS);
        for (i = 0; i < v->nrows; i++)
            smk_daw_row(v->row[i], sizeof v->row[i], smk.pick, v->first + i);
        v->keys = (1u << n) - 1u;
        return 1;
    }
    if (smk.pick == 3u) {
        str_cpy(v->head, "PAD BANK", sizeof v->head);
        v->cur = (uint8_t)c;
        v->first = 0;
        v->nrows = PM_N;
        for (i = 0; i < PM_N; i++)
            str_cpy(v->row[i], PM_NAME[i], sizeof v->row[i]);
        v->keys = (1u << PM_N) - 1u;
        return 1;
    }
    {
        uint32_t n = smk.pick == 1u ? BK_N : BK_KNOBS8;       /* (8 KNOBS: the knobs' alone) */
        str_cpy(v->head, smk.pick == 1u ? "KNOB BANK" : "FADER BANK", sizeof v->head);
        v->cur = (uint8_t)c;
        v->first = (uint8_t)(c > 3u && n > VM_ROWS ? (c - 3u < n - VM_ROWS ? c - 3u : n - VM_ROWS) : 0u);
        v->nrows = (uint8_t)(n - v->first < VM_ROWS ? n - v->first : VM_ROWS);
        for (i = 0; i < v->nrows; i++)
            str_cpy(v->row[i], BK_NAME[v->first + i], sizeof v->row[i]);
        v->keys = (1u << n) - 1u;
    }
    return 1;
}
/* the strip: a fader's bank for a moment, with where each fader stands, else the knobs' bank. On HOME the cards stand in
 * for the keyboard; on a page, the page's picture stays */
static void smk_strip_view(ui_vm_t *v, int home)
{
    uint32_t i;
    if (smk_faders_up()) {
        for (i = 0; i < 4u; i++) {
            const ui_field_t *f = smk_fader_field(i);
            int32_t cur = smk_fader_value(f);
            memset(&v->col[i], 0, sizeof v->col[i]);
            if (cur < 0) {
                v->col[i].on = 1;
                str_cpy(v->col[i].label, "-", sizeof v->col[i].label);
                str_cpy(v->col[i].val, "--", sizeof v->col[i].val);
                continue;
            }
            vm_col_of(&v->col[i], f);
            v->gauge[i].on = 1;
            v->gauge[i].picked = (uint8_t)((smk.picked >> i) & 1u);
            v->gauge[i].val = (uint8_t)(cur * 50 / 127);
            v->gauge[i].pos = (uint8_t)(smk_in.fader[i] * 50 / 127);
        }
        v->hot = smk.fader_hot;
        v->strip = 1;
        return;
    }
    if (!smk_knob_banked() || (home && !(uix.hot < 4u && fm1_ms - uix.hot_t < SMK_STRIP_MS)))
        return;
    for (i = 0; i < 4u; i++) {                     /* (8 KNOBS: the row last turned) */
        memset(&v->col[i], 0, sizeof v->col[i]);
        vm_col_of(&v->col[i], smk_knob_field(i + (smk.kbank == BK_KNOBS8 ? 4u * uix.hot_row : 0u)));
    }
    v->strip = 1;
}
