/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* Instrument integration for fm1-base. Included legacy modules retain their
 * own notices and licences; this file does not relicense those modules. */
#include "bridge.h"

#ifdef PLAT_HOST
#undef MELODEE_DUAL_CORE
#define MELODEE_DUAL_CORE 0
#endif
#define MELODEE_CACHE_RAM 0
#include "../firmware/src/build_options.h"
#ifdef PLAT_HOST
#include <string.h>
#define __attribute__(x)
#endif
#define SAADET_FM1_BASE 1
#define MELODEE_FLASH 1
#define MELODEE_OTA 1
#define MELODEE_USB_AUDIO 0 /* physical streams are owned by fm1-base */
#define MELODEE_CDC 0
#define panel sd_instrument_panel
#define settings sd_instrument_settings
#define bootguard sd_instrument_bootguard
#ifdef APP_VERSION
#define MELODEE_VERSION "v" APP_VERSION
#else
#define MELODEE_VERSION "v0.1.0-base-dev"
#endif
#define FM1_TICKS_PER_US 24u
#ifndef PLAT_HOST
#define FM1_IRQ_TARGET 1
#endif
static volatile uint32_t fm1_ms;
static uint32_t fm1_ticks(void){return sd_ticks();}
static uint32_t irq_save(void){return sd_lock();}
static void irq_restore(uint32_t token){sd_unlock(token);}
static uint32_t sd_irq_depth,sd_irq_token;
static void fm1_irq_off(void){if(!sd_irq_depth++)sd_irq_token=sd_lock();}
static void fm1_irq_on(void){if(sd_irq_depth&&! --sd_irq_depth)sd_unlock(sd_irq_token);}
#ifndef PLAT_HOST
#include "hardware/cpu1.h"
#else
static void fm1_aw_relax(void){}
#endif
#define FM1_ADC_BATT 3u
static int32_t fm1_adc_read(uint32_t channel){(void)channel;return (int32_t)sd_battery();}
static void fm1_wdt_feed(void){sd_watchdog();}
static void fm1_delay_ms(uint32_t n){sd_delay(n);}
static void fm1_reboot(void){sd_reboot();}
#define FM1_NCOL 11u
static const int8_t FM1_KEYMAP[6][FM1_NCOL]={
    {-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},
    {5,11,4,10,3,9,2,8,-1,-1,-1},
    {34,35,36,37,38,40,39,13,7,6,12},
    {23,24,25,26,27,28,29,30,31,32,33},
    {0,1,15,14,17,16,19,18,20,21,22},
    {-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1}
};
static struct {uint32_t buttons,notes;} fm1_in;
static uint32_t sd_pressed,sd_released,sd_notes;
static int32_t sd_enc[7];
static uint8_t fm1_led[11],fm1_led_dim[3][11],fm1_led_dim_mask[3];
static uint32_t fm1_input_edges(uint32_t *released){uint32_t p=sd_pressed;*released=sd_released;sd_pressed=sd_released=0;return p;}
static uint32_t fm1_input_note_edges(void){uint32_t p=sd_notes;sd_notes=0;return p;}
static int32_t fm1_enc_take(uint32_t i){int32_t n=sd_enc[i%7u];sd_enc[i%7u]=0;return n;}
static void lcd_fill(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint16_t c){sd_fill(x,y,w,h,c);}
#define lcd_blit sd_blit
#define lcd_sync sd_sync
#define UI_LCD_POWER(s) sd_lcd_power(s)
#define UI_LCD_WAKE() sd_lcd_power(2)
#define memset saadet_memset
#define memcpy saadet_memcpy
#define memcmp saadet_memcmp
#include "../firmware/src/libc.c"
#include "melodee_tables.h"
#include "../firmware/src/gfx.c"
#include "../firmware/src/core.h"
#include "../firmware/src/engines.c"
#include "../firmware/src/params.c"
#include "../firmware/src/mod.c"
#include "../firmware/src/voice.c"
#include "../firmware/src/mix.c"

#define MQ 128u
static uint32_t midi_in_q[MQ],midi_in_ms[MQ],midi_in_time[MQ];
static uint8_t midi_in_source[MQ];
/* Reception counts survive note-queue overflow; both BLE links share CLK=BLE. */
static uint16_t midi_in_pulse[MQ],midi_rx_pulses[3];
static volatile uint32_t mi_w,mi_r;
static volatile uint8_t midi_in_overflow;
static uint32_t midi_render_time;
static uint8_t midi_render_timed;
#define MIDI_TICKS_PER_MS 24000u
#define MIDI_TIME_NOW() fm1_ticks()
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
static void midi_out_event(uint32_t p){
#ifdef SAADET_SMK37
    midi_sent_track(p);
#endif
    sd_midi_out(p);
}
/* Legacy editor framing over fm1-base's SysEx transport, without ota.c. */
static struct {uint32_t config,resets,up,suspended,rx_pkts;} usb={1,0,1,0};

#define SXQ 128u
static uint32_t so_w,so_r;
static int ota_wire_send(const uint8_t *p,uint32_t n){return sd_sysex_send(p,n);}
#include "../firmware/src/seq.c"
#include "../firmware/src/panel.c"
#include "../firmware/src/sound.c"
#ifdef SAADET_SMK37
#define SMK_MASTER_GET() sd_master()
#define SMK_MASTER_SET(v) sd_master_set(v)
#endif
#include "../firmware/src/ui.c"
static uint8_t flash_ok;
static int st_read(uint32_t off,void *p,uint32_t n){return sd_read(off,p,n);}
static int st_erase(uint32_t off){return sd_erase(off);}
static int st_prog(uint32_t off,const void *p,uint32_t n){return sd_write(off,p,n);}
#include "../firmware/src/store_map.h"
static uint32_t fl_jedec_ram(void){return sd_flash_ok()?SD_FLASH_ID:0;}
static void fl_plain_window_init(void){}
#define FL_FAR(fn) (fn)
#include "../firmware/src/storage.c"
#include "../firmware/src/upreset.c"
#include "../firmware/src/persist.c"
#include "../firmware/src/cz_store.c"
#include "../firmware/src/fm6_store.c"

static int ota_frame_get(const uint8_t **p,uint32_t *n){(void)p;(void)n;return 0;}
static void ota_frame_done(void){}
#define ED_BK_FLASH_PTR(off) sd_flash(off)
/* editor command 72: the longest render the base measured (saadet_deadline), the overload counters, and the
 * cache-RAM status (off here) */
static uint32_t sd_render_max_us;
#include "deadline.h"
#include "../firmware/hal/fm1_cache.h"
#include "../firmware/src/editor.c"

#include "midi_ingress.h"

#ifdef SAADET_SMK37
/* The SMK-37's own controls. Keys by keybed position go to seq.c's numbering (mix.c KB_OFS); the wheels play the sound as
 * a controller's would, and go out as one, only when they move, so MIDI IN's bend and CC1 keep working. The mod wheel
 * on the CZ-1, which has no wheel of its own, is a vibrato unless the matrix routes it. The pads, faders and the four
 * buttons of its own: firmware/src/ui_smk.c */
static void sd_smk_poll(void)
{
    static sd_smk_t s;
    static int32_t sent_bend,sent_mod=-1;
    uint32_t parts=keyboard_parts(),token;
    kb_word_t keys=0,retrig=0;
    sd_smk_read(&s);
    if(daw_req){  /* DAW mode: the keys, the wheels and the pedal are the scan's tick's (saadet_daw_tick); the UI keeps the rest */
        smk_in.extra=s.extra;smk_in.pads=s.pads;
        smk_in.k5+=sd_k5(smk_k5_lent());
        memcpy(smk_in.vel,s.pad_vel,16);memcpy(smk_in.press,s.pad_press,16);memcpy(smk_in.fader,s.fader,4);
        smk_pads_poll();
        sd_smk_config(settings_key_vel,settings_trs_off);
        return;
    }
    for(uint32_t i=0;i<37u;i++){
        uint32_t k=i<5u?32u+i:i-5u;
        if((s.keys>>i)&1u)keys|=KB_BIT(k);
        if((s.retrig>>i)&1u)retrig|=KB_BIT(k);
        sd_kb_vel[k]=s.vel[i];
    }
    token=sd_lock();sd_kb_keys=keys;sd_kb_retrig|=retrig;sd_unlock(token);
    sd_jack_pedal=s.pedal;
    smk_in.extra=s.extra;smk_in.pads=s.pads;smk_in.pads_hit|=s.pads_hit;
    smk_in.k5+=sd_k5(smk_k5_lent());   /* (the 8 KNOBS bank: K5 is a knob of the sound's, not MASTER) */
    memcpy(smk_in.vel,s.pad_vel,16);memcpy(smk_in.press,s.pad_press,16);memcpy(smk_in.fader,s.fader,4);
    smk_pads_poll();
    if(s.bend!=sent_bend){
        uint32_t v=(uint32_t)(s.bend+8192);
        sent_bend=s.bend;
        for(uint32_t p=0;p<NPART;p++)if((parts>>p)&1u){
            track_t *t=&trk[p];
            t->bend_raw=(int16_t)s.bend;
            if(t->eng_req==ENGI_PROPHET)p5_update_bend(t);
            else midi_bend_target[p]=midi_bend_scale(s.bend,2*256);
            sd_midi_out(0x0Eu|(0xE0u|trk_midi_ch(p))<<8|(v&127u)<<16|(v>>7)<<24);
        }
    }
    if(s.mod!=sent_mod){
        sent_mod=s.mod;
        for(uint32_t p=0;p<NPART;p++)if((parts>>p)&1u){
            trk[p].mw=(uint8_t)s.mod;
            sd_midi_out(0x0Bu|(0xB0u|trk_midi_ch(p))<<8|1u<<16|(uint32_t)s.mod<<24);
        }
    }
    for(uint32_t p=0;p<NPART;p++){
        const track_t *t=&trk[p];
        int32_t vib=0;
        if(((parts>>p)&1u)&&s.mod&&t->eng_req==ENGI_CZ){
            uint32_t routed=0;
            for(uint32_t i=0;i<4u;i++)routed|=t->p[P_M1SRC+3u*i]==MS_MODW;
            if(!routed){
                uint32_t ph=sd_ticks()*1790u;                      /* 10 Hz from the 24 MHz time base */
                int32_t tri=(int32_t)((ph>>15)&0xFFFFu);
                tri=(ph&0x80000000u?0xFFFF-tri:tri)-32768;
                vib=(tri*s.mod)>>14;                               /* up to a semitone, Q8 */
            }
        }
        sd_vib_q8[p]=(int16_t)vib;
    }
    sd_smk_config(settings_key_vel,settings_trs_off);
}
#endif

static void sd_poll(void)
{
    uint32_t u[5];sd_usb_state(u);usb.config=u[0];usb.resets=u[1];usb.up=u[2];usb.suspended=u[3];usb.rx_pkts=u[4];
    uint32_t buttons,keys;int32_t enc[7];sd_input(&buttons,&keys,enc);
    fm1_ms=sd_ms();sd_pressed|=buttons&~fm1_in.buttons;sd_released|=fm1_in.buttons&~buttons;
    sd_notes|=keys&~fm1_in.notes;fm1_in.buttons=buttons;fm1_in.notes=keys;
    for(uint32_t i=0;i<7u;i++)sd_enc[i]+=enc[i];
#ifdef SAADET_SMK37
    sd_smk_poll();
#endif
    uint32_t packet;int port;
    while(sd_midi_in(&packet,&port)){
        if(settings_thru)sd_midi_thru(packet,port);
        sd_ingress(packet,(uint32_t)(port==3?4:port==2?2:port==1?3:1));
    }
    sd_connections();
}
/* The base's own screens write with three faces (device/sys_text.c: the body, a heading, the big one), on the base's
 * canvas: Saadet's renderer lent that canvas for one string. The background is the canvas's, as the base cleared it.
 * Only constant data and the renderer's own state: these screens also run when the instrument has not started. */
static const aafont_t *sd_sys_face(int face){return face==2?TY_VL:face==1?TY_HD:TY_TX;}
int32_t saadet_sys_h(int face){return sd_sys_face(face)->h;}
int32_t saadet_sys_w(int face,const char *s){return text_w(sd_sys_face(face),s);}
void saadet_sys_text(uint16_t *px,uint32_t w,uint32_t h,int32_t x,int32_t y,int face,const char *s,uint16_t fg){
    uint16_t *keep_px=cv_px;
    uint32_t keep_w=cv_w,keep_h=cv_h,keep_top=cv_top,keep_rows=cv_rows;
    int16_t keep_c0=cv_cy0,keep_c1=cv_cy1;
    int32_t keep_oy=cv_oy;
    cv_px=px;cv_w=w;cv_h=h;cv_top=0;cv_rows=h;cv_cy0=0;cv_cy1=(int16_t)h;cv_oy=0;
    cv_text_flags(x,y,sd_sys_face(face),s,fg,swap16(px[0]),0);
    cv_px=keep_px;cv_w=keep_w;cv_h=keep_h;cv_top=keep_top;cv_rows=keep_rows;cv_cy0=keep_c0;cv_cy1=keep_c1;cv_oy=keep_oy;
}
void saadet_init(void)
{
    fm1_ms=sd_ms();dsp_tables_init();
    mi_w=mi_r=0;midi_in_overflow=0;
    memset(midi_rx_pulses,0,sizeof midi_rx_pulses);
    memset(sd_midi_keys,0,sizeof sd_midi_keys);memset(sd_midi_pedal,0,sizeof sd_midi_pedal);
    midi_input_reset();memset(mchord,0,sizeof mchord);sd_ble_was_up=sd_thru_was=0;
    memset(trk,0,sizeof trk);memset(&song,0,sizeof song);eng_state_reset();
    memset(&ui,0,sizeof ui);memset(&uix,0,sizeof uix);uix.held=PL_N;uix.hot=4;uix.eng=255;
    panel=PANEL_DEFAULT;settings_init();persist_boot();hy_bank_boot();panel_init();settings_init();sd_panel_set(panel.btn,panel.enc,panel.dir);
#ifdef SAADET_SMK37
    panel=PANEL_DEFAULT; /* the UI's ids are the FM-1's defaults here; the base's panel map owns the 18 real buttons */
#endif
    fm6_init();cz_init();
    for(uint32_t i=0;i<G_COUNT;i++)song.g[i]=GP[i].def;
    for(uint32_t p=0;p<NPART;p++){
        track_t *t=&trk[p];
        track_defaults(t);set_engine_of(t,TRK_DEF[p][0]);apply_preset_to(t,TRK_DEF[p][1]);
        t->engine=t->eng_req;
    }
    song.master_q12=2048;
#ifdef SAADET_SMK37
    /* The engine's guard is .noinit and only firmware/src/main.c sets it, which is not built here: it reads what RAM
     * held, and the last sound is skipped. The base's guard is the real one */
    bootguard.failed=(uint32_t)sd_boot_failed();
#endif
    state_boot();
    ui.force=1;sd_poll();
#ifndef PLAT_HOST
    uint32_t mult=fm1_clock_mult();vbudget_cpu1=VBUDGET*(mult?fm1_clock_mhz_of(mult):360u)/360u;
    /* Melodee's (main.c): one core after a failed supply setup, a failed boot or a retained CPU1 bar; no-fallback
     * diagnostics bypass the last two. The base enables the PC guard after this returns (CPU1 has left mask-ROM) */
    if(fm1_core1_boot_allowed((uint32_t)sd_power_ready(),(uint32_t)sd_boot_failed()))
        fm1_multicore_start();              /* bounded handshake; the selected policy handles failure */
#endif
}
void saadet_render(int32_t *out,uint32_t n,uint32_t gain)
{
    fm1_ms=sd_ms();song.master_q12=(int32_t)gain;
#ifdef SAADET_SMK37
    if(daw_render()){memset(out,0,n*2u*sizeof *out);return;}   /* DAW mode: silent; the scan's tick has the notes (daw.c) */
#endif
#if MELODEE_DUAL_CORE
    audio_worker_check();
#endif
    uint32_t t0=fm1_ticks();midi_render_timed=1;
    for(uint32_t at=0;at<n;at+=CTL){
        uint32_t frames=n-at<CTL?n-at:CTL;
        midi_render_time=t0-(n-at)*544u;
        mix_block(out+2u*at,frames);
    }
    midi_render_timed=0;
}
void saadet_input_only(void){sd_poll();ui_input();}
#ifdef SAADET_SMK37
/* DAW mode, from the scan's TIMER5 tick (40 kHz): what the scan saw, as MIDI, before the tick ends (daw.c) */
void saadet_daw_tick(void){static sd_daw_in_t in;sd_daw_input(&in);daw_tick(&in);}
#endif
#ifdef SAADET_SMK37
int saadet_sounding(void){return sounding();}
#endif
void saadet_frame(void)
{
    sd_poll();song.batt_raw=(int16_t)sd_battery();
    ui_input();ui_leds();ui_draw();
#ifdef SAADET_SMK37
    sd_smk_lights(smk_led_extra,smk_pad_out);
#endif
    sd_lights(fm1_led,&fm1_led_dim[0][0],fm1_led_dim_mask);
    settings_poll();panel_moved=0;cz_service();fm6_service();cz_bank_poll();ed_sync();
}
void saadet_panic(void){panic_req|=(1u<<NTRK)-1u;}
void saadet_say(const char *a,const char *b){ui_say(a,b);ui.force=1;}
int saadet_sysex(const uint8_t *p,uint32_t n)
{
    if(n>=4&&p[0]==ED_HDR0&&p[1]==ED_HDR1&&p[2]==ED_HDR2){ed_w.last_ms=sd_ms();ed_handle(p,n);return 1;}
    if(general_sysex_frame(p,n)||p5_native_frame(p,n)||j106_native_frame(p,n)||hy_native_frame(p,n))return 1;
    return 0;
}
int saadet_expect(const char *s,int *v)
{
    if(str_eq(s,"engine")){*v=TSEL->eng_req;return 1;}
    if(str_eq(s,"held")){*v=(int)(midi_held_count(0)+TSEL->nheld);return 1;}
    if(str_eq(s,"clock_source")){*v=song.g[G_CLOCK];return 1;}
    if(str_eq(s,"clock")){*v=midi_clock.mode;return 1;}
    if(str_eq(s,"playing")){*v=song.playing;return 1;}
    if(str_eq(s,"ble")){*v=sd_ble_connected();return 1;}
    if(str_eq(s,"ble_linked")){*v=sd_ble_linked();return 1;}
    if(str_eq(s,"ble_state")){*v=sd_ble_state();return 1;}
    if(str_eq(s,"ble_enabled")){*v=sd_ble_enabled();return 1;}
    if(str_eq(s,"ble_device")){*v=sd_ble_device_state();return 1;}
    if(str_eq(s,"ble_found")){*v=sd_ble_device_count();return 1;}
    if(str_eq(s,"ble_pick")){*v=sd_ble_device_pick();return 1;}
    if(str_eq(s,"ble_forget")){*v=sd_ble_forget_state();return 1;}
    if(str_eq(s,"thru")){*v=settings_thru;return 1;}
    if(str_eq(s,"engines")){*v=NENG_SHOWN;return 1;}
    if(str_eq(s,"engines_but_ppg")){*v=NENG_SHOWN-SAADET_PPG;return 1;}   /* the same in every build: PPG is one more */
    return 0;
}

void saadet_sysex_byte(uint8_t byte){fm6_sx_byte(byte);cz_sx_byte(byte);}

void saadet_panel_calibrated(const uint8_t *buttons,const uint8_t *enc,const int8_t *direction){
    memcpy(panel.btn,buttons,14u);memcpy(panel.enc,enc,7u);memcpy(panel.dir,direction,7u);
    panel.magic=PANEL_MAGIC;panel_init();settings_save();
}
