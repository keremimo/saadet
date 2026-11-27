# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
"""Checked adaptations of the pinned base; upstream files keep their notices.

Two bases are pinned (tools/build_base.py): upstream's for the FM-1, and the same commit with the SMK-37 board layer on
top. A patch that no longer matches its base fails the build. Where the boards differ, a patch is skipped on purpose,
and each such place says so.
"""
from pathlib import Path
import shutil


def replace(s, old, new):
    if old not in s:
        raise ValueError(f"Pinned fm1-base input changed: {old[:90]!r}")
    return s.replace(old, new)


def require(s, text):
    """the newer base already does what the FM-1's patch adds: it must still say so"""
    if text not in s:
        raise ValueError(f"Pinned fm1-base input changed: {text[:90]!r}")


def function(s, name, body):
    start = s.index(name)
    start = s.rfind('\n', 0, start) + 1
    opening = s.index('{', start)
    level = 1
    end = opening + 1
    while level:
        if s[end] == '{': level += 1
        if s[end] == '}': level -= 1
        end += 1
    return s[:start] + body.rstrip() + s[end:]


def patch_usb(s):
    # Native stereo frames throughout both rings; format conversion at USB only.
    s = replace(s, '#define UAC_MAXP (UA_MAXF * 4u)', '#define UAC_MAXP (UA_MAXF * 6u)')
    s = replace(s, 'static uint32_t ua_ring[UA_N] FELUCCA_UAC_RING_ATTR;',
        'typedef struct { int32_t l, r; } sd_pcm_frame;\nstatic sd_pcm_frame ua_ring[UA_N] __attribute__((section(".pool")));')
    s = replace(s, 'static uint32_t ep4tx[UA_MAXF]', 'static uint32_t ep4tx[(UAC_MAXP + 3u) / 4u]')
    s = replace(s, 'uint32_t last;               /* the last frame sent, repeated on an underrun */',
        'sd_pcm_frame last;           /* native frame held on underrun */')
    s = replace(s, '#define UO_MAXP (UO_MAXF * 4u)', '#define UO_MAXP (UO_MAXF * 6u)')
    s = replace(s, 'static uint32_t uo_ring[UO_N];', 'static sd_pcm_frame uo_ring[UO_N] __attribute__((section(".pool")));')
    s = replace(s, 'static uint32_t ep4rx[UO_MAXF + 1u]', 'static uint32_t ep4rx[(UO_MAXP + 3u) / 4u + 1u]')
    # Both widths are selectable per direction; all formats remain 44.1 kHz.
    alt = '''#define SD_AS24(s, terminal, ep, attr) \\
    9, 4, (s), 2, 1, 1, 2, 0, 0, \\
    7, 0x24, 1, (terminal), 1, 1, 0, \\
    11, 0x24, 2, 1, 2, 3, 24, 1, 0x44, 0xAC, 0, \\
    9, 5, (ep), (attr), (UA_MAXF*6u)&255u, (UA_MAXF*6u)>>8, 1, 0, 0, \\
    7, 0x25, 1, ((ep)&128u)?1:0, 0, 0, 0,
#if FELUCCA_UAC
#define SD_CAP24(s) SD_AS24(s,2,0x84,0x05)
#else
#define SD_CAP24(s)
#endif
#if FELUCCA_UAC_OUT
#define SD_PLAY24(s) SD_AS24(s,3,0x04,0x09)
#else
#define SD_PLAY24(s)
#endif
#define D_AUDIO(a) D_AC(a) D_MIDI((a) + 1) D_AS((a) + 2) SD_CAP24((a)+2) D_ASO((a) + 3) SD_PLAY24((a)+3)'''
    # The base numbers the interfaces (IF_AS, IF_ASO, IF_MIDI) and may put MIDI last; its AC header takes the terminals'
    # length as a parameter.
    alt = alt[:alt.rindex('#define D_AUDIO')]
    s = replace(s, '/* audio + MIDI from interface a, in the order FELUCCA_UAC_MIDI_LAST picks */',
                alt + '/* audio + MIDI from interface a, in the order FELUCCA_UAC_MIDI_LAST picks */')
    s = replace(s, '#define D_AUDIO(a) D_AC(a) D_AS((a) + IF_AS) D_ASO((a) + IF_ASO) D_MIDI((a) + IF_MIDI)',
                '#define D_AUDIO(a) D_AC(a) D_AS((a) + IF_AS) SD_CAP24((a)+IF_AS) D_ASO((a) + IF_ASO) SD_PLAY24((a)+IF_ASO) D_MIDI((a) + IF_MIDI)')
    s = replace(s, '#define D_AUDIO(a) D_AC(a) D_MIDI((a) + IF_MIDI) D_AS((a) + IF_AS) D_ASO((a) + IF_ASO)',
                '#define D_AUDIO(a) D_AC(a) D_MIDI((a) + IF_MIDI) D_AS((a) + IF_AS) SD_CAP24((a)+IF_AS) D_ASO((a) + IF_ASO) SD_PLAY24((a)+IF_ASO)')
    s = replace(s, '#define AUD_LEN (92 + (63 + FMT_LEN) * FELUCCA_UAC + 74 * FELUCCA_UAC_OUT - (FELUCCA_UAC_MIDI_LAST == 2))',
                '#define AUD_LEN (92 + (106 + FMT_LEN) * FELUCCA_UAC + 117 * FELUCCA_UAC_OUT - (FELUCCA_UAC_MIDI_LAST == 2))')
    s = replace(s, 'wvalue <= 1u && usb.config', 'wvalue <= 2u && usb.config')
    s = replace(s, 'uac.last = 0;', 'uac.last = (sd_pcm_frame){0,0};')
    s = replace(s, 'ua_ring[(r + i) & (UA_N - 1u)] = 0;', 'ua_ring[(r + i) & (UA_N - 1u)] = (sd_pcm_frame){0,0};')
    helper = '''static int32_t sd_pcm_read(const uint8_t *p, uint32_t width)
{
    uint32_t v=p[0]|(uint32_t)p[1]<<8;
    if(width==2u)return (int32_t)(int16_t)v*256;
    v|=(uint32_t)p[2]<<16;
    return (v&0x800000u)?(int32_t)v-16777216:(int32_t)v;
}
static uint32_t sd_pcm_rng=0x913ab267u;
static uint32_t sd_pcm_random(void){uint32_t x=sd_pcm_rng;x^=x<<13;x^=x>>17;x^=x<<5;return sd_pcm_rng=x;}
static void sd_pcm_write(uint8_t *p,uint32_t width,int32_t v)
{
    v=v>8388607?8388607:v<-8388608?-8388608:v;
    if(width==2u){
        if(v)v+=(int32_t)(sd_pcm_random()&255u)-(int32_t)(sd_pcm_random()&255u)+128;
        v>>=8;v=v>32767?32767:v<-32768?-32768:v;
    }
    uint32_t q=(uint32_t)v;p[0]=(uint8_t)q;p[1]=(uint8_t)(q>>8);
    if(width==3u)p[2]=(uint8_t)(q>>16);
}
'''
    s = replace(s, 'static inline int32_t uac_s16(', helper + '\nstatic inline int32_t uac_s16(')
    s = function(s, 'void uac_tap(const int32_t *out', '''static __attribute__((noinline)) void uac_tap(const int32_t *out,uint32_t n)
{
    uint32_t w=ua_w;if(!uac.feed)return;
    if(UA_N-(w-ua_r)<n){uac.overruns++;return;}
    for(uint32_t i=0;i<n;i++)ua_ring[(w+i)&(UA_N-1u)]=(sd_pcm_frame){out[2u*i],out[2u*i+1u]};
    RING_PUBLISH();ua_w=w+n;
}''')
    s = function(s, 'uint32_t uac_packet(uint32_t *d)', '''static uint32_t uac_packet(uint32_t *d)
{
    uint32_t n=44u,width=uac.alt==2u?3u:2u;
    uac.acc+=100u;if(uac.acc>=1000u){uac.acc-=1000u;n++;}
    uint32_t r=ua_r,fill=ua_w-r,k=0;
    if(uac.go){
        if(uac.fill_min>UA_HI){n++;uac.adj_up++;}
        else if(uac.fill_min<UA_LO){n--;uac.adj_down++;}
        k=fill<n?fill:n;if(k<n)uac.underruns++;
    }
    RING_PUBLISH();
    sd_pcm_frame last=uac.go?uac.last:(sd_pcm_frame){0,0};
    uint8_t *p=(uint8_t *)d;
    for(uint32_t i=0;i<n;i++){
        if(i<k)last=ua_ring[(r+i)&(UA_N-1u)];
        sd_pcm_write(p+2u*i*width,width,last.l);
        sd_pcm_write(p+(2u*i+1u)*width,width,last.r);
    }
    uac.last=last;RING_PUBLISH();ua_r=r+k;
    uac.pkts++;uac.frames+=n;return n;
}''')
    s = replace(s, 'n = (sie_rd(S_RXCOUNT1) | (sie_rd(S_RXCOUNT2) << 8)) / 4u;',
        'uint32_t width=uo.alt==2u?3u:2u;\n    n = (sie_rd(S_RXCOUNT1) | (sie_rd(S_RXCOUNT2) << 8)) / (2u*width);')
    s = replace(s, 'uo_ring[(w + i) & (UO_N - 1u)] = ep4rx[i];',
        'uo_ring[(w+i)&(UO_N-1u)]=(sd_pcm_frame){sd_pcm_read((uint8_t *)ep4rx+2u*i*width,width),sd_pcm_read((uint8_t *)ep4rx+(2u*i+1u)*width,width)};')
    s = replace(s, '(float)gain_q12 * (1.0f / 16.0f)', '(float)gain_q12 * (1.0f / 4096.0f)')
    s = replace(s, 'uint32_t k = pos >> 16, a = uo_ring[(r + k) & (UO_N - 1u)], b = uo_ring[(r + k + 1u) & (UO_N - 1u)];',
        'uint32_t k=pos>>16;sd_pcm_frame a=uo_ring[(r+k)&(UO_N-1u)],b=uo_ring[(r+k+1u)&(UO_N-1u)];')
    s = replace(s, '(float)(int16_t)a + ((float)(int16_t)b - (float)(int16_t)a)', '(float)a.l + ((float)b.l - (float)a.l)')
    s = replace(s, '(float)(int16_t)(a >> 16) + ((float)(int16_t)(b >> 16) - (float)(int16_t)(a >> 16))', '(float)a.r + ((float)b.r - (float)a.r)')
    s = replace(s, 'fm1_usb_ep4_send(ep4tx, n * 4u);', 'fm1_usb_ep4_send(ep4tx, n * (uac.alt==2u?6u:4u));')
    # Saadet's standard playback master mute/volume stays available to the OS.
    s=replace(s,'D_AC_HEADER((a), 42)','D_AC_HEADER((a), 52)')
    s=replace(s,'9, 0x24, 3, 4, 0x01, 0x03, 0, 3, 0,', '10, 0x24, 6, 5, 3, 1, 3, 0, 0, 0, 9, 0x24, 3, 4, 0x01, 0x03, 0, 5, 0,')
    s=replace(s,'117 * FELUCCA_UAC_OUT', '127 * FELUCCA_UAC_OUT')
    s=replace(s,'static void ep0_service(void)', '#if FELUCCA_UAC_OUT\n#include "usb_volume.h"\n#endif\nstatic void ep0_service(void)')
    s=replace(s,'    for (i = 0; i < 8u; i++)\n        s[i] = ep0buf[i];', '#if FELUCCA_UAC_OUT\n    if(sd_volume_pending){\n        int ok=sd_volume_data(ep0buf,sie_rd(S_COUNT0));if(ok)goto ack;goto stall;\n    }\n#endif\n    for (i = 0; i < 8u; i++)\n        s[i] = ep0buf[i];')
    s=replace(s,'    usb.setups++;', '    usb.setups++;\n#if FELUCCA_UAC_OUT\n    if(sd_volume_setup(s))return;\n#endif')
    s=replace(s,'        uac.e0_rx = 0;', '        uac.e0_rx = 0;\n#if FELUCCA_UAC_OUT\n        sd_volume_pending=0;\n#endif')
    s=replace(s,'    uo_ep4_reset();\n    uo_stream(0);', '    uo_ep4_reset();\n    uo_stream(0);\n    ua_host_volume_reset();')
    # These reset routines precede the control implementation.
    s=replace(s,'static void uo_ep4_reset(void)', 'static void ua_host_volume_reset(void);\nstatic void uo_ep4_reset(void)')
    s=replace(s,'        float l = (float)a.l', '        int32_t target=ua_host_mute?0:ua_host_target_q15;\n        ua_host_gain_q15+=(target-ua_host_gain_q15)/128;\n        if(ua_host_gain_q15!=target&&target-ua_host_gain_q15<128&&target-ua_host_gain_q15>-128)ua_host_gain_q15=target;\n        float volume=(float)ua_host_gain_q15*(1.0f/32768.0f);\n        float l = (float)a.l')
    s=replace(s,'(int32_t)(l * g)', '(int32_t)(l * g * volume)')
    s=replace(s,'(int32_t)(rr * g)', '(int32_t)(rr * g * volume)')
    # The calls into saadet_sysex_byte are indirect: sysex_byte runs from SRAM (.audio_text) and a direct branch
    # reaches only ~4 MB, which left the SMK-37 Elite 516 B of room (any growth before it in flash broke the link).
    # Raw streams reach the existing bounded native-bank parsers even when too
    # large for the base's app/editor frame collector. Real-time bytes survive.
    s = replace(s, 'static void sysex_byte(uint8_t b)\n{', 'static void sysex_byte(uint8_t b)\n{\n#ifndef FELUCCA_LOADER\n    { void (*volatile sx)(uint8_t) = saadet_sysex_byte; sx(b); }   /* (resident code: a direct branch reaches only ~4 MB of flash) */\n#endif')
    # Match Melodee's USB receive fix (998ca1a3, by Kerem Kilic): hosts can
    # deliver any SysEx byte as CIN F, including at a USB packet-list boundary.
    # Route those through both collectors before status handling can cancel F0/F7.
    s=replace(s,'    if (st >= 0x80u && st < 0xF8u) {', '''    if (cin == 0xFu && st < 0xF8u && (usb.sx_on || st == 0xF0u)) {
        sysex_byte((uint8_t)st);
        return;
    }
    if (st >= 0x80u && st < 0xF8u) {''')
    s=replace(s,'    if (st >= 0x80u && st < 0xF8u) {','    if (st >= 0x80u && st < 0xF8u) {\n#ifndef FELUCCA_LOADER\n        { void (*volatile sx)(uint8_t) = saadet_sysex_byte; sx((uint8_t)st); }   /* cancel an interrupted native bank (indirect, as above) */\n#endif')
    return s


def smk37_toml(source, model, name):
    """platform/fm1.toml for one SMK-37 model: its board and model, its USB product (the base adds " SMK-37")."""
    text = replace(source, 'usb_product = "Saadet FM-1"', f'usb_product = "Saadet {name}"')
    text = replace(text, 'o2_cflags = ["-DMELODEE_RAM_AUDIO=1"]', 'o2_cflags = ["-DMELODEE_RAM_AUDIO=1", "-DSAADET_SMK37=1"]')
    return f'board = "smk37"\nmodel = "{model}"\n' + text


def smk37_linker(source):
    """platform/app.ld (Saadet's sections) with the SMK's app slot, as the base's device/app_smk37.ld has it."""
    text = replace(source, 'XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0xADFBC /* the app slot (0x8DFBC) and 128 KB',
                   'XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0xB7FBC /* the app slot (0x97FBC) and 128 KB')
    return replace(text, '_app_xip_end = ORIGIN(XIP) + 0x8DFBC;', '_app_xip_end = ORIGIN(XIP) + 0x97FBC;')


def replace_once(s, old, new):
    if s.count(old) != 1:
        raise ValueError(f"Pinned fm1-base input changed ({s.count(old)} matches): {old[:90]!r}")
    return s.replace(old, new)


def body_at(s, signature, body):
    """replace the function that starts at `signature` (its exact first line) with `body`"""
    if s.count(signature) != 1:
        raise ValueError(f"Pinned fm1-base input changed: {signature[:90]!r}")
    start = s.index(signature)
    opening = s.index('{', start)
    level, end = 1, opening + 1
    while level:
        level += (s[end] == '{') - (s[end] == '}')
        end += 1
    return s[:start] + body.rstrip() + s[end:]


DAW_SCAN_STATE = r'''
/* Saadet's DAW mode (plat_daw; Saadet docs/smk37-ux/daw-mode.html): the scan at four times the rate (TIMER5 at 40 kHz,
 * main_fm1.c), a key judged as soon as its second contact's column is read, a button on its first closed reading, the
 * pads first in the converter's turns and sounded at the peak of their hit, the faders without the smoother. What counts
 * frames is scaled to keep its time. The converter takes ~40 us (smk_input_start), so it runs every other tick (50 us),
 * or every fourth if a conversion is ever not done by then. */
#define FM1_DAW_M 4u                      /* ticks per normal tick */
#define FM1_DAW_KEY_RELEASE 2u            /* frames (0.8 ms) with both contacts open: the key is up */
#define FM1_DAW_DEB_RELEASE 13u           /* frames (5.2 ms) open before a pressed button lets go: its bounce ignored */
#define FM1_DAW_PEAK_N 3u                 /* a pad hit: at most this many readings (1 ms apart), or its first that does
                                           * not rise */
static volatile uint8_t fm1_daw;
static uint8_t fm1__daw_ph, fm1__daw_slot, fm1__daw_br, fm1__daw_conv = 2u;   /* the converter's tick of its turn, the slot
                                                                               * (0..39), the breath's, ticks a turn */
static uint8_t fm1__col_keys[FM1_NCOL][6], fm1__col_nkeys[FM1_NCOL], fm1__col_btns[FM1_NCOL][4], fm1__col_nbtns[FM1_NCOL];
static uint8_t fm1__fdir[4];              /* a fader's last step: 1 up, 2 down (DAW: one more step the same way passes) */
'''

DAW_KEYS = r'''static void fm1__key(uint32_t k)            /* one key's two contacts (fm1__keys) */
{
    uint32_t c1 = FM1_KEY_C1[k], c2 = FM1_KEY_C2[k], st = fm1_in.kst[k];
    uint32_t s = ((fm1_in.raw[c1 >> 4] >> (c1 & 15u)) & 1u) | ((fm1_in.raw[c2 >> 4] >> (c2 & 15u)) & 1u) << 1;
    uint32_t on = (uint32_t)fm1__key_held(k);
    if (s == 2u)
        s = 3u;
    if (s == 0u) {
        if (st == 0u) {
            fm1_in.kcnt[k] = 0;
        } else if (++fm1_in.kcnt[k] >= (fm1_daw ? FM1_DAW_KEY_RELEASE : FM1_KEY_RELEASE)) {
            fm1_in.kcnt[k] = 0;
            fm1_in.kst[k] = 0;
            if (on)
                fm1__key_off(k);
        }
        return;
    }
    fm1_in.kcnt[k] = 0;
    if (s == st) {
        if (on && st == 1u && fm1_in.kopen[k] != 0xFFu)
            fm1_in.kopen[k]++;
        return;
    }
    if (st == 0u)
        fm1_in.kt0[k] = fm1_in.ticks;
    if (s == 3u) {
        if (!on)
            fm1__key_strike(k, 0);
        else if (st == 1u && fm1_in.kopen[k] >= FM1_KEY_RETRIG)
            fm1__key_strike(k, 1);
    } else if (st == 3u && on) {
        fm1_in.kt0[k] = fm1_in.ticks;
        fm1_in.kopen[k] = 0;
    }
    fm1_in.kst[k] = (uint8_t)s;
}
static void fm1__keys(void)
{
    uint32_t k;
    for (k = 0; k < FM1_NKEY37; k++)
        fm1__key(k);
    for (k = 0; k < FM1_NBTN; k++)
        fm1__btn(k, (fm1_in.raw[FM1_BTN[k] >> 4] >> (FM1_BTN[k] & 15u)) & 1u);
}
/* DAW mode: the keys whose second contact is in column p, and the buttons there, as soon as p is read (a key sounds the
 * tick its contact is seen, not at the frame's end; its first contact's row is at most a frame old) */
static void fm1__keys_col(uint32_t p)
{
    uint32_t i;
    for (i = 0; i < fm1__col_nkeys[p]; i++)
        fm1__key(fm1__col_keys[p][i]);
    for (i = 0; i < fm1__col_nbtns[p]; i++) {
        uint32_t b = fm1__col_btns[p][i];
        fm1__btn(b, (fm1_in.raw[p] >> (FM1_BTN[b] & 15u)) & 1u);
    }
}

'''

DAW_TICK = r'''/* DAW mode's turns of the converter (40 slots, two rounds of 20): the pads by address, mux A then B, and one of mux C
 * after every four; mux C's eight in turn. A pad is read every 20 conversions (1 ms), a fader, a wheel or the pedal
 * every 40 (2 ms) */
static inline uint32_t fm1__daw_mux(uint32_t i) { uint32_t q = i % 20u % 5u; return q < 4u ? (q & 1u) : 2u; }
static inline uint32_t fm1__daw_addr(uint32_t i)
{
    uint32_t s = i % 20u, q = s % 5u, g = s / 5u;
    return q < 4u ? g * 2u + (q >> 1) : (i / 20u) * 4u + g;
}
/* DAW mode's tick (fm1_input_tick): the column's keys and buttons judged at once; the converter's turn every
 * fm1__daw_conv ticks, its mux address held while it converts */
static void fm1__tick_daw(void)
{
    uint32_t p = fm1__tick_col, n = p + 1u == FM1_NCOL ? 0u : p + 1u, g = fm1__led_grp, ph = fm1__daw_ph, addr;
    fm1_in.ticks++;
    fm1_in.raw[p] = (uint8_t)fm1__rows();          /* the rows under word p's index, before its latch */
    fm1__keys_col(p);
    if (ph == 0u && fm1_an.pend) {
        uint32_t was = fm1_an.timeouts;
        fm1__an_take();
        if (fm1_an.timeouts != was)
            fm1__daw_conv = 4u;                      /* not done in 50 us: a turn every 100 us from now on */
    }
    if (p == 0u) {
        g = fm1__led_grp = (uint8_t)(g ^ 1u);
        fm1__commons(g);
        if (g == 0u && ++fm1__daw_br >= FM1_DAW_M) {  /* (the breath at its own pace) */
            fm1__daw_br = 0;
            fm1__breath_frame();
        }
    }
    fm1__sr_latch();
    if (fm1_an.con && ph == 0u) {
        fm1__daw_slot = (uint8_t)(fm1__daw_slot + 1u >= 40u ? 0u : fm1__daw_slot + 1u);
        fm1_an.mux = (uint8_t)fm1__daw_mux(fm1__daw_slot);
        fm1_an.addr = (uint8_t)fm1__daw_addr(fm1__daw_slot);
        fm1__an_start();
    }
    ph = ph + 1u >= fm1__daw_conv ? 0u : ph + 1u;  /* the next tick's: a new turn takes the next slot's address */
    addr = ph == 0u ? fm1__daw_addr(fm1__daw_slot + 1u >= 40u ? 0u : fm1__daw_slot + 1u) : fm1_an.addr;
    fm1__sr_shift(fm1__col_bits(n) | fm1__led_low16(n == 0u ? g ^ 1u : g, n, addr));
    fm1__tick_col = (uint8_t)n;
    fm1__daw_ph = (uint8_t)ph;
    if (n == 0u)
        fm1__frame();
}
'''

DAW_TRS = r'''#define TRS_NQ 64u                                /* notes and the like, in order */
#define TRS_NC 24u                                /* controllers: the latest value of each */
#define TRS_STUCK_TICKS 30u                       /* 3 ms at 10 kHz (scaled in DAW mode): a byte should take 0.32 ms */
#define TRS_STUCK_MAX 4u
static volatile uint32_t trs_nq[TRS_NQ], trs_nq_t[TRS_NQ], trs_nw, trs_nr;
static volatile uint32_t trs_cc[TRS_NC], trs_cc_t[TRS_NC], trs_cc_live;
static volatile uint8_t trs_rt[8];
static volatile uint32_t trs_rtw, trs_rtr;
static uint8_t trs_msg[3], trs_mlen, trs_mpos, trs_status, trs_rs = 1;   /* the message going out; running status */
static uint32_t trs_msg_t;
static uint32_t trs_bytes, trs_drops;              /* sent; not queued (full) or abandoned */
static uint32_t trs_lat_n, trs_lat_sum, trs_lat_max;   /* a message: queued to its last byte's start, ticks (plat_midi_lat) */
static uint8_t trs_wait, trs_stuck, trs_off, trs_user_off;
'''

DAW_TRS_PUT = r'''void plat_trs_running(int on)                    /* running status: a repeated status byte left out */
{
    trs_rs = (uint8_t)(on != 0);
    trs_status = 0;
}
/* a controller's slot (its status, and its number for CC and poly pressure); 0: it waits in order with the notes, as
 * bank select, the pedals and the channel modes do, whose order with the notes matters */
static uint32_t trs_key(uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xFFu, hi = st >> 4, d1 = (pkt >> 16) & 0x7Fu;
    if (hi == 0xBu && (d1 == 0u || d1 == 32u || (d1 >= 64u && d1 <= 69u) || d1 >= 120u))
        return 0u;
    if (hi == 0xBu || hi == 0xAu)
        return st | d1 << 8 | 1u << 16;
    if (hi == 0xDu || hi == 0xEu)
        return st | 1u << 16;
    return 0u;
}
static void trs_out_put(uint32_t pkt)             /* main loop or the tick, under plat_midi_send's lock */
{
    uint32_t n = trs_len(pkt), key, i, free = TRS_NC, now = fm1_ticks();
    if (!n || trs_off || trs_user_off)
        return;
    if ((pkt & 0xFu) == 15u) {                     /* real time: between any two bytes */
        if (trs_rtw - trs_rtr < 8u) {
            trs_rt[trs_rtw % 8u] = (uint8_t)(pkt >> 8);
            RING_PUBLISH();
            trs_rtw++;
        } else {
            trs_drops++;
        }
        return;
    }
    if ((key = trs_key(pkt))) {
        for (i = 0; i < TRS_NC; i++) {
            if ((trs_cc_live >> i) & 1u) {
                if (trs_key(trs_cc[i]) == key) {
                    trs_cc[i] = pkt;               /* the newer value, in the older one's place */
                    return;
                }
            } else if (free == TRS_NC) {
                free = i;
            }
        }
        if (free < TRS_NC) {
            trs_cc[free] = pkt;
            trs_cc_t[free] = now;
            trs_cc_live |= 1u << free;
            return;
        }
    }
    if (trs_nw - trs_nr >= TRS_NQ) {
        trs_drops++;
        return;
    }
    trs_nq[trs_nw % TRS_NQ] = pkt;
    trs_nq_t[trs_nw % TRS_NQ] = now;
    RING_PUBLISH();
    trs_nw++;
}
/* the next message: the notes first, then the controller waiting longest. Running status leaves out a status byte that
 * repeats; a note-off goes as a note-on at 0, so notes keep one status. 0: nothing waits */
static int trs_next(void)
{
    uint32_t pkt, st, i, best = TRS_NC;
    if (trs_nr != trs_nw) {
        RING_PUBLISH();
        pkt = trs_nq[trs_nr % TRS_NQ];
        trs_msg_t = trs_nq_t[trs_nr % TRS_NQ];
        trs_nr++;
    } else if (trs_cc_live) {
        for (i = 0; i < TRS_NC; i++)
            if (((trs_cc_live >> i) & 1u) && (best == TRS_NC || (int32_t)(trs_cc_t[i] - trs_cc_t[best]) < 0))
                best = i;
        pkt = trs_cc[best];
        trs_msg_t = trs_cc_t[best];
        trs_cc_live &= ~(1u << best);
    } else {
        return 0;
    }
    st = (pkt >> 8) & 0xFFu;
    trs_msg[0] = (uint8_t)st;
    trs_msg[1] = (uint8_t)(pkt >> 16);
    trs_msg[2] = (uint8_t)(pkt >> 24);
    if (trs_rs && (st & 0xF0u) == 0x80u) {
        st = 0x90u | (st & 15u);
        trs_msg[0] = (uint8_t)st;
        trs_msg[2] = 0;
    }
    trs_mlen = (uint8_t)trs_len(pkt);
    trs_mpos = 0;
    if (st >= 0xF0u)
        trs_status = 0;                            /* (system common ends running status) */
    else if (trs_rs && st == trs_status)
        trs_mpos = 1;
    else
        trs_status = (uint8_t)st;
    return 1;
}
static void trs_out_tick(void)                    /* TIMER5: one byte if the UART took the last */
{
    if (trs_rtr == trs_rtw && trs_mpos >= trs_mlen && trs_nr == trs_nw && !trs_cc_live)
        return;
    if (!fm1_uart1_tx_ready()) {
        if (++trs_wait < TRS_STUCK_TICKS * (fm1_daw ? FM1_DAW_M : 1u))
            return;
        trs_wait = 0;                              /* the UART never took it: the byte goes, and after a few */
        trs_drops++;                               /* the jack is given up until the next init */
        if (trs_mpos < trs_mlen)
            trs_mpos++;
        else if (trs_rtr != trs_rtw)
            trs_rtr++;
        trs_status = 0;
        if (++trs_stuck >= TRS_STUCK_MAX)
            trs_off = 1;
        return;
    }
    trs_wait = 0;
    trs_stuck = 0;
    if (trs_rtr != trs_rtw) {
        RING_PUBLISH();
        fm1_uart1_tx_byte(trs_rt[trs_rtr % 8u]);
        trs_rtr++;
        trs_bytes++;
        return;
    }
    if (trs_mpos >= trs_mlen && !trs_next())
        return;
    if (trs_mpos + 1u == trs_mlen) {               /* its last byte: from the queue to here */
        uint32_t d = fm1_ticks() - trs_msg_t;
        trs_lat_n++;
        trs_lat_sum += d;
        if (d > trs_lat_max)
            trs_lat_max = d;
    }
    fm1_uart1_tx_byte(trs_msg[trs_mpos++]);
    trs_bytes++;
}'''

DAW_PLAT = r'''
/* Saadet's DAW mode (fm1_daw, bsp boards/smk37/fm1_input.h): the scan's fast mode, the tick's input, the wheels and the
 * pedal read in the tick */
void plat_daw(int on) { fm1_daw = (uint8_t)(on != 0); }
int plat_daw_on(void) { return fm1_daw; }
void plat_daw_input(plat_daw_in_t *s, int take_knobs)   /* the TIMER5 tick only: the scan's own context, so no lock */
{
    uint32_t i;
    s->keys = (uint64_t)fm1_in.keys37_lo | (uint64_t)fm1_in.keys37_hi << 32;
    s->retrig = (uint64_t)fm1_in.keys37_retrig_lo | (uint64_t)fm1_in.keys37_retrig_hi << 32;
    fm1_in.keys37_retrig_lo = fm1_in.keys37_retrig_hi = 0;
    for (i = 0; i < FM1_NKEY37; i++)
        s->vel[i] = fm1_in.key_vel[i];
    s->pads = fm1_in.pads & 0xFFFFu;
    s->hit = fm1_in.pads_pressed & 0xFFFFu;
    fm1_in.pads_pressed = 0;
    for (i = 0; i < FM1_NPAD; i++) {
        s->pvel[i] = fm1_in.pad_vel[i];
        s->press[i] = fm1_in.pad_press[i];
    }
    for (i = 0; i < 4u; i++)
        s->fader[i] = fm1_in.fader[i];
    s->bend = (int16_t)smk_bend;
    s->mod = (uint8_t)smk_mod;
    s->pedal = smk_pedal_down;
    s->btn = fm1_in.buttons;
    for (i = 0; i < 8u; i++) {                     /* K1..K8 by the panel's roles and directions, as plat_enc reads
                                                    * them; K5 the virtual MASTER's knob */
        static const uint8_t ROLE[8] = {EN_K1, EN_K2, EN_K3, EN_K4, 255u, EN_SELECT, EN_ALGO, EN_PRESET};
        uint32_t e = ROLE[i] == 255u ? SMK_MASTER_ENC : panel.enc[ROLE[i]] % FM1_NENC;
        int32_t dir = ROLE[i] == 255u ? 1 : panel.dir[ROLE[i]];
        s->enc[i] = (int16_t)(take_knobs ? fm1_in.enc_steps[e] * dir : 0);
        if (take_knobs)
            fm1_in.enc_steps[e] = 0;
    }
}
static void smk_daw_tick(void)                     /* TIMER5 in DAW mode: the wheels and the pedal each ms, then the app */
{
    static uint32_t n;
    if (++n >= 10u * FM1_DAW_M) {
        n = 0;
        smk_analog_poll();
    }
    app_daw_tick();
}
'''


def smk37_daw(work):
    """Saadet's DAW mode on the SMK-37 (firmware/src/daw.c): the scan at 40 kHz judging each key as its column is read,
    the pads first in the converter's turns and sounded at their peak, MIDI made and sent inside the scan's tick, the TRS
    jack's queues (notes before controllers, running status), and the latency figures."""
    p=work/'bsp/boards/smk37/fm1_input.h';s=p.read_text()
    s=replace_once(s,'static uint32_t fm1__sr_word_ram;         /* the word the SPI2 DMA reads (RAM) */\n',
        'static uint32_t fm1__sr_word_ram;         /* the word the SPI2 DMA reads (RAM) */\n'+DAW_SCAN_STATE)
    s=replace_once(s,'    if (++*c < (on ? FM1_DEB_RELEASE : FM1_DEB_PRESS))\n',
        '    if (++*c < (on ? (fm1_daw ? FM1_DAW_DEB_RELEASE : FM1_DEB_RELEASE) : (fm1_daw ? 1u : FM1_DEB_PRESS)))\n')
    s=replace_once(s,'    uint32_t t = 10u + (fm1_in.ticks - fm1_in.kt0[k]), x = t <= 0x3FEu ? 0x3FFu - t : 1u;\n',
        '    uint32_t d = fm1_in.ticks - fm1_in.kt0[k];\n'
        '    uint32_t t = 10u + (fm1_daw ? (d + FM1_DAW_M / 2u) / FM1_DAW_M : d), x = t <= 0x3FEu ? 0x3FFu - t : 1u;\n')
    start=s.index('static void fm1__keys(void)\n{')
    end=s.index('/* ---- once a frame: the encoders')
    s=s[:start]+DAW_KEYS+s[end:]
    s=replace_once(s,'    fm1__keys();\n    for (e = 0; e < FM1_NENC; e++) {','    if (!fm1_daw)\n        fm1__keys();\n    for (e = 0; e < FM1_NENC; e++) {')
    s=replace_once(s,'++fm1_in.enc_still[e] == FM1_REST_FRAMES &&','++fm1_in.enc_still[e] == (fm1_daw ? FM1_REST_FRAMES * FM1_DAW_M : FM1_REST_FRAMES) &&')
    s=replace_once(s,'(uint32_t)(fm1_in.frames - fm1_in.enc_dfr[e]) <= FM1_ENC_GO ?',
        '(uint32_t)(fm1_in.frames - fm1_in.enc_dfr[e]) <= (fm1_daw ? FM1_ENC_GO * FM1_DAW_M : FM1_ENC_GO) ?')
    s=replace_once(s,'''        if (v > fm1_in.ppeak[p])
            fm1_in.ppeak[p] = (uint16_t)v;
        if (++fm1_in.pn[p] < FM1_PAD_PEAK_N)
            return;
''','''        if (!fm1_daw || v > fm1_in.ppeak[p]) {        /* (DAW: a reading that does not rise is the peak's end) */
            if (v > fm1_in.ppeak[p])
                fm1_in.ppeak[p] = (uint16_t)v;
            if (++fm1_in.pn[p] < (fm1_daw ? FM1_DAW_PEAK_N : FM1_PAD_PEAK_N))
                return;
        }
''')
    s=replace_once(s,'        acc += ((int32_t)m * 16 - acc) / 4;\n','        acc += ((int32_t)m * 16 - acc) / (fm1_daw ? 1 : 4);\n')
    s=replace_once(s,'''        if (n > f + 1u || n + 1u < f || (n != f && (n == 0u || n == 127u)))
            fm1_in.fader[i] = (uint8_t)n;
''','''        if (n > f + 1u || n + 1u < f || (n != f && (n == 0u || n == 127u)) ||
            (fm1_daw && (n == f + 1u ? fm1__fdir[i] == 1u : n + 1u == f && fm1__fdir[i] == 2u))) {
            if (n != f)
                fm1__fdir[i] = (uint8_t)(n > f ? 1u : 2u);
            fm1_in.fader[i] = (uint8_t)n;
        }
''')
    s=replace_once(s,'fm1_in.wheel[w] = (uint16_t)((int32_t)fm1_in.wheel[w] + ((int32_t)v - (int32_t)fm1_in.wheel[w]) / 4);',
        'fm1_in.wheel[w] = (uint16_t)((int32_t)fm1_in.wheel[w] + ((int32_t)v - (int32_t)fm1_in.wheel[w]) / (fm1_daw ? 2 : 4));')
    s=replace_once(s,'    fm1__trim_load();\n}','''    for (i = 0; i < FM1_NKEY37; i++) {             /* DAW mode's lists: the keys and buttons each column ends */
        uint32_t c = FM1_KEY_C2[i] >> 4;
        if (fm1__col_nkeys[c] < 6u)
            fm1__col_keys[c][fm1__col_nkeys[c]++] = (uint8_t)i;
    }
    for (i = 0; i < FM1_NBTN; i++) {
        uint32_t c = FM1_BTN[i] >> 4;
        if (fm1__col_nbtns[c] < 4u)
            fm1__col_btns[c][fm1__col_nbtns[c]++] = (uint8_t)i;
    }
    fm1__trim_load();
}''')
    s=replace_once(s,'/* one column per call, from the timer ISR (see top) */\nstatic void fm1_input_tick(void)\n{\n'
        '    uint32_t p = fm1__tick_col, n = p + 1u == FM1_NCOL ? 0u : p + 1u, g = fm1__led_grp;\n',
        DAW_TICK+'/* one column per call, from the timer ISR (see top) */\nstatic void fm1_input_tick(void)\n{\n'
        '    uint32_t p = fm1__tick_col, n = p + 1u == FM1_NCOL ? 0u : p + 1u, g = fm1__led_grp;\n'
        '    if (fm1_daw) {\n        fm1__tick_daw();\n        return;\n    }\n')
    p.write_text('/* Saadet DAW mode scan Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'device/midi_trs_out.c';s=p.read_text()
    start=s.index('#define TRS_RING 256u')
    end=s.index('static void uart_midi_init(void)')
    s=s[:start]+DAW_TRS+'\n'+s[end:]
    start=s.index('static void trs_out_put(uint32_t pkt)')
    s=body_at(s,'static void trs_out_put(uint32_t pkt)','')
    s=s[:start]+DAW_TRS_PUT.split('static void trs_out_tick(void)')[0]+s[start:]
    s=body_at(s,'static void trs_out_tick(void)','static void trs_out_tick(void)'+DAW_TRS_PUT.split('static void trs_out_tick(void)')[1])
    p.write_text('/* Saadet: the jack\'s queues and running status Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'bsp/chip/usb.c';s=p.read_text()
    s=replace_once(s,'static void ep1_tx(void)\n{','''static uint32_t usb_lat_t, usb_lat_n, usb_lat_sum, usb_lat_max;   /* Saadet: a packet armed, until the host took it, ticks
                                                                   * (plat_midi_lat) */
static void ep1_tx(void)
{''')
    s=replace_once(s,'    fm1_usb_ep_send(1, ep1tx, n);\n    sie_wr(S_TXCSR1, sie_rd(S_TXCSR1) | 0x01u);\n    usb.tx_pkts++;\n}\n',
        '''    fm1_usb_ep_send(1, ep1tx, n);
    sie_wr(S_TXCSR1, sie_rd(S_TXCSR1) | 0x01u);
    usb.tx_pkts++;
    if (!usb_lat_t)
        usb_lat_t = fm1_ticks() | 1u;
}
static void usb_lat_poll(void)                          /* TIMER5, not nested: has the host taken the packet? */
{
    uint32_t d;
    if (!usb_lat_t)
        return;
    sie_wr(S_INDEX, 1);
    if (sie_rd(S_TXCSR1) & 0x01u)
        return;
    d = fm1_ticks() - usb_lat_t;
    usb_lat_t = 0;
    usb_lat_n++;
    usb_lat_sum += d;
    if (d > usb_lat_max)
        usb_lat_max = d;
}
''')
    p.write_text(s)

    p=work/'device/plat_smk37.c';s=p.read_text()
    s=replace_once(s,'    return on ? fm1_enc_take(SMK_MASTER_ENC) : 0;\n',
        '    return on && !fm1_daw ? fm1_enc_take(SMK_MASTER_ENC) : 0;   /* (DAW mode: the tick takes it) */\n')
    s=replace_once(s,'    smk_analog_poll();\n    if (s) {','    if (!fm1_daw)                                  /* (DAW mode: the tick reads them) */\n        smk_analog_poll();\n    if (s) {')
    s=replace_once(s,'    if (!smk_pad_dirty)\n        return;\n    smk_pad_dirty = 0;\n','''    if (!smk_pad_dirty)
        return;
    if (fm1_daw)                                   /* DAW mode: a hit's peak being read; the frame would drop it */
        for (i = 0; i < NPADS; i++)
            if (fm1_in.pst[i] == 1u)
                return;
    smk_pad_dirty = 0;
''')
    s=s.rstrip()+'\n'+DAW_PLAT
    p.write_text(s)

    p=work/'bsp/chip/fm1_timer.h';s=p.read_text()
    s=replace_once(s,'FM1_INLINE void fm1_timer5_ack(void) { FM1_T5_CON |= 0x4000u; }\n',
        'FM1_INLINE void fm1_timer5_ack(void) { FM1_T5_CON |= 0x4000u; }\n'
        '/* Saadet: the tick\'s period in 6 MHz counts (DAW mode: 150, 40 kHz), from its ISR right after the ack */\n'
        'FM1_INLINE void fm1_timer5_period(uint32_t prd) { FM1_T5_PRD = prd; }\n')
    p.write_text('/* Saadet: the tick\'s period Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'device/main_fm1.c';s=p.read_text()
    s=replace_once(s,'    fm1_timer5_ack();\n    {\n        uint32_t now = fm1_ticks(), gap','''    fm1_timer5_ack();
#if PLAT_SMK37
    {   /* Saadet's DAW mode: the tick at 40 kHz; the dividers below keep USB's 2 kHz poll and the app's 1 kHz tick */
        static uint8_t rate;
        if (rate != fm1_daw) {
            rate = fm1_daw;
            fm1_timer5_period(rate ? 600u / FM1_DAW_M : 600u);
            sub = 0;
        }
    }
#endif
    {
        uint32_t now = fm1_ticks(), gap''')
    s=replace_once(s,'    fm1_input_tick();\n#if PLAT_SMK37 && FM1B_TRS\n','''    fm1_input_tick();
#if PLAT_SMK37
    if (fm1_daw) {                                  /* DAW mode: the app makes its MIDI from what the scan just saw */
        in_tick = 1;
        smk_daw_tick();
        in_tick = 0;
    }
#endif
#if PLAT_SMK37 && FM1B_TRS
''')
    s=replace_once(s,'    if (sub % 5u == 0u) {\n','    if (sub % (fm1_daw ? 5u * FM1_DAW_M : 5u) == 0u) {\n')
    s=replace_once(s,'#ifdef APP_TICK\n    if (sub == 0u) {','''#if PLAT_SMK37
    if (fm1_daw && !fm1b_dbg.in_audio && usb.up && usb.config
#if FELUCCA_USB_HOST
        && !uh.on
#endif
        ) {
        ep1_tx();                                   /* DAW mode: what the tick queued goes now, not at the next poll */
        usb_lat_poll();
    }
#endif
#ifdef APP_TICK
    if (sub == 0u) {''')
    s=replace_once(s,'    if (++sub == 10u)\n        sub = 0;\n','    if (++sub >= (fm1_daw ? 10u * FM1_DAW_M : 10u))\n        sub = 0;\n')
    s=replace_once(s,'extern void isr_timer5(void);\n','''extern void isr_timer5(void);
#if PLAT_SMK37
void plat_midi_lat(uint32_t *v)                     /* Saadet: the latency figures since the last call (plat.h) */
{
    uint32_t f = plat_lock();
    v[0] = usb_lat_n;
    v[1] = usb_lat_n ? usb_lat_sum / usb_lat_n / FM1_TICKS_PER_US : 0u;
    v[2] = usb_lat_max / FM1_TICKS_PER_US;
#if FM1B_TRS
    v[3] = trs_lat_n;
    v[4] = trs_lat_n ? trs_lat_sum / trs_lat_n / FM1_TICKS_PER_US : 0u;
    v[5] = trs_lat_max / FM1_TICKS_PER_US;
    trs_lat_n = trs_lat_sum = trs_lat_max = 0;
#else
    v[3] = v[4] = v[5] = 0;
#endif
    v[6] = t5_run_max;
    v[7] = t5_gap_max;
    usb_lat_n = usb_lat_sum = usb_lat_max = 0;
    plat_unlock(f);
}
#endif
''')
    p.write_text(s)

    p=work/'include/plat.h';s=p.read_text()
    s=replace_once(s,"int app_sounding(void);               /* Saadet: a note sounding; MASTER's save waits for quiet */\n",
        """int app_sounding(void);               /* Saadet: a note sounding; MASTER's save waits for quiet */
typedef struct {                       /* Saadet's DAW mode: what the scan has, for its tick */
    uint64_t keys, retrig;             /* the 37 keys held (bit 0 = C3); struck again since the last call */
    uint8_t vel[37];
    uint32_t pads, hit;                /* held; hit since the last call */
    uint8_t pvel[16], press[16], fader[4];
    int16_t bend;
    uint8_t mod, pedal;
    uint32_t btn;                      /* the board's 18 buttons in its own order (bsp boards/smk37/fm1_input.h FM1_BTN) */
    int16_t enc[8];                    /* K1..K8's detents since the last call, when taken */
} plat_daw_in_t;
void plat_daw(int on);                 /* Saadet's DAW mode: the scan at 40 kHz and MIDI from its tick (app_daw_tick) */
int plat_daw_on(void);
void plat_daw_input(plat_daw_in_t *s, int take_knobs);   /* the tick only: what the scan has; edges and detents taken */
void plat_trs_running(int on);         /* the TRS jack's running status (on: a note-off goes as a note-on at velocity 0) */
void plat_midi_lat(uint32_t *v);       /* since the last call: [0..2] USB packets the host took, their mean and longest
                                        * wait (us); [3..5] TRS messages, queued to their last byte; [6] the tick's
                                        * longest run, [7] its longest gap (us) */
void app_daw_tick(void);               /* the app, from TIMER5 in DAW mode (in_tick: MIDI goes without a lock) */
""")
    p.write_text(s)

    p=work/'host/plat_host.c';s=p.read_text()
    s=replace_once(s,'void plat_master_set(uint32_t q12) { master = q12 > 4096u ? 4096u : q12; }\n',
        '''void plat_master_set(uint32_t q12) { master = q12 > 4096u ? 4096u : q12; }
/* Saadet's DAW mode: the scan's fast mode is the board's; the simulator has none */
void plat_daw(int on) { (void)on; }
int plat_daw_on(void) { return 0; }
void plat_daw_input(plat_daw_in_t *s, int take_knobs) { (void)take_knobs; memset(s, 0, sizeof *s); }
void plat_trs_running(int on) { (void)on; }
void plat_midi_lat(uint32_t *v) { memset(v, 0, 8u * sizeof *v); }
''')
    p.write_text(s)


def apply(work, board="fm1", model=None, product="Saadet"):
    smk = board == "smk37"
    if smk:
        # The main loop starts after the jack's settling window (the boot's own delays are most of it), so the rest level
        # was never read: it stayed 0, any reading above the step read as the pedal down, sustain on for the first minute.
        # The first look after settling, as the pitch wheel's centre.
        p=work/'device/plat_smk37.c';s=p.read_text()
        s=replace(s,'    if (fm1_in.frames < SMK_SETTLE_FRAMES) {\n        smk_pedal_rest = r;\n        return;\n    }\n    if (!smk_pc) {\n',
            '    if (fm1_in.frames < SMK_SETTLE_FRAMES)\n        return;\n    if (!smk_pc) {\n        smk_pedal_rest = r;\n')
        # K5 is the virtual MASTER, except while Saadet's 8 KNOBS bank has it (firmware/src/ui_smk.c): then the app takes
        # its detents through plat_k5_lend and the level stays where it is.
        s=replace(s,'static void smk_main_poll(void)','''/* Saadet: K5 lent to the app (on), its detents since the last call; lent, it turns no MASTER */
static uint8_t smk_k5_lent;
int32_t plat_k5_lend(int on)
{
    smk_k5_lent = (uint8_t)(on != 0);
    return on ? fm1_enc_take(SMK_MASTER_ENC) : 0;
}
static void smk_main_poll(void)''')
        s=replace(s,'    int32_t s = fm1_enc_take(SMK_MASTER_ENC);\n','    int32_t s = smk_k5_lent ? 0 : fm1_enc_take(SMK_MASTER_ENC);\n')
        # MASTER's level is kept in the panel object 2 s after the last turn. A flash write stops the audio (3 missed
        # renders for each write under held notes, measured on an Elite 2026-11-05: docs/SMK37_PORT.md), so a turn with a
        # note held sounded broken. The save waits for quiet, as Saadet's settings writes do; the level applies at once.
        s=replace(s,'    if (smk_master_t && fm1_ms - smk_master_t >= SMK_MASTER_SAVE_MS) {\n',
            '    if (smk_master_t && fm1_ms - smk_master_t >= SMK_MASTER_SAVE_MS && !app_sounding()) {\n')
        p.write_text('/* Saadet pedal rest fix, K5 lending and the quiet MASTER save Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
        p=work/'include/plat.h';s=p.read_text()
        s=replace(s,"void plat_master_set(uint32_t q12);    /* the virtual MASTER's level, 0..4096 */\n",
                  "void plat_master_set(uint32_t q12);    /* the virtual MASTER's level, 0..4096 */\n"
                  "int32_t plat_k5_lend(int on);         /* Saadet: on, K5 turns no MASTER; its detents since the last call */\n"
                  "int app_sounding(void);               /* Saadet: a note sounding; MASTER's save waits for quiet */\n")
        p.write_text('/* Saadet K5 lending and the quiet MASTER save Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
        smk37_daw(work)
    p=work/'tools/build.py';s=p.read_text()
    s=replace(s,'    img = bytearray((OUT / "text.bin").read_bytes())', '    tc("common/bin/objcopy", "-O", "binary", "-j", ".audio_text", elf, OUT / "audio.bin")\n    img = bytearray((OUT / "text.bin").read_bytes())')
    s=replace(s,'    (OUT / (NAME + ".dis")).write_text(dis)', '    (OUT / (NAME + ".dis")).write_text(dis)\n    (OUT / (NAME + ".symbols")).write_text(syms)')
    if smk:
        # The generated fm1.toml (tools/build_base.py), and each model's outputs apart from the FM-1's: tests and the
        # FM-1's tools read platform/build's saadet.bin.
        s=replace(s,'CONF = read_conf(APP / "fm1.toml")','CONF = read_conf(SRC / "saadet-fm1.toml")')
        s=replace(s,'    OUT = APP / "build"\n','    OUT = APP / "build" / f"smk37-{MODEL}"\n')
        # A release's identity ends in three digits at most on the SMK-37 (compatibility): its prefix's 9, then the major
        # and minor version one digit each ("SMK-37 Elite_910" for 1.0.x; a patch release keeps its minor's identity).
        # The development build's stays "SMK-37 Elite_900".
        s=replace(s,'        PRODUCT = prefix + "%02d%02d%02d" % (int(m[1]), int(m[2]), int(m[3] or 0))\n',
            '        if int(m[1]) > 9 or int(m[2]) > 9:\n'
            '            raise SystemExit(f"--release {a.release}: an SMK-37 identity has one digit each for the major and minor")\n'
            '        PRODUCT = prefix + "%d%d" % (int(m[1]), int(m[2]))\n')
    p.write_text(s)
    # boot_pack: the resident audio code is a load image too, and much the largest. Its own record after .data's.
    p=work/'tools/boot_pack.py';s=p.read_text()
    s=replace(s,"SECTIONS = ('ramtext.bin', 'data.bin')","SECTIONS = ('ramtext.bin', 'data.bin', 'audio.bin')")
    p.write_text(s)
    p=work/'bsp/chip/fm1_guard.h';s=p.read_text()
    s=replace(s,'re = (uint32_t)(uintptr_t)_rt_end;', 're = (uint32_t)(uintptr_t)_sd_exec_end;')
    s=replace(s,'static void fm1_guard_enable(', 'extern uint32_t _sd_exec_end[];\nstatic void fm1_guard_enable(')
    p.write_text(s)
    p=work/'bsp/chip/usb.c';s=patch_usb(p.read_text());p.write_text('/* Saadet integration modifications Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
    p=work/'device/main_fm1.c';s=p.read_text()
    # Use Melodee's complete stock V15 supply sequence and checked result,
    # rather than the base's two-rail-only raises. CPU1 stays held until the
    # DCDC/LDO mode, IO supplies and CPU/SRAM supplies have all verified.
    start=s.index('        for (rails_tries = 1;')
    # The base starts the stock 360 MHz clock here too: that stays, and only the supplies are Saadet's.
    end=s.index('        fm1_clock_read(clock_boot);',start)
    s=s[:start]+'        rails_tries = 1;\n        sd_power_init(); /* Melodee stock V15 power setup; CPU1 held, IRQs off */\n'+s[end:]
    # Melodee firmware/src/main.c defers the PC limits until CPU1's bounded
    # handshake returns: CPU1 first executes mask-ROM outside our XIP/SRAM
    # windows. Enabling them in cstart faults that bootstrap (DBG bit 10).
    # Keep stack/write/bus guards on throughout, and arm PC limits even when
    # app_init skips CPU1 or the handshake stops it on timeout.
    s=replace(s,'    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);',
        '    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS);')
    s=replace(s,'    app_init();                                     /* the app\'s engine and its saved state (or defaults) */',
        '    app_init();                                     /* the app\'s engine and its saved state (or defaults) */\n'
        '    fm1_guard_enable(FM1_GUARD_PC);                  /* CPU1 has left mask-ROM, or is held after timeout */')
    # Include the already-recorded causes, so an on-device CPU exception can
    # be distinguished from a stack, PC-limit or invalid-bus fault over USB.
    s=replace(s,'        for (k = (int)FM1_CRASH_CTX_N - 1;',
        '        { char cause[]="emu 00000000 dbg 00000000";\n'
        '          hexs(cause+4,fm1_crash.emu); cause[12]=\' \';\n'
        '          hexs(cause+17,fm1_crash.dbg); log_line_send(cause); }\n'
        '        for (k = (int)FM1_CRASH_CTX_N - 1;')
    s=replace(s,'static void render_block(int32_t *o)','#include "ceiling.h"\nstatic void render_block(int32_t *o)')
    ceiling='            sd_ceiling(o + 2u * k, REND_FRAMES); /* physical -6 dB ceiling after native USB capture/playback */\n'
    # The base's device/uac_mix.h already takes the capture before the computer's audio: only the ceiling.
    s=replace(s,'#if FM1B_BT_AUDIO\n            if (own_bta_feed(', ceiling+'#if FM1B_BT_AUDIO\n            if (own_bta_feed(')
    s=replace(s,'    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;', '    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;\n    saadet_deadline(us,budget);')
    # The stack's counters on the log are BLE_DIAG's, which Saadet builds without (Melodee's setting).
    s=replace(s,"#if FM1B_BLE_OWN\n    {   /* the own stack's link layer:","#if FM1B_BLE_OWN\n#if BLE_DIAG\n    {   /* the own stack's link layer:")
    s=replace(s,"        log_line_send(b);\n    }\n#else\n    {   /* the radio's tasks' deepest stacks","        log_line_send(b);\n    }\n#endif\n#else\n    {   /* the radio's tasks' deepest stacks")
    # The platform's render/tick closure includes P33 and matrix helpers also
    # used during early boot. Initialize their code AND far-call pointers before
    # the first platform helper executes; clear POOL before copying code into it.
    start=s.index('void fm1_cstart(void)')
    clear=s.index('    for (d = _bss_start;',start)
    end=s.index('    fm1_mailbox_clear();',clear)
    init=s[clear:end]
    # Every load image is packed (fm1.toml boot_pack), and a build that is not fails at its checks: the plain copy goes.
    # .audio_text lies in the pool: the decoder's tables at its start are cleared after, around the code just unpacked.
    i=init.index('    if (_rt_load[0] == BOOT_LZMA_MAGIC) {')
    init=init[:i]+'''    {
        const uint32_t *at = boot_image(_rt_load, _rt_start, _rt_end);
        at = boot_image(at, _data_start, _data_end);
        (void)boot_image(at, _sd_audio_start, _sd_audio_end);
    }
    for (d = _pool_start; d < _sd_audio_start; d++)
        *d = 0;
    for (d = _sd_audio_end; d < _pool_end; d++)
        *d = 0;
'''
    s=s[:clear]+s[end:]
    at=s.index('    fm1_time_init();',start)
    s=s[:at]+init+s[at:]
    s=replace(s,'extern uint32_t _data_start[]', 'extern uint32_t _sd_audio_start[],_sd_audio_end[];\nextern uint32_t _data_start[]')
    s=replace(s,'    uint32_t *s, *d, p3, src, wdt;\n#if FM1B_CPU2\n    fm1_cpu1_stop();','    uint32_t *d, p3, src, wdt;\n#if FM1B_CPU2\n    fm1_cpu1_stop();')
    p.write_text('/* Saadet integration modifications Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'bsp/chip/fm1_irq.h';s=p.read_text()
    # Match Melodee's CPU0 fp32 policy (firmware/hal/fm1_irq.h,
    # 97357ab). CPU1 already uses it in fm1_core1_main. Inexact arithmetic
    # and quiet filter tails are normal, not reasons to reset the synth.
    s=replace(s,'    FM1_EMU_CON &= ~(1u << 2);',
        '    FM1_EMU_CON &= ~((1u << 2) | (31u << 16)); /* Melodee: div0 and fp32 traps off, stack guard retained */')
    s=replace(s,'void fm1_fault_c(uint32_t *f)\n{','void fm1_fault_c(uint32_t *f)\n{\n    if(sd_fault_frame(f))return;')
    p.write_text('/* Saadet CPU1 recovery modifications Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
    require((work/'bsp/chip/fm1_vec.S').read_text(),'fm1_fault_c returns only after a fault of the second core')  # upstream has the resume

    if not smk:
        # Skipped on the SMK: its LEDs take the board's own levels (platform/app.c sd_lights), and the base's panel
        # map alone holds the 18 buttons (the UI keeps the FM-1's default ids, so calibration has nothing to tell it).
        p=work/'bsp/boards/fm1/fm1_input.h';s=p.read_text()
        s=replace(s,'#define FM1__LIT(c) (fm1_led[c] |', 'static volatile uint8_t sd_led_planes[3][11],sd_led_masks[3];\nstatic uint8_t sd_led_phase;\n#define SD_LED_PLANE(c,p) ((sd_led_masks[p]!=255u && !(sd_led_phase&sd_led_masks[p]))?sd_led_planes[p][c]:0u)\n#define FM1__LIT(c) (fm1_led[c] | SD_LED_PLANE(c,0) | SD_LED_PLANE(c,1) | SD_LED_PLANE(c,2) |')
        s=replace(s,'if (p == 0u)\n        fm1__breath_frame();','if (p == 0u) { sd_led_phase++; fm1__breath_frame(); }')
        p.write_text('/* Saadet LED planes Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
        p=work/'device/panel.c';s=p.read_text()
        s=replace(s,'    panel.magic = PANEL_MAGIC;\n    plat_store_save', '    panel.magic = PANEL_MAGIC;\n    saadet_panel_calibrated(panel.btn,panel.enc,panel.dir);\n    plat_store_save')
        p.write_text('/* Saadet calibration bridge Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    # Bluetooth is the own stack (fm1.toml ble_stack = "own"): JieLi's libraries, shim and MIDI service are not built. Its
    # files are Melodee's copy with fm1-base's link fixes, kept in platform/ble (docs/BLE_MIGRATION.md): they replace the
    # base's bt/ble and the two radio drivers Melodee changed. fm1_rf_cal.h and the start-up tables stay felucca-bsp's,
    # which are the same.
    ble=Path(__file__).resolve().parents[1]/'platform/ble'
    shutil.rmtree(work/'bt/ble')
    (work/'bt/ble').mkdir()
    for f in ble.iterdir():
        if f.is_file():
            shutil.copyfile(f,work/'bt/ble'/f.name)
    for f in (ble/'hal').iterdir():
        shutil.copyfile(f,work/'bsp/chip'/f.name)
    # Melodee's settings for the stack (firmware/src/midi_ble.h): the read before the subscription, stock's radio-tested
    # 27-octet PDUs, no diagnostics, and its big buffers in the pool. Saadet's name, as it has always been.
    p=work/'device/bt_own.c';s=p.read_text()
    s=replace(s,'#define BLE_DEVICE_NAME "FM-1" ',f"""#define BLE_NAME_HEX 0
#define BLE_DIAG 0
#define BLE_MIDI_INITIAL_READ 1
#define BLE_LL_MAX_OCTETS 27u
#define BLE_BARRIER() RING_PUBLISH()
#define BLE_DMA_MEMORY __attribute__((section(".pool"), aligned(4)))
#define FM1_RF_CAL_MEMORY __attribute__((section(".pool")))
#define BLE_DEVICE_NAME "{product}" """)
    s=replace(s,'#include "ble_stack.c"\n','#include "ble_stack.c"\n#include "ble_vm.c"\n')
    # the calibration: stored first, then measured (ble_own.h); its copy kept with the address
    s=replace(s,'    uint8_t bta_mem[4 * 40];','    uint8_t sd_rf[BLE_RF_COPY_SIZE];              /* the stock trims\' copy (ble_own.h) */\n    uint8_t bta_mem[4 * 40];')
    s=replace(s,"""    fm1_rf_cal_on = 1;                            /* (our own measurement, not a stored 187) */
    ble_hw_wl82_start(&OWN_TRIMS);                /* the radio's start-up, its calibration (crystal ramp from RAM) */
    own_cal_log();
""","""    {
        struct ble_rf_trims trims;
        sd_own_trims(&trims);                     /* stored, else measured (fm1_rf_cal_on) */
        ble_hw_wl82_start(&trims);                /* the radio's start-up, its calibration (crystal ramp from RAM) */
    }
    if (fm1_rf_cal_on)
        own_cal_log();
""")
    s=replace(s,'static void ble_start(void)\n','static void sd_own_trims(struct ble_rf_trims *use);\nstatic void ble_start(void)\n')
    # off while connecting out: the link layer stops initiating and does not tell the host, which would wait for ever
    s=replace(s,"""        own_held(1);
        ble_enable(on);
        own_held(0);
    }
    if (!on)
        shim_log("switched off");""","""        own_held(1);
        if (!on)
            ble_central_cancel();
        ble_enable(on);
        own_held(0);
    }
    if (!on)
        shim_log("switched off");""")
    s=replace(s,'#include "bt_own_central.c"\n','#include "bt_own_central.c"\n#include "saadet_ble_own.h"\n')
    p.write_text('/* Saadet settings, name and bridge Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
    (work/'device/saadet_ble_own.h').write_text((Path(__file__).resolve().parents[1]/'platform/ble_own.h').read_text())
    # The last device and the attempts are the bridge's (ble_own.h): its plat_ble_scan and plat_ble_connect, its rounds
    # of scanning hidden from the page, which would stop them.
    p=work/'device/bt_own_central.c';s=p.read_text()
    s=replace(s,"    (void)k;                                      /* (a device's bond is not kept yet: it pairs again next time) */\n",
              '    sd_own_keys(k);\n')
    s=replace(s,'static struct ble_scan_tab own_scan;',"""static void sd_own_keys(const struct ble_keys *k);
static void sd_own_poll(void);
static uint8_t sd_relink_scanning(void);
static struct ble_scan_tab own_scan;""")
    s=replace(s,"""static void own_central_poll(void)                /* ble_poll: the scan's reports into the table */
{
""","""static void own_central_poll(void)                /* ble_poll: the scan's reports into the table */
{
    sd_own_poll();
""")
    for name in ('void plat_ble_scan(int on)','int plat_ble_connect(int i)'):
        s=function(s,name,'')
    s=replace(s,'return ble_ll_scanning() ? BLE_DEV_SCANNING : BLE_DEV_OFF;','return ble_ll_scanning() && !sd_relink_scanning() ? BLE_DEV_SCANNING : BLE_DEV_OFF;')
    p.write_text('/* Saadet bridge calls Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
    # A scan wished for while a computer was connected shows as off, so leaving the page must end it too: else the wish
    # stays, and the radio scans instead of advertising when the computer goes.
    p=work/'lib/btdev.c';s=p.read_text()
    s=replace(s,'    } else if (!up && d == BLE_DEV_SCANNING) {\n','    } else if (!up && (d == BLE_DEV_SCANNING || bd.up)) {\n')
    p.write_text('/* Saadet: the end of a scan wish Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'host/plat_host.c';s=p.read_text()
    s=replace(s,'        } else if (!strcmp(cmd, "midi")) {', '''        } else if (!strcmp(cmd, "mididev")) {
            min_q[mi_w % MQ] = mk_pkt(a, b, c) | 0x10u;
            min_port[mi_w++ % MQ] = PORT_BLE;
            run_ms(2);
        } else if (!strcmp(cmd, "midi")) {''')
    # The base's expect_no_out is the same check; BLE stays either link, as the scripts mean it.
    s=replace(s,'uint32_t to = !strcmp(port, "BLE-DEV") ? TO_BLE_DEV : p >= 0 ? 1u << p : 0u, i;',
              'uint32_t to = !strcmp(port, "BLE-DEV") ? TO_BLE_DEV : !strcmp(port, "BLE") ? TO_BLE : p >= 0 ? 1u << p : 0u, i;')
    if smk:                                       # (the host has no K5: the UI tests turn it themselves)
        s=replace(s,'void plat_master_set(uint32_t q12) { master = q12 > 4096u ? 4096u : q12; }\n',
                  'void plat_master_set(uint32_t q12) { master = q12 > 4096u ? 4096u : q12; }\n'
                  'int32_t plat_k5_lend(int on) { (void)on; return 0; }\n')
    s=replace(s,"""        } else if (!strcmp(cmd, "expect_out") || !strcmp(cmd, "expect_no_out")) {""","""        } else if (!strcmp(cmd, "expect_unsent")) {
            fails += expect_out(a, mk_pkt(b, c, d), 0);
        } else if (!strcmp(cmd, "expect_out") || !strcmp(cmd, "expect_no_out")) {""")
    p.write_text('/* Saadet dual BLE ingress and thru fixture Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)

    p=work/'bsp/chip/fm1_sys.h';s=p.read_text()
    for name in ('fm1_reboot','fm1_enter_uboot'):
        marker=f'static void {name}(void)\n{{'
        s=replace(s,marker,marker+'\n#ifdef APP_CSTART\n    sd_worker_stop();\n#endif')
    s=replace(s,'FM1_INLINE void fm1_core_reset(void)\n{','FM1_INLINE void fm1_core_reset(void)\n{\n#ifdef APP_CSTART\n    sd_worker_stop();\n#endif')
    p.write_text('/* Saadet CPU1 reset lifecycle Copyright (C) 2026 Kerem Kilic (Ellic Studio) */\n'+s)
