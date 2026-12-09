# DRIFT STATE RC28 — Sound & Workflow

Based on RC27. Hardware candidate; not native-compiled or physically tested here.

## Sound library
- All 224 factory IDs remain in their original order (display numbers 001–224). Recipes 019–100 (82 presets) were revoiced. Oscillator topology, filter, envelope, motion, effects and factory gain vary by recipe. Levels were checked in one-note and four-note simulator tests; calibration is factory-only. Existing user patch/session serialization is retained. Sound differences are subject to listening tests; distinct PCM fingerprints are not a perceptual guarantee.
- HOME and sound editing screens show the current factory ID; HOME > REC opens LIBRARY. ALGORITHM selects family, SELECT browses, K3 jumps globally by ten IDs, SEL loads. PRESETS continues to browse sequentially.
- HOME K1 cutoff, K2 resonance, K3 signed filter envelope amount, K4 filter type. HOME > ENV opens FILTER directly; SEL moves through envelopes and FILTER. No new filter DSP or changes to the RC27 FULL/ECO render loops.

## STEP and FLOW
- Press SEQ from HOME to open STEP for a single-pattern session. Press REC, enter notes on the keys (or MIDI), SEL inserts a rest, REC ends recording, PLAY loops the selected slot. 32 steps maximum. An armed recording with no entries leaves the previous pattern intact; the first entry replaces that slot. Physical entry uses fixed velocity 100; incoming MIDI retains velocity. This is **monophonic step entry**, not real-time recording or chord capture.
- When stopped, K1 selects step, K2 pitch, K3 velocity, K4 length; SEL toggles note/rest. Press SEQ again for FLOW, which manages position, slot, repeats, chain length. REC in FLOW still captures the current ARP generator pattern. Existing chains can open FLOW directly. SAVE stores session using the existing format. Tempo/gate remain in ARP settings. No new favorites or per-step gate fields in this build.

## Wireless and safety
- Removed automatic BLE startup in platform/fm1.c. Radio remains off until requested through GLO > WIRELESS; PERFORMANCE reads actual stack state. USB and BLE mirroring compatibility and physical performance are unverified.
- No DSP optimization claims beyond RC27. New factory sounds may have different CPU cost; stress-test multiple presets, especially FUSION, with FX enabled. Existing FULL/ECO controls retained.
- On Mac: `./fm1 package-test`. Only after native PASS use `build/hardware-test/DRIFT-STATE-RC28-test.fwsc` with M-Flasher FLASH FIRMWARE (never bootloader), wait for WRITE and VERIFY. Keep verified backup. No automatic flash.

## Validation
- WebAssembly build and source MMIO checks passed. 55 simulator suites passed; one optional historical comparison skipped. The updated library test covers all 224 factory patches with finite, nonzero output, bounds and distinct PCM fingerprints. Dedicated workflow tests cover note entry, rest, MIDI velocity, loop, balanced note-off, session restore, step capacity, preset jump and filter response on all engines. The 82 revised recipes were additionally measured for single-note and four-note levels, in PRESET_LEVELS_RC28.csv. The simulator cannot verify native CPU timing, RAM budget or hardware audio/mirroring.
