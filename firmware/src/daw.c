/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* DAW mode on the SMK-37 (docs/smk37-ux/daw-mode.html): the keyboard as a MIDI controller, with the least latency the
 * hardware allows. The engines stop (the render stays silent, daw_render) and everything goes out as MIDI from the scan's
 * own tick (fm1-base's TIMER5 at 40 kHz in this mode, plat_daw): what the scan saw this tick is MIDI this tick, and USB
 * and the TRS jack get it before the tick ends. Nothing waits for the main loop, the screen or an audio block.
 *
 *   the keys    the note path as ever (events_block, run here instead of in the render): SCALE's QNT, ROOT, TRN and DEG,
 *               CHORD, ARP and its drone, the SEQ REC latch, the octave, the foot pedal. On KEYS CH
 *   the pads    eight banks of sixteen, A..H, the MPC Sample's default program map (A01 = 36, one up a pad, 16 a bank,
 *               past 127 round to 0: tests/fixtures/mpc_sample_pad_notes.h), on PADS CH; or SCALE, a degree a pad with
 *               pad 02 on DEG, as Saadet's MPC mode reads an MPC's Bank H, on KEYS CH; or PROG, a program change a
 *               pad, each pad's own bank, program and channel (held: K1, K2 and K3 set them, ui_smk.c), Bank Select
 *               (CC 0, CC 32) always before it. Pad 01 is bottom left
 *   the knobs   CC, four banks of eight; ABS keeps a value a bank and sends it, BINARY sends 64 + the step (what DAWs
 *               call Binary offset). On CC CH
 *   the faders  CC, two banks of four, where the fader stands (no pickup: the receiver has its own)
 *   buttons     FX, CHORD, PARA and BT CC (127 down, 0 up); SEQ PLAY MIDI Start / Stop; NOTE REPEAT held retriggers
 *               the pads held at ARP's RATE, in time with the clock; the rest work the UI as ever
 *   the clock   F8 at 24 a beat while TEMPO's CLOCK is Saadet's own (it never sends a clock it receives)
 *
 * The UI (ui_smk.c) switches the mode, picks the banks and draws the DAW screen; it tells the tick when the pads or the
 * knobs are its own (a picker, a held list, a page). Included by ui_smk.c. */

static void settings_save_now(void);              /* persist.c */
#define DAW_SCALE 8u                               /* the pad bank after H: the scale, a degree a pad */
#define DAW_PROG 9u                                /* .. and after it: a program change a pad */
#define DAW_BANKS 10u
#define DAW_KBANKS 4u
#define DAW_FBANKS 2u
#define DAW_EV_TICKS 4u                            /* the note path runs at least every 4 ticks (100 us), at once when a
                                                    * key or the pedal moves */
/* the board's buttons, its own order (fm1-base bsp boards/smk37/fm1_input.h FM1_BTN_*) */
enum { DAW_BX_KBANK, DAW_BX_FBANK, DAW_BX_LEFT, DAW_BX_RIGHT, DAW_BX_OCTDN, DAW_BX_OCTUP, DAW_BX_ARP, DAW_BX_REPEAT,
       DAW_BX_SCALE, DAW_BX_CHORD, DAW_BX_GLOBE, DAW_BX_BT, DAW_BX_PATCH, DAW_BX_PARA, DAW_BX_FX, DAW_BX_SEQ, DAW_BX_PLAY,
       DAW_BX_REC };
/* the controllers: clear of those with a fixed meaning (bank select, mod, volume, pan, expression, the pedals, the
 * effects and data entry, the channel modes) */
static const uint8_t DAW_KCC[DAW_KBANKS][8] = {
    {70, 71, 72, 73, 74, 75, 76, 77}, {102, 103, 104, 105, 106, 107, 108, 109},
    {110, 111, 112, 113, 114, 115, 116, 117}, {20, 21, 22, 23, 24, 25, 26, 27}};
static const uint8_t DAW_FCC[DAW_FBANKS][4] = {{28, 29, 30, 31}, {80, 81, 82, 83}};
static const uint8_t DAW_BTN_CC[4][2] = {{DAW_BX_FX, 118}, {DAW_BX_CHORD, 119}, {DAW_BX_PARA, 15}, {DAW_BX_BT, 9}};
static const char DAW_BANK_LETTER[DAW_BANKS] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'S', 'P'};

#ifdef SAADET_FM1_BASE
typedef sd_daw_in_t daw_in_t;                      /* (the bridge's: platform/bridge.h) */
#else
typedef struct { uint64_t keys, retrig; uint8_t vel[37]; uint32_t pads, hit; uint8_t pvel[16], press[16], fader[4];
                 int16_t bend; uint8_t mod, pedal; uint32_t btn; int16_t enc[8]; } daw_in_t;
#endif

enum { DL_NONE, DL_NOTE, DL_PAD, DL_KNOB, DL_FADER, DL_BUTTON, DL_START, DL_STOP, DL_PROG };
static struct {
    uint64_t keys_was;
    uint32_t last_t, ev_ticks, ev_samples, btn_was, pads_on, kt[8];
    uint64_t sacc;                                 /* samples, in FM1_TICKS_PER_US * 1e6 / 44100ths */
    uint32_t clk_acc, rep_acc;                     /* the clock's and NOTE REPEAT's phase, in 1/24 and whole samples */
    uint8_t pad_note[16], pad_ch[16], pad_vel[16], pad_at[16], chan_at;
    uint8_t kv[DAW_KBANKS][8], fv[DAW_FBANKS][4], fphys[4], fseen;
    int8_t kd[8];                                  /* BINARY: the last step sent */
    int16_t bend_was;
    uint8_t mod_was, pedal_was, playing, repeat, bseen;
    uint32_t note_seen;                            /* midi_sent_n when the screen last took a note */
    volatile uint32_t ui_hits;                     /* pads hit while the UI has them (a picker): ui_smk.c takes them */
    volatile uint8_t ui_pads, knobs;               /* the UI has the pads; the knobs are the tick's (ui_smk.c) */
    volatile uint8_t hot, fhot;                    /* the knob, the fader last moved */
    volatile uint32_t fader_seq, knob_seq;         /* counts their moves: the screen's cards follow */
    volatile uint8_t fader_last;                   /* a fader moved after the last knob */
    volatile uint32_t prog_send;                   /* PROG: the pads whose program the UI changed, sent by the tick */
    volatile uint8_t prog_pad;                     /* .. the pad struck last (255: none yet) */
    uint8_t prog_on[16];                           /* .. a channel's program: the pad that sent it, plus one (0: none) */
    volatile struct { uint8_t kind, idx, num, val, bank; uint16_t pbank; uint32_t seq; } last;   /* what went out last,
                                                                                                  * for the screen */
} daw = {.kv = {{64, 64, 64, 64, 64, 64, 64, 64}, {64, 64, 64, 64, 64, 64, 64, 64}, {64, 64, 64, 64, 64, 64, 64, 64},
                {64, 64, 64, 64, 64, 64, 64, 64}}, .bend_was = 0, .hot = 255, .fhot = 255, .prog_pad = 255};

static uint32_t daw_ch(uint32_t c) { return (c - 1u) & 15u; }
static void daw_last(uint32_t kind, uint32_t idx, uint32_t num, uint32_t val)
{
    daw.last.kind = (uint8_t)kind;
    daw.last.idx = (uint8_t)idx;
    daw.last.num = (uint8_t)num;
    daw.last.val = (uint8_t)val;
    daw.last.bank = settings_daw_bank;
    daw.last.seq++;
}
static void daw_cc(uint32_t ch, uint32_t cc, uint32_t v)
{
    midi_out_event(0x0Bu | (0xB0u | daw_ch(ch)) << 8 | (cc & 127u) << 16 | (v & 127u) << 24);
}
static void daw_note(uint32_t ch, uint32_t n, uint32_t v)   /* v 0: off */
{
    if (v)
        midi_out_event(0x09u | (0x90u | daw_ch(ch)) << 8 | (n & 127u) << 16 | (v & 127u) << 24);
    else
        midi_out_event(0x08u | (0x80u | daw_ch(ch)) << 8 | (n & 127u) << 16);
}
static void daw_realtime(uint32_t st) { midi_out_event(0x0Fu | st << 8); }

/* pad p (0..7 the top row, 8..15 the bottom) as an MPC counts it, 1..16 from the bottom left */
static uint32_t daw_pad_num(uint32_t p) { return p < 8u ? p + 9u : p - 7u; }
/* pad p's note in bank b, -1: none (SCALE: out of range) */
static int32_t daw_pad_note(uint32_t b, uint32_t p)
{
    uint32_t num = daw_pad_num(p & 15u);
    if (b == DAW_SCALE) {
        uint32_t n = scale_degree_map(TSEL, (int32_t)num - 2 + mpc_degree(TSEL) - 1, 12 * input_octave(TSEL), 1);
        return n == KB_SILENT ? -1 : (int32_t)n;
    }
    return (int32_t)((36u + 16u * (b % 8u) + num - 1u) & 127u);
}
static uint32_t daw_pad_ch(uint32_t b) { return b == DAW_SCALE ? settings_daw_keys : settings_daw_pads; }
/* PROG: pad p's bank (0..16383), program (0..127) and channel (1..16; its own, or KEYS CH) */
static uint32_t daw_prog_bank(uint32_t p) { return settings_daw_pbank[daw_pad_num(p & 15u) - 1u] & 16383u; }
static uint32_t daw_prog_of(uint32_t p) { return settings_daw_prog[daw_pad_num(p & 15u) - 1u] & 127u; }
static uint32_t daw_prog_ch(uint32_t p)
{
    uint32_t c = settings_daw_pch[daw_pad_num(p & 15u) - 1u];
    return c >= 1u && c <= 16u ? c : settings_daw_keys;
}
/* pad p's program change: Bank Select first, both halves every time (CC 0 bank / 128, CC 32 bank % 128: a receiver a
 * bank-1 pad moved comes back with a bank-0 one), as Melodee sends it; a receiver counts bank x 128 + program */
static void daw_prog(uint32_t p)
{
    uint32_t ch = daw_prog_ch(p), prog = daw_prog_of(p), bank = daw_prog_bank(p);
    daw_cc(ch, 0u, bank >> 7);
    daw_cc(ch, 32u, bank & 127u);
    midi_out_event(0x0Cu | (0xC0u | daw_ch(ch)) << 8 | prog << 16);
    daw.prog_on[daw_ch(ch)] = (uint8_t)(p + 1u);
    daw.prog_pad = (uint8_t)p;
    daw.last.pbank = (uint16_t)bank;
    daw_last(DL_PROG, p, prog, ch);
}

/* ------------------------------------------------------------- the tick --- */
static void daw_keys(const daw_in_t *in, uint32_t *moved)
{
    kb_word_t keys = 0, retrig = 0;
    uint32_t i;
    if (in->keys == daw.keys_was && !in->retrig && in->pedal == daw.pedal_was)
        return;
    for (i = 0; i < 37u; i++) {
        uint32_t k = i < 5u ? 32u + i : i - 5u;
        if ((in->keys >> i) & 1u)
            keys |= KB_BIT(k);
        if ((in->retrig >> i) & 1u)
            retrig |= KB_BIT(k);
        sd_kb_vel[k] = in->vel[i];
    }
    sd_kb_keys = keys;
    sd_kb_retrig |= retrig;
    sd_jack_pedal = in->pedal;
    daw.keys_was = in->keys;
    daw.pedal_was = in->pedal;
    *moved = 1;
}
static void daw_pad_off(uint32_t p)
{
    if (!((daw.pads_on >> p) & 1u))
        return;
    daw.pads_on &= ~(1u << p);
    if (settings_daw_press == 1u && daw.pad_at[p])
        midi_out_event(0x0Au | (0xA0u | daw_ch(daw.pad_ch[p])) << 8 | (uint32_t)daw.pad_note[p] << 16);
    daw_note(daw.pad_ch[p], daw.pad_note[p], 0);
}
static void daw_pads(const daw_in_t *in, uint32_t samples)
{
    uint32_t up = daw.pads_on & ~in->pads, hit = in->hit & 0xFFFFu, p, b = settings_daw_bank % DAW_BANKS;
    for (p = 0; up && p < 16u; p++)
        if ((up >> p) & 1u)
            daw_pad_off(p);
    if (daw.ui_pads) {                             /* the UI's for now (a picker): no notes */
        daw.ui_hits |= hit;
        hit = 0;
    }
    for (p = 0; hit && p < 16u; p++) {
        int32_t n;
        uint32_t ch, v;
        if (!((hit >> p) & 1u))
            continue;
        daw_pad_off(p);                            /* (struck again before the release was seen) */
        if (b == DAW_PROG) {                       /* PROG: its program change, and nothing to let go of */
            daw_prog(p);
            continue;
        }
        if ((n = daw_pad_note(b, p)) < 0)
            continue;
        ch = daw_pad_ch(b);
        v = in->pvel[p] ? in->pvel[p] : 1u;
        daw_note(ch, (uint32_t)n, v);
        daw.pad_note[p] = (uint8_t)n;
        daw.pad_ch[p] = (uint8_t)ch;
        daw.pad_vel[p] = (uint8_t)v;
        daw.pad_at[p] = 0;
        daw.pads_on |= 1u << p;
        daw_last(DL_PAD, p, (uint32_t)n, v);
        daw.note_seen = midi_sent_n;
    }
    if (settings_daw_press && daw.pads_on) {       /* pressure: poly per pad, or the hardest pad for the channel */
        uint32_t most = 0;
        for (p = 0; p < 16u; p++) {
            uint32_t a = in->press[p] & 127u;
            if (!((daw.pads_on >> p) & 1u))
                continue;
            if (a > most)
                most = a;
            if (settings_daw_press == 1u && (a > daw.pad_at[p] + 1u || a + 1u < daw.pad_at[p] || (!a && daw.pad_at[p]))) {
                daw.pad_at[p] = (uint8_t)a;
                midi_out_event(0x0Au | (0xA0u | daw_ch(daw.pad_ch[p])) << 8 | (uint32_t)daw.pad_note[p] << 16 | a << 24);
            }
        }
        if (settings_daw_press == 2u && most != daw.chan_at) {
            daw.chan_at = (uint8_t)most;
            midi_out_event(0x0Du | (0xD0u | daw_ch(settings_daw_pads)) << 8 | most << 16);
        }
    } else if (settings_daw_press == 2u && daw.chan_at) {
        daw.chan_at = 0;
        midi_out_event(0x0Du | (0xD0u | daw_ch(settings_daw_pads)) << 8);
    }
    if (daw.prog_send) {                           /* PROG: a held pad's bank, program or channel changed (ui_smk.c) */
        uint32_t s = daw.prog_send;
        daw.prog_send = 0;
        for (p = 0; p < 16u; p++)
            if ((s >> p) & 1u)
                daw_prog(p);
    }
    if (daw.repeat && daw.pads_on) {               /* NOTE REPEAT: the held pads again on each of ARP's RATE, in time */
        uint32_t period = seq_div_samples((uint32_t)TSEL->p[P_ARATE]);
        if (midi_sync_active)                      /* (an outside clock's musical units, as samples) */
            period = (uint32_t)((uint64_t)period * beat_samples() / MIDI_BEAT_UNITS);
        daw.rep_acc += samples;
        if (period && daw.rep_acc >= period) {
            daw.rep_acc %= period;
            for (p = 0; p < 16u; p++)
                if ((daw.pads_on >> p) & 1u) {
                    daw_note(daw.pad_ch[p], daw.pad_note[p], 0);
                    daw_note(daw.pad_ch[p], daw.pad_note[p], daw.pad_vel[p]);
                }
        }
    }
}
static void daw_knobs(const daw_in_t *in, uint32_t now)
{
    uint32_t k, b = settings_daw_kbank % DAW_KBANKS;
    for (k = 0; k < 8u; k++) {
        int32_t d = in->enc[k], v;
        uint32_t cc = DAW_KCC[b][k], ms;
        if (!d)
            continue;
        ms = (now - daw.kt[k]) / (FM1_TICKS_PER_US * 1000u);
        daw.kt[k] = now;
        if (settings_daw_knobs) {                  /* BINARY: 64 + the step, as the Binary offset hosts read */
            v = 64 + clamp(d, -63, 63);
            daw.kd[k] = (int8_t)clamp(d, -63, 63);
        } else {                                   /* ABS: quick turns go further */
            v = clamp((int32_t)daw.kv[b][k] + d * (ms < 25u ? 4 : ms < 60u ? 2 : 1), 0, 127);
            if (v == daw.kv[b][k])
                continue;
            daw.kv[b][k] = (uint8_t)v;
        }
        daw_cc(settings_daw_cc, cc, (uint32_t)v);
        daw.hot = (uint8_t)k;
        daw.knob_seq++;
        daw.fader_last = 0;
        daw_last(DL_KNOB, k, cc, (uint32_t)v);
    }
}
static void daw_faders(const daw_in_t *in)
{
    uint32_t i, b = settings_daw_fbank % DAW_FBANKS;
    if (!daw.fseen) {                              /* where they stand when the mode starts: nothing sent */
        for (i = 0; i < 4u; i++)
            daw.fphys[i] = in->fader[i];
        daw.fseen = 1;
        return;
    }
    for (i = 0; i < 4u; i++) {
        uint32_t v = in->fader[i] & 127u;
        if (v == daw.fphys[i])
            continue;
        daw.fphys[i] = (uint8_t)v;
        daw.fv[b][i] = (uint8_t)v;
        daw_cc(settings_daw_cc, DAW_FCC[b][i], v);
        daw.fhot = (uint8_t)i;
        daw.fader_seq++;
        daw.fader_last = 1;
        daw_last(DL_FADER, i, DAW_FCC[b][i], v);
    }
}
static void daw_wheels(const daw_in_t *in)
{
    if (in->bend != daw.bend_was) {
        uint32_t v = (uint32_t)(clamp(in->bend, -8192, 8191) + 8192);
        daw.bend_was = in->bend;
        midi_out_event(0x0Eu | (0xE0u | daw_ch(settings_daw_keys)) << 8 | (v & 127u) << 16 | (v >> 7) << 24);
    }
    if (in->mod != daw.mod_was) {
        daw.mod_was = in->mod;
        daw_cc(settings_daw_keys, 1u, in->mod);
    }
}
/* MIDI Start: the clock and the arp from the top, so the receiver and the arp agree */
static void daw_start(void)
{
    uint32_t p;
    daw_realtime(0xFAu);
    daw.playing = 1;
    daw.clk_acc = 0;
    beat_pos = 0;
    beat_n = 0;
    for (p = 0; p < NPART; p++)
        if (trk[p].nheld) {
            trk[p].arp_pos = 0xFFFFFFF;            /* (arp_add's mark: the next step now) */
            trk[p].arp_idx = 0xFFFFFFFFu;
        }
    if (settings_daw_clock && !song.g[G_CLOCK])
        daw_realtime(0xF8u);
    daw_last(DL_START, 0, 0, 0);
}
static void daw_stop(void)
{
    daw_realtime(0xFCu);
    daw.playing = 0;
    daw_last(DL_STOP, 0, 0, 0);
}
static void daw_buttons(const daw_in_t *in)
{
    uint32_t down = in->btn & ~daw.btn_was, up = daw.btn_was & ~in->btn, i;
    if (!daw.bseen) {                              /* the first tick: as they stand */
        daw.btn_was = in->btn;
        daw.bseen = 1;
        return;
    }
    daw.btn_was = in->btn;
    for (i = 0; i < 4u; i++) {
        uint32_t bit = 1u << DAW_BTN_CC[i][0];
        if ((down | up) & bit) {
            daw_cc(settings_daw_cc, DAW_BTN_CC[i][1], down & bit ? 127u : 0u);
            daw_last(DL_BUTTON, DAW_BTN_CC[i][0], DAW_BTN_CC[i][1], down & bit ? 127u : 0u);
        }
    }
    if (down & (1u << DAW_BX_PLAY)) {
        if (daw.playing) daw_stop(); else daw_start();
    }
    if (down & (1u << DAW_BX_REPEAT))
        daw.rep_acc = 0;
    daw.repeat = (uint8_t)((in->btn >> DAW_BX_REPEAT) & 1u);
}
static void daw_clock(uint32_t samples)         /* F8, 24 a beat, while the tempo is Saadet's own */
{
    uint32_t beat;
    if (!settings_daw_clock || song.g[G_CLOCK]) {
        daw.clk_acc = 0;
        return;
    }
    beat = beat_samples();
    daw.clk_acc += samples * 24u;
    while (beat && daw.clk_acc >= beat) {
        daw.clk_acc -= beat;
        daw_realtime(0xF8u);
    }
}
/* the tick: everything the scan saw, as MIDI, now. The render hands over (daw_render) before the first and takes back
 * after the last; the note path runs here meanwhile */
static void daw_tick(const daw_in_t *in)
{
    uint32_t now = fm1_ticks(), dt, n, moved = 0;
    const uint64_t per = (uint64_t)FM1_TICKS_PER_US * 1000000u;
    if (!daw_req) {
        daw_active = 0;                            /* the render may run the notes again */
        return;
    }
    if (!daw_active)
        return;
    dt = now - daw.last_t;
    daw.last_t = now;
    if (dt > FM1_TICKS_PER_US * 20000u)            /* (after a long hold-up: no burst of clocks) */
        dt = FM1_TICKS_PER_US * 20000u;
    daw.sacc += (uint64_t)dt * FS;
    n = (uint32_t)(daw.sacc / per);
    daw.sacc -= (uint64_t)n * per;
    daw_keys(in, &moved);
    daw_buttons(in);
    daw_pads(in, n);
    if (daw.knobs)
        daw_knobs(in, now);
    daw_faders(in);
    daw_wheels(in);
    daw_clock(n);
    daw.ev_samples += n;
    if (moved || ++daw.ev_ticks >= DAW_EV_TICKS) {
        daw.ev_ticks = 0;
        events_block(daw.ev_samples);
        daw.ev_samples = 0;
        if (midi_sent_n != daw.note_seen) {        /* a key's note (or the arp's) went: the screen shows it */
            uint32_t l = midi_sent_last;
            daw.note_seen = midi_sent_n;
            daw_last(DL_NOTE, (l >> 16) & 15u, (l >> 8) & 127u, l & 127u);
        }
    }
}
/* the render: 1 = DAW mode has the notes, the block is silent (it takes the hand-over at a block's start; the tick gives
 * it back) */
static int daw_render(void)
{
    if (daw_req)
        daw_active = 1;
    return daw_active;
}

/* ------------------------------------------------------- the main loop --- */
/* every note that went out ends: a switch leaves nothing sounding at the other end */
static void midi_sent_flush(void)
{
    uint32_t c, n;
    for (c = 0; c < 16u; c++)
        for (n = 0; n < 128u; n++)
            if (midi_sent_is(c, n))
                midi_out_event(0x08u | (0x80u | c) << 8 | n << 16);
}
static void daw_platform(int on)
{
#ifdef SAADET_FM1_BASE
    sd_trs_running(on ? settings_daw_rs : 1);
    sd_daw(on);
#else
    (void)on;
#endif
}
static void daw_enter(void)
{
    fm1_irq_off();
    panic_req |= (1u << NTRK) - 1u;                /* nothing held or latched carries over */
    sd_kb_pads = 0;
    midi_sent_flush();
    daw.keys_was = 0;
    daw.pedal_was = 0;
    daw.pads_on = 0;
    daw.bseen = 0;                                 /* (the buttons down now are the switch's, not presses) */
    daw.fseen = 0;
    daw.last_t = fm1_ticks();
    daw.sacc = 0;
    daw.ev_ticks = daw.ev_samples = 0;
    daw.playing = daw.repeat = 0;
    daw.ui_hits = 0;
    daw.prog_send = 0;
    daw.last.kind = DL_NONE;
    daw_req = 1;
    fm1_irq_on();
    daw_platform(1);                               /* (settings_daw_on: once it has run 10 s, ui_smk.c smk_daw_poll) */
}
static void daw_leave(void)
{
    daw_req = 0;
    daw_platform(0);
    fm1_irq_off();
    if (daw.playing)
        daw_stop();
    midi_sent_flush();
    daw.pads_on = 0;
    if (daw.chan_at) {
        daw.chan_at = 0;
        midi_out_event(0x0Du | (0xD0u | daw_ch(settings_daw_pads)) << 8);
    }
    sd_kb_keys = sd_kb_retrig = 0;
    sd_jack_pedal = 0;
    panic_req |= (1u << NTRK) - 1u;
    daw_active = 0;                                /* the render runs the notes again: the scan's tick is off already
                                                    * (daw_platform), so it runs no more events_block of its own */
    fm1_irq_on();
    settings_daw_on = 0;
}
/* the pads the UI took while it had them (ui_smk.c) */
static uint32_t daw_take_ui_hits(void)
{
    uint32_t h;
    fm1_irq_off();
    h = daw.ui_hits;
    daw.ui_hits = 0;
    fm1_irq_on();
    return h;
}
