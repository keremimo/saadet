/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* Platform half of the bridge. The instrument is a separate translation unit,
 * keeping its retained formats/types apart from the base's internal names. */
#include "bridge.h"
#include "store_map.h"
#ifdef PLAT_HOST
#include "ceiling.h"
#endif
void app_init(void){saadet_init();}
static void (*volatile sd_render_fn)(int32_t *,uint32_t,uint32_t)=saadet_render;
void app_render(int32_t *lr,uint32_t n,uint32_t gain){
    sd_render_fn(lr,n,gain);
#ifdef PLAT_HOST
    sd_ceiling(lr,n);
#endif
}
void app_panic(void){saadet_panic();}
void app_ui_init(void){saadet_frame();}
void app_frame(void){saadet_frame();}
void app_input_only(void){saadet_input_only();}
void app_say(const char *a,const char *b){saadet_say(a,b);}
int app_sysex(const uint8_t *p,uint32_t n){return saadet_sysex(p,n);}
int app_expect(const char *s,int *v){return saadet_expect(s,v);}
uint32_t sd_ms(void){return plat_ms();}
uint32_t sd_ticks(void){
#ifdef PLAT_HOST
    return plat_ms()*24000u;
#else
    return fm1_ticks();
#endif
}
uint32_t sd_lock(void){return plat_lock();}
void sd_unlock(uint32_t f){plat_unlock(f);}
void sd_watchdog(void){
#ifndef PLAT_HOST
    fm1_wdt_feed();
#endif
}
void sd_delay(uint32_t ms){
#ifndef PLAT_HOST
    fm1_delay_ms(ms);
#else
    (void)ms;
#endif
}
void sd_reboot(void){
#ifndef PLAT_HOST
    radio_clean_exit();fm1_reboot();
#endif
}
#ifdef SAADET_SMK37
static volatile uint8_t sd_daw_knobs_on;   /* DAW mode: the knobs are the tick's (sd_daw_knobs), the UI gets none */
#endif
void sd_input(uint32_t *buttons,uint32_t *keys,int32_t *enc){
    static const uint8_t bm[14]={2,3,4,5,6,7,8,9,10,11,12,13,0,1};
    static const uint8_t em[7]={0,1,6,2,3,4,5};
    uint32_t b;*buttons=0;*keys=plat_keys();
#if defined(PLAT_HOST)||defined(SAADET_SMK37)
    /* The SMK-37: plat_buttons and plat_enc read the 18 buttons and 8 encoders by the base's panel map (K5 is its
     * virtual MASTER), and the UI gets the FM-1's 14 functions and 7 roles in the FM-1's default ids */
    b=plat_buttons();
#else
    *buttons=fm1_in.buttons;b=remote.btn;
#endif
    for(uint32_t i=0;i<14u;i++)if(b&(1u<<i))*buttons|=1u<<bm[i];
    #if defined(PLAT_HOST)||defined(SAADET_SMK37)
#ifdef SAADET_SMK37
    if(plat_daw_on()&&sd_daw_knobs_on){for(uint32_t i=0;i<7u;i++)enc[i]=0;return;}
#endif
    for(uint32_t i=0;i<7u;i++)enc[em[i]]=plat_enc((int)i);
#else
    uint32_t f=plat_lock();
    for(uint32_t i=0;i<7u;i++)enc[i]=fm1_enc_take(i);
    for(uint32_t i=0;i<7u;i++){enc[em[i]]+=remote.enc[i];remote.enc[i]=0;}
    plat_unlock(f);
#endif
}
#ifdef SAADET_SMK37
void sd_smk_read(sd_smk_t *s){
    int daw=plat_daw_on();   /* (DAW mode: the tick takes the edges, platform/instrument.c saadet_daw_tick) */
    s->keys=plat_keys37();s->retrig=daw?0:plat_keys37_retrig();
    for(int i=0;i<37;i++)s->vel[i]=(uint8_t)plat_key_vel(i);
    s->bend=plat_wheel(PLAT_WHEEL_PITCH);s->mod=plat_wheel(PLAT_WHEEL_MOD);s->pedal=(uint8_t)plat_pedal();
    s->extra=plat_buttons()>>B_KBANK;
    s->pads=plat_pads();s->pads_hit=daw?0:plat_pads_pressed();
    for(int i=0;i<16;i++){s->pad_vel[i]=(uint8_t)plat_pad_vel(i);s->pad_press[i]=(uint8_t)plat_pad_press(i);}
    for(int i=0;i<4;i++)s->fader[i]=(uint8_t)plat_fader(i);
}
void sd_master_set(uint32_t q12){plat_master_set(q12);}
int32_t sd_k5(int lend){return plat_k5_lend(lend);}
int app_sounding(void){return saadet_sounding();}   /* (the base's MASTER save: tools/base_overlay.py) */
/* DAW mode (firmware/src/daw.c): the scan's fast mode; in its tick, what the scan has (plat_daw_in_t, sd_daw_in_t's
 * twin: checked here field for field) */
_Static_assert(sizeof(sd_daw_in_t)==sizeof(plat_daw_in_t)&&__builtin_offsetof(sd_daw_in_t,enc)==__builtin_offsetof(plat_daw_in_t,enc)&&
               __builtin_offsetof(sd_daw_in_t,btn)==__builtin_offsetof(plat_daw_in_t,btn)&&
               __builtin_offsetof(sd_daw_in_t,bend)==__builtin_offsetof(plat_daw_in_t,bend)&&
               __builtin_offsetof(sd_daw_in_t,pvel)==__builtin_offsetof(plat_daw_in_t,pvel),"sd_daw_in_t is plat_daw_in_t");
void sd_daw(int on){plat_daw(on);}
void sd_daw_knobs(int on){sd_daw_knobs_on=(uint8_t)(on!=0);}
void sd_daw_input(sd_daw_in_t *s){plat_daw_input((plat_daw_in_t *)s,sd_daw_knobs_on);}
void sd_trs_running(int on){plat_trs_running(on);}
void sd_midi_lat(uint32_t *v){plat_midi_lat(v);}
void app_daw_tick(void){saadet_daw_tick();}
void sd_smk_config(uint32_t vel,uint32_t trs_off){
    static uint32_t was_vel=255u,was_off=255u;
    if(vel!=was_vel){was_vel=vel;plat_vel_curve((int)vel);}
    if(trs_off!=was_off){was_off=trs_off;plat_trs_out(!trs_off);}
}
/* the LEDs of the SMK's own buttons, and PLAY's red, in plat_lights' bits (ui_smk.c smk_led_extra) */
static uint32_t sd_smk_lit;
void sd_smk_lights(uint32_t extra,const uint32_t *pad_rgb){
    sd_smk_lit=(extra&15u)<<B_KBANK|((extra>>4)&1u)<<B_PLAY;
    for(int i=0;i<16;i++)plat_pad_rgb(i,pad_rgb[i]);
}
#ifndef PLAT_HOST
/* The UI draws the FM-1's LED cells (instrument.c FM1_KEYMAP): where each function's is, (column << 3) | row, in plat.h's
 * button order. tests/build_targets_test.py checks this against FM1_KEYMAP */
static const uint8_t sd_btn_cell[14]={49,33,17,1,74,66,57,41,25,9,82,58,4,12};
_Static_assert(SD_SMK_DATA_LO==FL_DATA_LO&&SD_SMK_DATA_HI==FL_DATA_HI&&SD_SMK_GLOB_LO==FL_GLOB_LO&&SD_SMK_GLOB_HI==FL_GLOB_HI&&
               SD_SMK_LOW_LO==FL_XDATA0_LO&&FL_XDATA0_HI==FL_AUTO_LO&&FL_AUTO_HI==FL_XDATA1_LO&&SD_SMK_LOW_HI==FL_XDATA1_HI&&
               SD_FLASH_ID==FL_JEDEC_ID,"store_map.h is not this board's flash map");
#endif
#endif
void sd_lights(const uint8_t *bright,const uint8_t *dim,const uint8_t *masks){
#if defined(SAADET_SMK37)&&!defined(PLAT_HOST)
    /* the UI's three dim planes, at the board's levels: a plane at full duty lit, 1/2 and 1/4 mid, 1/8 the glow */
    uint32_t lit=0,mid=0,glow=0;
    for(uint32_t i=0;i<14u;i++){
        uint32_t c=sd_btn_cell[i]>>3,bit=1u<<(sd_btn_cell[i]&7u);
        if(bright[c]&bit)lit|=1u<<i;
        for(uint32_t p=0;p<3u;p++)if(masks[p]!=255u&&(dim[p*11u+c]&bit)){
            if(!masks[p])lit|=1u<<i;
            else if(masks[p]<=3u)mid|=1u<<i;
            else glow|=1u<<i;
        }
    }
    /* SEQ PLAY's own LED is its green (the base's LED_PLAY_GREEN); B_PLAY would light its red */
    {uint32_t play=1u<<B_PLAY;
     if(lit&play)lit=(lit&~play)|LED_PLAY_GREEN;
     if(mid&play)mid=(mid&~play)|LED_PLAY_GREEN;
     if(glow&play)glow=(glow&~play)|LED_PLAY_GREEN;}
    lit|=sd_smk_lit;
    plat_lights(lit,0,glow,0,2);plat_lights_mid(mid,0);
#elif !defined(PLAT_HOST)
    for(uint32_t i=0;i<11u;i++)fm1_led[i]=bright[i];
    for(uint32_t i=0;i<33u;i++)sd_led_planes[i/11u][i%11u]=dim[i];
    for(uint32_t i=0;i<3u;i++)sd_led_masks[i]=masks[i];
#else
    (void)bright;(void)dim;(void)masks;
#endif
}
void sd_fill(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint16_t c){lcd_fill(x,y,w,h,c);}
void sd_blit(uint32_t x,uint32_t y,uint32_t w,uint32_t h,const uint16_t *p){lcd_blit(x,y,w,h,p);}
void sd_sync(void){lcd_sync();}
void sd_lcd_power(uint32_t s){
#ifndef PLAT_HOST
    lcd_sync();
    if(s==0){lcd_cmd(0x28);fm1_lcd_backlight(0);}
    else if(s==1)lcd_cmd(0x11);
    else{lcd_cmd(0x29);fm1_lcd_backlight(1);}
#else
    (void)s;
#endif
}
uint32_t sd_master(void){return plat_master();}
int sd_midi_in(uint32_t *p,int *port){
    if(!plat_midi_in(p,port))return 0;
    if(*port==PORT_BLE&&plat_midi_in_from()==TO_BLE_DEV)*port=3; /* external device, separate from the phone */
    *p&=~0xF0u;return 1;
}
void sd_midi_out(uint32_t p){plat_midi_send(p,TO_USB|TO_BLE);}
/* MIDI THRU: a message from port (sd_midi_in's) out where it did not come from. TO_BLE is both links, so BLE in goes
 * to USB only (it would echo to its own link); TRS has no out. Continuous streams leave a busy ring's last slots to
 * the notes and the keys. */
void sd_midi_thru(uint32_t p,int port){
    uint32_t to=port==PORT_USB?TO_BLE:port==PORT_TRS?TO_USB|TO_BLE:TO_USB,st=(p>>8)&0xF0u,cc=(p>>16)&127u;
    int stream=st==0xA0u||st==0xD0u||st==0xE0u||(st==0xB0u&&cc!=64u&&cc!=120u&&cc!=123u);
    if(stream&&plat_midi_out_room(to)<16u)return;
    plat_midi_send(p,to);
}
int sd_sysex_send(const uint8_t *p,uint32_t n){
#ifdef PLAT_HOST
    plat_sysex_send(p,n);return 0;
#else
    return ota_wire_send(p,n);
#endif
}
#include "ble_devices.h"
#ifdef APP_SYS_TEXT
/* The base's own screens (boot, crash, safe mode, calibration, the splash) on its canvas, in Saadet's faces. */
static int32_t app_sys_h(int face){return saadet_sys_h(face);}
static int32_t app_sys_w(int face,const char *s){return saadet_sys_w(face,s);}
static void app_sys_text(int32_t x,int32_t y,int face,const char *s,uint16_t c){saadet_sys_text(cv_px,cv_w,cv_h,x,y,face,s,c);}
#endif
static int sd_data_ok(uint32_t off,uint32_t n){return SD_DATA_OK(off,n);}
#ifdef PLAT_HOST
static uint8_t sd_nor[0x100000];
static uint8_t sd_nor_ready;
static void sd_nor_init(void){if(!sd_nor_ready){memset(sd_nor,255,sizeof sd_nor);sd_nor_ready=1;}}
#endif
int sd_flash_ok(void){
#ifdef PLAT_HOST
    sd_nor_init();return 1;
#else
    return flash_ok!=0;
#endif
}
const uint8_t *sd_flash(uint32_t off){
    if(!sd_data_ok(off,1u))return 0;
#ifdef PLAT_HOST
    sd_nor_init();return sd_nor+off;
#else
    return flash_ok?(const uint8_t *)FL_XIP(off):0;
#endif
}
int sd_read(uint32_t off,void *dst,uint32_t n){
    if(!sd_data_ok(off,n))return -1;
#ifdef PLAT_HOST
    sd_nor_init();memcpy(dst,sd_nor+off,n);return 0;
#else
    return flash_ok?st_read(off,dst,n):-1;
#endif
}
int sd_erase(uint32_t off){
    if((off&4095u)||!sd_data_ok(off,4096u))return -1;
#ifdef PLAT_HOST
    sd_nor_init();memset(sd_nor+off,255,4096);return 0;
#else
    uint32_t took;audio_silence();return flash_ok?fl_erase4k(off,&took):-1;
#endif
}
int sd_write(uint32_t off,const void *src,uint32_t n){
    if(!sd_data_ok(off,n))return -1;
#ifdef PLAT_HOST
    sd_nor_init();const uint8_t *p=src;for(uint32_t i=0;i<n;i++)sd_nor[off+i]&=p[i];return 0;
#else
    return flash_ok?fl_write(off,src,n):-1;
#endif
}
uint32_t sd_xruns(void){return plat_xruns();}
uint32_t sd_battery(void){
#ifdef PLAT_HOST
    return 600;
#else
    static uint32_t last,at;
    if((uint32_t)(fm1_ms-at)<1000u)return last;
#ifdef SAADET_SMK37
    if(fm1_in.battery)last=fm1_in.battery; /* mux C's divider, from the board's scan: not yet measured on a unit */
    at=fm1_ms;return last;
#else
    uint32_t f=plat_lock();
    if(!fm1_an.con&&!fm1_an.pend){int32_t v=fm1_adc_read(FM1_ADC_BATT);if(v>0)last=(uint32_t)v;at=fm1_ms;}
    plat_unlock(f);return last;
#endif
#endif
}

#ifndef PLAT_HOST
#define FM1_POWER_EXTERNAL_HAL 1
#include "../firmware/hal/fm1_power.h"
int sd_power_init(void){fm1_power_ready=(uint8_t)fm1_power_init();return fm1_power_ready;}
int sd_power_ready(void){return fm1_power_ready;}
void app_cstart(void){sd_worker_stop();}
void app_fault(const void *crash){(void)crash;sd_worker_crash();}
#endif
/* The base's boot guard (main_fm1.c) is the real one, as Melodee's own is in Melodee: a boot that dies in its first 30 s
 * counts as failed, and the next one starts no CPU1. The app's resets on purpose (reset_intended) are not failed boots */
#ifdef PLAT_HOST
int sd_boot_failed(void){return 0;}
void sd_reset_intended(void){}
#else
int sd_boot_failed(void){return bootguard.failed!=0u;}
void sd_reset_intended(void){bootguard.pending=0;}
#endif

void sd_panel_set(const uint8_t *buttons,const uint8_t *enc,const int8_t *direction){
#if !defined(PLAT_HOST)&&!defined(SAADET_SMK37) /* (the SMK's map is the base's alone: 18 buttons, its calibration) */
    for(uint32_t i=0;i<14u;i++)panel.btn[i]=buttons[i];
    for(uint32_t i=0;i<7u;i++){panel.enc[i]=enc[i];panel.dir[i]=direction[i];}
#else
    (void)buttons;(void)enc;(void)direction;
#endif
}

void sd_usb_state(uint32_t *v){
#ifdef PLAT_HOST
    v[0]=1;v[1]=0;v[2]=1;v[3]=0;v[4]=0;
#else
    v[0]=usb.config;v[1]=usb.resets;v[2]=usb.up;v[3]=usb.suspended;v[4]=usb.rx_pkts;
#endif
}
