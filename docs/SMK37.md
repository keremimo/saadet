# Saadet on the SMK-37 (beta)

Saadet also builds for the M-VAVE SMK-37: **Saadet Pro**, **Saadet Elite** and **Saadet MKE** (for the SMK-37 Pro, the SMK-37
Elite and the MKE-P37). It has only run on an Elite so far. The Pro and MKE packages are the same firmware under those names.

The panel guide, [UI.md](UI.md), still applies. This page is what the keyboard adds.

## Controls

| SMK-37 | Saadet |
| --- | --- |
| Keys C3..C6 | 37 velocity keys, through the scale, chords, strum, octave and arp. Keys always play notes |
| K1..K4 | The four values at the foot of the screen, or the knob bank's four |
| K5 / K6 / K7 / K8 | MASTER / SELECT / ALGORITHM / PRESETS. With the 8 KNOBS bank, the sound's other four macros |
| FX, SCALE, CHORD, NOTE REPEAT, PARA, GLOBE | LIBRARY, SCALE, ENV, LFO, EDIT, GLOBAL |
| PATCH / BT | HOME / SAVE |
| ARP / SEQ / SEQ PLAY / SEQ REC | ARP (held: sustain, kept as a drone until pressed again) / CHORD / PLAY / latch |
| OCTAVE- / OCTAVE+ | As printed. Both at power-on: hardware calibration |
| `<` `>` | The previous or next page. On HOME, the previous or next sound. With the pads on SOUNDS or FAVS, the previous or next 16 |
| KNOB BANK / FADER BANK | Tap: the next bank. Held: the picker, on the screen and the pads |
| KNOB BANK + FADER BANK together | The pad bank: what the pads are. Tap: the next. Held: the picker |
| Faders 1..4 | The fader bank's four: at power-on the envelope, ATTACK DECAY SUSTAIN RELEASE on most engines |
| Pitch and mod wheels | Bend (two semitones; the Prophet and FM6 use their own range) and the mod wheel. On the CZ-1 the mod wheel is a vibrato unless the matrix uses it |
| Sustain pedal | A plain foot pedal: the notes you let go of while it is down sound on until you lift it. ARP's drone is apart from it. Plug it in before power-on, or hold it down for a minute once |
| TRS jack | MIDI OUT: what USB MIDI sends, without SysEx. There is no MIDI IN on this jack |

## Banks

A bank is four values that K1..K4 or the faders reach from any place: PAGE, MACROS, FILTER, ENV, LFO, ARP, CHORD and MIX. The
knobs have a ninth, 8 KNOBS: every knob is the sound's, K1..K4 its first four macros and K5..K8 its other four, so MASTER, SELECT,
ALGORITHM and PRESETS wait until you pick another bank (MASTER is also K4 of MIX, and GLOBAL > OUTPUT). On HYDRA the eight are the
sound's own macros, named and routed by it (LFO > MACRO 1–8). The cards show the row you turned last. The
header names the knobs' bank while it is in use. HOME keeps the bank. A page you open shows its own four knobs until you tap KNOB
BANK or pick a bank there. LIBRARY, SAVE and GLOBAL always keep their own.

A fader is away after its value changes some other way. It takes over when it crosses the value, so the sound never jumps. While a
fader moves, the screen shows its bank's cards for a moment: a bar for the value and a tick for where the fader stands.

Hold NOTE REPEAT while moving a fader for an edit that lasts as long as the button.

## Pads

- **CHORDS**, wherever you play. The top row sets the chord type: OFF DIA3 DIA7 MAJ MIN DOM7 MAJ7 MIN7. The bottom row plays the
  scale's degrees, I to VII and I an octave up, with the chord, voicing and strum set on CHORD. With OFF, each degree plays
  its single note. Leaning on a pad strums faster, up to twice the rate set.
- **SOUNDS**. Sixteen sounds of the engine playing, or of the open list on LIBRARY. A tap loads one at once. `<` `>` turn the page.
- **FAVS**. The same, with your favourites.
- **PARTS**. Top row: part A, part B, then on the right the four modes ONE, MULTI, SPLIT and LAYER. Bottom row: the first eight
  performances. In SPLIT, the chord pads play the part you are on; in LAYER, both.

Press KNOB BANK and FADER BANK together to choose what the pads are. Tap both for the next, or hold both and tap one of the first
four pads. On HOME your choice stays, even through power-off. On any other page it lasts until the page changes, and the page
opens with its own pads: SOUNDS on LIBRARY, CHORDS everywhere else. The header names the bank while it differs from the page's own.

| While | The pads are |
| --- | --- |
| A place's button is held | What it lists. A tap jumps there, and the keys play on |
| PATCH is held | Your favourites |
| SCALE is held | A piano. A tap sets the root |
| On SAVE | Letters. A tap sets the letter under the cursor, another within a second cycles it |
| A BANK button is held | The top row the banks |
| Both BANK buttons are held | The first four pads: CHORDS, SOUNDS, FAVS, PARTS |
| A question waits (an import, a delete, an erase) | All breathing orange. The answer is the button's |

The pads take the engine's colour. Dark ember: nothing there. Dim: something there. Full: the one in use. White-blue: happening now.

## DAW mode

Hold `<` and `>` together for a moment: the keyboard becomes a MIDI controller (GLOBAL > DAW's MODE does the same). The
engines stop and the output goes quiet; everything goes out over USB, the TRS jack and Bluetooth, made in the scan's own tick
(40 kHz in this mode) and sent before it ends. The same pair, held again, plays the sound that was there before. Every note
that went out ends at a switch.

| Control | In DAW mode |
| --- | --- |
| Keys | Notes on KEYS CH through SCALE (QNT, the scale, ROOT, TRN, DEG), CHORD, ARP and its drone, the latch and the octave, as on HOME. With ARP on, its notes go out, the keys' do not |
| Pads | Banks A..H: the MPC Sample's default pad notes on PADS CH (A01 = 36, 16 a bank, past 127 round to 0; pad 01 bottom left). SCALE: a degree a pad on KEYS CH, pad 02 on DEG. PROG: Bank Select and a program change a pad, each pad its own bank, program and channel |
| `<` `>` | The previous or next pad bank, A..H |
| KNOB BANK + FADER BANK | Held: the pad banks on the top row, SCALE and PROG on the next two pads |
| K1..K8 | CC on CC CH, four banks (KNOB BANK): 70-77, 102-109, 110-117, 20-27. ABS keeps a value a bank; BINARY sends 64 + the step (DAWs call this Binary offset) |
| Faders | CC, two banks (FADER BANK): 28-31, 80-83, where the fader stands |
| FX, CHORD, PARA, BT | CC 118, 119, 15, 9: 127 down, 0 up |
| NOTE REPEAT | Held: the pads held retrigger at ARP's RATE |
| Pad pressure | GLOBAL > DAW OUT's PRESSURE: POLY sends each held pad's, with its note on its channel; CHAN the hardest pad's as channel pressure on PADS CH; OFF at first |
| SEQ PLAY | MIDI Start and Stop. The clock (24 a beat) goes out while TEMPO's CLOCK is Saadet's own |
| Wheels, pedal | Pitch bend and CC 1 on KEYS CH; CC 64, the notes it holds waiting for it |

**PROG.** A tap sends Bank Select, CC 0 (bank / 128) then CC 32 (bank % 128), and then the pad's program change; nothing goes
out when it is let go. Both CCs go out every time, bank 0 too, so a receiver that another pad moved comes back. Hold a pad and
turn K1 for its program (1..128, as most hosts count them; sent as 0..127), K2 for its channel (KEYS, which follows KEYS CH, or
1..16) and K3 for its bank (0..16383; turned quickly it moves 4 or 16 a step). Each turn sends at once, so you hear where you
are; K4..K8 do nothing while a pad is held. At first pad 01 is program 1 and pad 16 program 16, all bank 0 on KEYS. The pad
that sent a channel's program last stays lit. A receiver that counts bank × 128 + program, as Melodee does, plays preset 129
for bank 1, program 1. The last line shows PAD, PROG and CH; with a bank above 0, PAD, BANK and PROG.

The TRS jack sends notes before controllers, only a controller's latest value, real time between any two bytes, and running
status (a note-off goes as a note-on at velocity 0; RUN ST turns it off). GLOBAL > DAW > LATENCY shows the last second's figures:
how long USB packets waited for the computer, how long TRS messages took to their last byte, and the tick's cost. USB audio stays
on.

Nothing is written to the flash while DAW mode is on: a write stops the scan for about 17 ms (measured on an Elite). Settings
changed meanwhile, the sound and MASTER are saved once the mode is off again. The mode itself is saved as it starts, so AT BOOT
LAST powers on in it; hold `<` or `>` while switching on to start as a synth instead (a start that failed does the same).

## Settings

GLOBAL > KEYS has VELOCITY (NORMAL, SOFT, HARD, FIXED), PADS (their brightness) and TRS OUT. GLOBAL > OUTPUT has MASTER.

## Install

Install it from [the web installer](https://keremimo.github.io/saadet/install/), as on the FM-1: it asks the connected keyboard
which model it is and installs that model's package. Each package is also refused on any other model by the keyboard itself.
Have the manufacturer's package and updater for your model ready: they are the way back to stock. m-bootloader is the FM-1's
only.

The first start clears what other firmware left in the shared store. It never touches the Bluetooth pairing, the factory
calibration, the stock resources or the key area.
