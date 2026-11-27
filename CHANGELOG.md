# Changelog

Each release in short. The full notes for the current release are in [RELEASE_NOTES.md](RELEASE_NOTES.md).

## 1.1.0 (27 November 2026)

### Added

- **DAW mode (SMK-37)**: hold `<` and `>` and the keyboard becomes a low-latency MIDI controller. Keys through SCALE,
  CHORD and ARP; pads as the MPC Sample's eight banks, a SCALE bank and a PROG bank of per-pad Bank Select and program
  changes; knobs, faders and buttons as CCs; Start, Stop and clock. Made in the 40 kHz scan tick, with notes before
  controllers on the TRS jack and GLOBAL > DAW > LATENCY. Nothing goes into the flash while it is on.
- **Program change**: Saadet loads a sound on a program change with Bank Select, place (CC 0 × 128 + CC 32) × 128 +
  program, user slots first, and sends one when a sound is picked on the panel (GLOBAL > MIDI PC OUT, on at first) (#9).
- **GLOBAL > AUTOSAVE**: off keeps the state as last saved; on, as before, saves it at rest.

### Fixed

- **JUNO-106 whistle**: at full resonance a new voice's self-oscillation faded in, for seconds at a low cutoff (#2);
  it now starts at its level, as the instrument's free-running filter does.
- **JUNO-106 PWM on the LFO pages**: LFO's J106 LFO pages show PWM and PWM BY, the LFO's third destination.
- **Installer**: Find device tells a missing port from one another app holds and lists the ports it saw (#6).
- **Building without PPG**: `SAADET_PPG` 0 builds pass the host tests (#8).
- **Six-letter names** on the screen lost their last letter (15 MIN, NORMAL).
- **`tools/fm1_install.py`** waited for an update loader named after a Saadet package's whole identity; it now uses
  the model's `ota-..._900`.

## 1.0.5 (12 November 2026)

### Fixed

- **Held chords pumping**: the limiter's gain followed a loud chord's own beating. It now holds its reduction while
  peaks keep returning, up to a second; a lone hit still recovers in about 0.25 s.
- **MOD ENV on Prophet-5, JUNO-106, FM6, CZ-1 and PPG Wave**: ENV > AMOUNTS (FILTER, PITCH, SHAPE) did nothing on the
  engines with their own envelopes. It now moves them and never touches the voice's level.
- **Screen reader words**: the FM-1 Screen Reader looked for Saadet's words on fm1-base's site; they are now at
  `https://keremimo.github.io/saadet/words/` (#5).

## 1.0.4 (8 November 2026)

### Fixed

- **JUNO-106 muffled**: the cutoff ran one to two octaves below the instrument (FREQ 64 at 390 Hz, now 795 Hz). The
  filter now follows the Juno-106's own control law, 1143 DAC counts an octave, calibrated to the service manual's
  248 Hz at FREQ 49 on C4; VCF ENV and VCF LFO take the firmware's ranges (14.2 and 3.6 octaves).
- **JUNO-106 resonance**: full resonance whistles as loud as a pulse through the open filter, as the instrument does
  (was about 10 dB under), and a resonant PWM patch's sub no longer wobbles.

## 1.0.3 (8 November 2026)

### Added

- **Bluetooth radio calibration recovery**: a unit whose stock calibration sector is gone gets its own trims back from
  its full-flash backup over USB (`tools/ble_calibration.py`, editor command 83), as Melodee does. Without them the
  radio still measures its own at every start.

### Fixed

- **Output distortion on chords**: the output stage ran every sample through a tanh curve after the limiter, which put
  intermodulation at about -26 dB on a chord at the limiter's level (-33 dB at -6 dBFS). Below the limiter's
  threshold the output is now exact; only the brief overs it catches bend. Loud passages come out up to 1.6 dB
  louder.

## 1.0.2 (8 November 2026)

1.0.1 was never published; its changes are here.

### Added

- **Web installer**: installs Saadet through m-bootloader's MIDI mode (2.2 and later), which it tells from an
  update loader with M-Flasher's protocol. It shows m-bootloader's version and the flash chip, and on an SMK-37
  asks whether it is a Pro or an Elite, as MIDI mode calls every SMK-37 a Pro.

### Changed

- **Web installer**: the optional m-bootloader is now 2.3 (was 1.2). 2.2 added MIDI mode, a reinstall over USB MIDI
  with no firmware running, and fixed `BAD CONFIG` after the 1.2 option; 2.3 opens the menu in MIDI mode by itself
  when the firmware won't start.

### Fixed

- **USB volume**: the computer's volume and mute for its audio played through the FM-1 or SMK-37 work. 1.0.0
  refused every request (Linux logged `cannot get min/max values for control 2 (id 5)`).
- **SMK-37 MASTER**: turning K5 over a held note could break the sound. Its level's flash write now waits until nothing
  is sounding; the level changes at once.
- **Web installer**: installs the SMK-37 packages, by the model the device names (already on the 1.0.0 site).
- **FM-1s with the UC25HQ80 flash** (JEDEC B36014): USB recovery (`tools/fm1_recover.py`) takes them as it takes the
  stock Puya part.
- **Installer**: `tools/fm1_install.py` finds an FM-1 whose firmware reports its flash after its identity (Melodee
  on fm1-base); it said none was connected. `--info` names the flash part when the firmware reports it.

## 1.0.0 (7 November 2026)

Six engines, two parts and a new editor. 0.2.0 was never released; its changes are here.

### Added

- **PPG**: the PPG Wave 2.2, with its original wavetables, all 100 factory programs (both groups, layered or split)
  and the sampled piano and saxophone of TABLE 31. Envelopes and filter follow the 2.2's operating system. User slots.
- **HYDRA**: three oscillators on 56 waves with wave scanning, mutants, ring, noise, two filters, 16 factory sounds and
  eight named macros on every sound. Voices are budgeted from what the patch costs before a note starts.
- **HYDRA user waves**: 14 of your own, drawn or imported in Saadet Studio or shaped on the panel in EDIT > WAVE LAB.
- **Hydrasynth import**: ASM SysEx dumps, .hydra banks and .patch files become HYDRA sounds (approximate).
- **Two parts**: by MIDI channel, split or layered, sharing the voice budget; tap HOME to change part.
- **Performances**: 12 named setups of both parts, saved and loaded on the panel and in Saadet Studio.
- **Eight macros on every sound**, in two rows of four; SELECT on HOME for the second row.
- **ARP drone**: hold ARP as a latching sustain pedal; the keys play over what it keeps.
- **Saadet Studio**, the new editor at <https://saadet.ellicstudio.com>: every engine, the library, imports, parts,
  performances, device settings and backups. It follows edits made on the panel live.
- **SMK-37 (beta)**: Saadet Pro, Elite and MKE builds with all 37 keys, velocity, pedal, wheels, pads, knob and fader
  banks and an 8 KNOBS bank. Only the Elite has run it.

### Changed

- Bluetooth runs on an open stack instead of JieLi's libraries, freeing about 150 KB of flash. One link at a time;
  pair again once after installing.
- The limiter takes only what goes over -2 dBFS (was -5); the settled level rises from -6 to -3.6 dBFS. CZ-1 plays
  6 dB quieter, level with Prophet and FM6.
- The output's cuts to whole samples are dithered.
- REC's latch starts off at power-on.
- Builds pin Pillow and fontTools so the same source gives the same package hash.

### Fixed

- Overload no longer cuts voices; the voice budget is bound before a note starts.
- A note that takes a voice no longer cuts it: the old voice fades over 23 ms.
- Prophet: no click on a re-pressed key in its own tail, and no thump or click when voices stop.
- CZ-1 and FM6: no click on a key struck in its own tail; MONO fades the last note over 5.8 ms.
- USB recordings no longer repeat frames under a heavy voice load (2.9 ms more recording latency).
- A restart Saadet makes on purpose no longer counts as a failed boot that could leave the second core off.
- Without the second core, HYDRA plays fewer voices instead of running late.
- The installer resumes an interrupted switch back to Melodee with the unit's own update loader.

## 0.1.1 (27 October 2026)

### Fixed

- MIDI clock pulses lost in an input queue overflow are recovered, keeping USB, TRS and BLE transport in phase.
- Every overdue arpeggiator step is played after a clock burst, keeping swing, phase and gate timing.

## 0.1.0 (23 October 2026)

The first release: a single-part synthesizer for the M-VAVE FM-1 with Prophet, FM6, CZ-1 and JUNO-106 engines,
384 shared user sound slots, native 24-bit audio, USB, TRS and Bluetooth MIDI, the web editor and a browser installer.
