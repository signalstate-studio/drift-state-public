> Historical development notes: older reports cited below are preserved in the [pre-cleanup Git snapshot](https://github.com/signalstate-studio/drift-state-fm1/tree/b16951590ac4083441b6cfe8340ea6feaf45c2e5). Current release status: [RC49 validation record](docs/release-validation.md).

## RC49 — Probability edit fix

GROOVE KNOB 3 edits all 32 positions in any slot, including empty slots. Recording/capture preserves existing per-step probabilities. No DSP or storage layout changes. See HARDWARE_TEST_RC49.md.

## RC48 — Sequencer shortcuts

From STEP/FLOW: GLOBAL twice opens GROOVE; GLOBAL or SELECT alternates GROOVE/MUTATION; SEQ returns to the same view. See HARDWARE_TEST_RC48.md.

## RC46 — Melodic Mutation

GLOBAL → SELECT until MUTATION. K1 chance, K2 range in semitones. Global temporary non-destructive STEP/FLOW variation; see HARDWARE_TEST_RC46.md.

## RC45 — Per-step Probability

GLOBAL → SELECT until GROOVE. KNOB 2 selects step, KNOB 3 probability, KNOB 4 slot. SAVE persists. STEP/FLOW only. See HARDWARE_TEST_RC45.md; do not downgrade RC45 saves.

## RC44 — Groove & Swing

GLOBAL → SELECT until GROOVE → KNOB 1 sets swing 50–75%. SAVE stores global swing. Internal sequencer only; external clock input remains straight. See HARDWARE_TEST_RC44.md.

## RC43 — Pattern octave

In STEP, OCT+/OCT- adjusts the selected slot by -2 to +2 octaves, including during playback. FLOW uses each slot offset. Original pitches are preserved; return to zero to undo. Outside STEP the global octave controls are unchanged. SAVE while stopped/quiet persists the offset in reserved bits of saved hit[2]; RC42 imports default to zero. Do not downgrade saved sessions without backup. The STEP graph and note readout show the slot-transposed pitch before global MIDI transpose and keyboard octave. At MIDI limits pitches are clamped. No DSP changes; native and physical validation pending.

## RC42 — Per-pattern scale and root

STEP stores scale/root per slot; FLOW plays each slot using its own non-destructive quantization. Save occurs only when stopped and quiet; SAVE requests persistence. RC41 sessions import in chromatic mode. RC42 encodes metadata in unused high bits of the first two saved hit bytes; older firmware may interpret these as active steps. Back up older session data before upgrading; do not assume safe downgrade of RC42 session data. No DSP or audio buffer changes. Native audit and physical validation pending.

# DRIFT STATE v0.8.14 — Final Refinement
GPL-3.0-only, based on FOMA. **Emulator development snapshot. Do not flash.** Native build, hardware revision, recovery and real-time CPU budget are not validated.

## Run
Extract beside the previous version, stop the old server with Ctrl+C, run `./fm1 dev` from this folder, then open http://localhost:8000 in Chrome and click Switch on. Reload if necessary.

## Controls
EDIT returns to synth. ALGORITHM selects ORBIT / PULSE / FUSION / TERRAIN / FOLD / DUST. PRESETS selects one of 224 factory patches (also changes engine). HOME opens the menu, SELECT moves focus, SEL confirms. ENV and LFO open their pages. ARP opens CONSTELLATION; FX opens DECAY. SEQ opens FLOW; GLO opens SIGNAL MIDI settings. REC mutates in CONSTELLATION, captures a pattern in FLOW (stopped), or opens live synth view elsewhere. PLAY starts generator playback in CONSTELLATION or chain playback in FLOW, otherwise starts clock only; PLAY stops all. SAVE toggles generator freeze or FX bypass, depending on page. Custom patches and sessions can now be saved; see v0.8.1 below.

| Screen | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| ORBIT MAIN | Ratio | Index | Feedback | Drift |
| ORBIT OP | Operator number | Operator ratio | Operator level | Wave |
| ORBIT FILTER | Cutoff | Resonance | Drive | LP/HP/BP |
| ORBIT MOD ENV | Attack | Decay | Sustain | Release |
| ORBIT HARM | Harmonics | Carrier mix | Index | Feedback |
| PULSE | Wave | Detune | PWM (pulse) | Sub level |
| FUSION MIX | Source A | Source B | Blend % (B) | LFO mix modulation % |
| FUSION A/B (FM) | Ratio | Index | Source tone | Source drift |
| FUSION A/B (analog) | Wave | Detune | Source tone | Source drift |
| TERRAIN / FUSION table | Bank | Position | Source tone | Source drift |
| FOLD / FUSION fold | Fold amount | Bias | Source tone | Source drift |
| DUST / FUSION noise | Type | Color (also density for pulse) | Source tone | Source drift |
| ENV | Amp attack | Decay | Sustain | Release |
| LFO | Rate | Amount | Wave | Destination (FM A / Tone / Mix / Table position) |

ORBIT: SELECT rotates eight algorithms: CASCADE / PARALLEL / PYRAMID / CLUSTER / TWIN STACK / FAN / ADDITIVE / SPLIT. SEL cycles MAIN / OP / FILTER / MOD ENV / HARM. The modulation ADSR is per voice and shared by the FM operators within each source; it is separate from amplitude ADSR. Operator waveform choices: sine, triangle, second harmonic, first + third harmonic. HARM blends in second harmonic; carrier MIX applies to TWIN STACK, FAN and SPLIT. Ratio still integer; some algorithms may change pitch as well as timbre. Filter uses two one-pole stages and bounded resonance feedback, not a modeled analog filter. The ORBIT and FUSION scopes display actual recent pre-master samples. The two individual source icons remain illustrative. Orbit shapes are parameter-driven; target 25 FPS, not hardware measured.

TERRAIN: four banks of eight generated single-cycle frames (32 total), interpolated between frames and samples. FOLD: triangular wavefolding with bias. DUST: filtered white, dark/low-pass, and sparse impulse noise (not true pink noise). PULSE: dual analog, corrected saw/pulse edges, PWM and separate sub oscillator. FUSION selects any of seven source types independently (FM, TRI, SAW, PULSE, TABLE, FOLD, NOISE). SELECT or SEL cycles nine pages: MIX / A / B / FM A ALG / FM B ALG / FM A OP / FM B OP / FM A MOD ENV / FM B MOD ENV. The two ALG pages map K1–4 to algorithm, feedback, harmonics and carrier mix. The two OP pages map K1–4 to operator selection, ratio, level and waveform. FM pages are marked inactive when the corresponding source is not FM. Source-specific table, fold and noise parameters are independent. FM algorithms, feedback, harmonics, carrier mix, operator settings and additional source tone/drift are independent between A and B. The standalone ORBIT settings are the A bank. Source tone is a one-pole low-pass with bypass at 127; source drift is additional to global drift. The global filter and amplitude envelope remain shared; the FM modulation envelopes are now independent; FUSION analog sources are individual oscillators, not complete dual PULSE engines. Standalone PULSE PWM/sub are not applied to Fusion analog sources. Filter settings are shared across engines and editable on ORBIT FILTER. No per-operator ADSR, fractional ratios, effects, generator, chain, DNA or user preset persistence yet. Strong FM and wavefolding can alias. Presets are draft and not auditioned.

## Verification
WebAssembly compiled locally using tools/build.py build_wasm. Run `node tests/smoke.cjs`, `node tests/fusion.cjs`, `node tests/fm6.cjs`, `node tests/expanded.cjs`, `node tests/dual.cjs`, `node tests/modulation.cjs` after building. Expanded tests compare audio buffers for all eight FM algorithms, wavetable bank/position, fold/bias, noise type/color, PWM/sub, Fusion new sources, modulation sustain and filter cutoff. Four-key audio render and idle animation checked for all six engines. These are numerical regressions, not listening tests or native performance benchmarks. No native binary included. See TEST_RESULTS.txt.

Retain LICENSE, LICENSING.md and original FOMA attribution.

Dual tests verify source A/B isolation at 0% and 100% mix, and measurable changes from B algorithm, feedback, harmonics, operator level, tone and drift, and A algorithm and tone. Mix rounding now reaches exact endpoints after smoothing.

## v0.3.2 — Advanced Modulation
- In FUSION, turn SELECT or press SEL to reach pages 8 and 9 (FM A / MOD ENV, FM B / MOD ENV). K1–4 control attack, decay, sustain and release independently. These envelopes affect FM modulation depth, not amplitude. The A envelope is also used in standalone ORBIT. Animated envelope level reflects active voices.
- Press LFO, then SEL (or turn SELECT) to alternate LFO 1 and LFO 2. K1 rate, K2 amount, K3 waveform (sine / triangle / pulse), K4 destination. LFO 1 retains the original routes. LFO 2 routes: FM B index, B wavetable position, Fusion mix, B pitch. LFO 2 starts with zero depth and is intended for Fusion. Each LFO has its own phase and rate. B wavetable modulation is summed with LFO 1 table modulation if selected.
- ORBIT FILTER drive uses a bounded soft knee instead of hard clipping for positive drive. The underlying filter remains unchanged.
- Factory presets reset both LFOs and both modulation envelopes. Individual operator ADSRs, effects, and hardware performance verification remain outstanding.
- The new numerical tests verify independent attack and sustain, exact isolation at the mix endpoints, LFO2 FM and pitch modulation, and changed audio with drive. No subjective listening test, native build or hardware test performed.

## v0.3.3 — DECAY Atmospheric Effects
Press FX, then SEL or SELECT to change among TAPE (AGE, WEAR, WOW, FLUT), CHORUS (MIX, RATE, DEPTH, WIDTH), SPACE (DELAY, TIME, FDBK, ROOM). K1–K4 adjust the displayed parameters (0–127). SAVE in FX toggles global effects bypass; it does not persist settings. EDIT returns to synthesis. Effects are global, start dry, and remain active across preset/engine changes. The processing also affects incoming audio mixed by the platform. Delay time is roughly 20–360 ms at 44.1 kHz; delay and room use half-rate buffers; chorus uses modulated stereo taps. Tape is a simplified darkening/quantization/noise and variable-delay blend, not a physical tape model. Room is a compact three-tap feedback ambience, not a full high-quality reverb. Buffers add 22 KiB of static RAM; native memory fit, CPU, sound quality and hardware output remain unverified. FX animation runs on the existing 40 ms schedule; the scope is sourced from actual output. Seven WASM suites run locally; see TEST_RESULTS.txt. Do not flash hardware yet.

## v0.4.0 — CONSTELLATION
ARP opens the generator. ALGORITHM selects RIFF, ARP (scale-degree chord arpeggio), MOTIF, EUCLID (evenly distributed hits), EVOLVE (mutation each repeat). SELECT toggles two parameter pages.

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| 1 | Root | Scale | Density | Mutation |
| 2 | BPM | Steps (8/16/32) | Gate % | Octaves (1–3) |

SEL regenerates; REC mutates; SAVE freezes pattern generation and evolution (root, scale and octave can still transpose/remap notes). PLAY starts/stops. Stop any already-running clock before starting the generator. EDIT and PRESETS can be used while playback continues. Patterns are monophonic, use the current synth and send channel-1 MIDI note on/off. Internal tempo uses millisecond scheduling, not sample-accurate or externally clocked sequencing. Pattern data is volatile; FLOW captures independent snapshots in RAM, with no permanent pattern storage yet. Arpeggios use scale-degree chords, not held-note arpeggiation. A separate generated voice ownership tag avoids releasing manually played voices with a generated note-off internally; overlapping identical pitches on external MIDI channel 1 may still interact. Density is a probability in RIFF/ARP/MOTIF/EVOLVE and a hit-count target in EUCLID. The displayed constellation maps step/pitch degree, not measured audio. No real-device or listening tests yet.

## v0.5.0 — FLOW
SEQ opens FLOW. Eight RAM slots A01–A08 hold snapshots of the generator (absolute pitches, rests, velocity, length and gate). A01 initially contains the startup riff. One looping chain of 1–8 entries, each repeatable 1–16 times. All entries use the current synth/effects and shared tempo.

| K1 | K2 | K3 | K4 |
|---|---|---|---|
| Entry position | Slot | Repeat count | Chain length |

Stop playback before editing. In ARP, generate a riff (SEL); press SEQ, set entry/slot, and press REC to capture or overwrite that slot. For another riff, return to ARP and generate again, return to SEQ, increase chain length if necessary, select the next position and a different slot, then REC. SELECT or SEL moves the entry cursor. PLAY starts from entry 1 and loops; empty slots prevent playback. The active block and step are highlighted. EDIT/FX can be used during playback; PLAY stops it from any screen. Generator edits do not modify captured notes. Tempo can still change globally. No permanent storage, live queue, per-pattern patches, morph transitions, or external clock sync yet.

## v0.6.0 — SIGNAL MIDI Performance
GLO opens SIGNAL. SEL or SELECT switches between ROUTING and CLOCK pages.
- Routing: K1 input channel (OMNI or 1–16); K2 output channel (1–16); K3 BOTH / LOCAL / MIDI (keyboard and sequencer output); K4 sequencer transpose (-24 to +24 semitones, applies to new notes).
- Clock: K1 INT / USB / TRS / ANY; K2 internal clock output on/off; K3 internal BPM (40–220); K4 GEN / FLOW. PLAY starts or stops the selected sequence on SIGNAL. ARP and SEQ select the respective sequence.
- External clock follows six MIDI ticks per step; external Start/Stop control the chosen sequence; Continue currently restarts rather than resuming. External clock is not echoed. Gate duration uses measured tempo when available. External clock is block/loop scheduled, not sample accurate. Changing sync stops playback. Routing/channel settings are not persisted. No MIDI thru or per-port note routing yet. Local and outgoing note releases retain their original route and channel. Incoming MIDI notes play the internal engine, with channel filtering.
- Tests: see TEST_RESULTS.txt. Native build, physical MIDI ports, clock jitter and CPU load remain unverified. Do not flash the device yet.

## v0.7.0 — DRIFT DNA
Press HOME then SAVE to enter DNA. K1 selects family, K2 complexity (0–100), K3 instability (0–100), K4 target engine (AUTO or any of the six engines). SELECT also changes family; ALGORITHM also changes target. SEL generates and applies a new patch; REC mutates the current DNA patch (or generates one if none is active). EDIT returns to synth with the generated parameters intact. PRESETS replaces the generated patch with a factory preset. DNA does not change generator notes, routing, chain or FX settings. The animation illustrates DNA, not a measured spectrum. Patch IDs are short display identifiers, not persistent/reproducible seeds. Generated patches are volatile, no undo or user patch storage yet. Generation uses constrained parameter ranges, not AI or audio evaluation.

Tests: eleven WebAssembly suites including eight families and six forced engine modes; actual audition and native hardware validation remain outstanding.

## v0.8.0 — Sound Library
100 fixed factory recipes (18 preserved + 82 new). PRESETS scrolls directly in synth; HOME then REC opens the non-destructive category browser. ALGORITHM selects family, SELECT or PRESETS scrolls the list, SEL loads, EDIT exits. K1/K2 also navigate family/item. Factory selection changes the synth and modulation settings, but leaves global DECAY effects and sequences alone. The header displays the last loaded factory name or DNA PATCH; it is not an edit-state indicator. Factory index is saved using the existing settings mechanism; no user patch persistence. Recipes are parameter-designed and numerically tested, not auditioned.

## v0.8.1 — Memory & Gain

- In EDIT/Synth, ENV, LFO or DNA, press SAVE to open MEMORY. SELECT or K1 chooses one of eight slots. Press SAVE again to store (overwrites the selected slot); SEL loads an occupied slot; EDIT exits. A stored patch includes both sources, modulation, filter, and FX settings. Stop playback and release all notes before saving. Wait for SAVED, not merely SAVE PENDING.
- In FLOW (SEQ) or SIGNAL (GLO), press SAVE to write a complete session: current patch, all eight pattern slots, chain order/repeats, generator settings and notes, octave, MIDI routing and tempo. Settings restore on boot but playback does not start automatically. Old two-byte settings are accepted as legacy defaults. Existing auto-save for factory preset and octave changes now snapshots the session too.
- FX SAVE remains bypass; GEN SAVE remains freeze. To persist these settings use FLOW or SIGNAL SAVE. User slots are identified by numbers, without naming or delete. Loading a user patch restores its FX too. Browser storage uses FOMA localStorage; clearing site data or using a different browser/origin can lose access to the data. Flash implementation is untested; writes wait for stopped transport and released internal notes, not necessarily full effect-tail decay. A power loss during flash write can lose the session (no redundant bank).
- Factory gain trim measured on one reference note at default master, applied per voice with a conservative headroom cap. The quietest measured energy increased from 0.00020 to 0.00292 in the 100-preset test; this is not loudness normalization or listening validation. Some patches remain weak; polyphonic peak and timbral behavior require real listening and hardware tests.
- Native build and real flash persistence remain unverified. Do not flash yet. The earlier sections document historical version behavior.

## v0.8.2 — Signature Edition
- Animated 2.2-second boot with Signal State Studio and A War At Tarawa; a key or button can dismiss it. HOME then LFO opens ABOUT with awarattarawa.com. EDIT returns to synth; LFO from synth still opens modulation.
- Monochrome renderer uses a 32 ms target interval (~31 fps maximum scheduling rate). ORBIT has denser paths and more pronounced deformation, TERRAIN 12 layers, FOLD six moving traces, DUST 240 moving particles, PULSE PWM/detune/sub visual feedback, and parameter indicators. Real scope retained. Actual hardware frame rate and CPU cost not measured. Other pages retain their previous designs at the faster target interval.
- OCT +/- now transposes both CONSTELLATION and FLOW by 12 semitones per press (range -2 to +2 octaves), plus existing MIDI transpose. Current generated note is released on change and the next step plays at the new pitch; tempo and stored pattern notes unchanged. MIDI note-off uses the original pitch and channel. Extreme notes clamp to MIDI 0–127.
- FM modulation depth responds to note velocity (including both FM sides of FUSION). Velocity 100 preserves the previous response. The artist collection adds 20 fixed recipes (120 total), accessible via HOME/REC, ALGORITHM to A WAR AT TARAWA, SELECT, SEL. Global FX are unchanged. Existing session format retained.
- The artist patches are parameter-designed, not artist-auditioned or mastered. Full individual operator ADSRs, effect redesign, and a comprehensive sound-quality pass are still outstanding. WebAssembly regression tests only; native build, flash safety, physical performance and listening remain unverified. Do not flash yet.

## v0.8.3 — Sonic & Motion
PULSE now adds a third oscillator below the central oscillator when DETUNE is nonzero (existing DETUNE and SUB controls; four-note polyphony unchanged). TERRAIN banks 0, 1 and 3 use richer harmonic recipes; bank 2 retains phase modulation. SPACE ROOM uses four taps and a decorrelated stereo component, with no added delay buffer. Motion energy uses smoothed voice amplitude and actual output peak. TERRAIN has a perspective mesh, CONSTELLATION has orbital satellites and active-note pulses, DNA has animated instability and nodes. Frozen stopped CONSTELLATION remains visually stable. Refresh target remains 32 ms. Settings layout unchanged; existing stored parameters retain their values, but some timbres change. Artist branding and 120 factory patches retained. Independent operator ADSRs, ring modulation, tempo-synced delay and held-note arpeggiation are not implemented in this release. Native CPU, display FPS, listening quality and physical storage are unverified. Do not flash.

## v0.8.4 — Advanced Sound Design
- ORBIT: SEL five times from main opens OPERATOR ADSR; SELECT picks operator 1–6, K1–K4 attack/decay/sustain/release. Default 0/0/127/0 bypasses individual envelope. Global amp and modulation envelopes remain active. Standalone ORBIT only; FUSION retains its existing shared per-source envelopes. Operator control is updated at 16-sample intervals within audio blocks.
- FUSION: SELECT to page 10 RING MODULATION; K1 ring wet amount, K2 blend, K3 modulation, K4 global tone. Zero retains original crossfade. Ring is reset on factory patch load.
- DUST: K1 fourth noise type TUNED; K2 COLOR controls resonator bandwidth (higher is narrower). Available also on FUSION noise sources.
- DECAY SPACE: REC toggles tempo sync; K2 selects 1/32, 1/16 or dotted 1/16; follows internal or valid external clock BPM. Delay time limited to 8191 half-rate samples (~371 ms) at slower tempos, so longest division may be clipped. Toggle back to free milliseconds using REC.
- CONSTELLATION ARP: while running, hold physical keys to arpeggiate them in ascending order across octave range. Existing rhythmic hits and velocity remain; no keys returns to scale-based ARP. OCT buttons transpose generated output, including MIDI. FLOW capture still captures the stored scale pattern, not the live held chord. External MIDI notes do not feed held-key arpeggiation yet.
- User/session storage now 2196 bytes; reads previous 1976-byte sessions and defaults new operator envelopes. New sessions are not backward compatible with older firmware. Keep backups. Operator envelopes, ring and tempo sync are saved in user patches/session. Native hardware storage not tested.
- WebAssembly regression tests and additional audio/MIDI/storage tests in TEST_RESULTS.txt. No native build or physical testing; no flash package.

## v0.8.5 — Cinematic Interface
Visual-only follow-up to 0.8.4: layered PULSE and FOLD perspective, analytic trails for ORBIT and DUST, FUSION bridge particles and ring indicator, revised TAPE / CHORUS / SPACE graphics, boot orbit details, short header transition accent. No new framebuffer, sound parameters or storage format. The existing 32 ms graphics target is not a measured native frame rate. Geometry trails are redrawn, not retained pixel persistence. No full-screen transitions. Native CPU, display bandwidth and subjective sound quality remain unverified. `tests/cinematic.cjs` checks actual framebuffer changes; set BASELINE to the v0.8.4 WASM for exact PCM comparison and FRAME_DIR to export raw RGB565 snapshots. Do not flash.

## v0.8.6 — Sonic Palette / ABYSS (supersedes earlier controls where different)

- 102 expanded factory recipes revoiced using independent engine-specific spectral choices, family-dependent articulation and individual FM operator envelopes. The first 18 legacy recipes are retained (global DSP changes can still change their sound). The artist bank has individual family assignments. Global FX remain unchanged on preset load. Recipes are not auditioned or mastered; tests measure signal properties only.
- PULSE SHAPE now offers TRI, SAW, PULSE, SINE, OCTAVE, PHASE. K3 is PWM, octave-harmonic mix or phase-modulation depth depending on shape. LFO 1 destination 4 modulates this shape control in PULSE, and continues to control table position in TERRAIN/FUSION. New shapes apply to standalone PULSE only. Existing FUSION analog sources retain their three waveform types.
- TERRAIN odd-harmonic and metallic table banks have greater spectral contrast. DUST presets include tuned and untuned noise, with revised transient and gain settings. FUSION recipes explicitly vary source pairing, ring modulation, mix and movement.
- DECAY has a fourth page, ABYSS: press FX then SEL three times from TAPE (or use SELECT to browse). WET (K1) shares SPACE's ROOM setting; DECAY (K2) controls feedback, DAMP (K3) controls high-frequency absorption, MOTION (K4) controls delay modulation. WET=0 leaves the dry signal; at maximum it removes the dry room contribution, leaving the other FX independent. SAVE still bypasses DECAY; REC still toggles sync on SPACE. ABYSS includes a dedicated animated display. Four independent half-rate delay lines, a normalized Hadamard matrix, two input allpass diffusers, fractional-delay modulation and feedback damping. Fixed-point, bounded feedback, no copied external source code. New room storage is about 17 KiB including diffusion, replacing 4 KiB; the additional ~13 KiB is not yet validated in a native build. No shimmer, reverse or freeze mode. Longer tails are measured, not a calibrated RT60 specification.
- Existing session format is retained; new room controls are packed into formerly unused bits with 8-level recall resolution; old sessions load the default ABYSS controls. New oscillator shapes and encoded room settings may not be correctly understood by older firmware; keep backups. No hardware flash performed.
- Reference concepts: Julius O. Smith III, *Physical Audio Signal Processing*, FDN Reverberation: https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html ; Jon Dattorro, *Effect Design, Part 1: Reverberator and Other Filters* (1997): https://aes.org/publications/elibrary/elibrary-page/?id=10160 . Original constrained FDN, not a reproduction of Dattorro's topology or a commercial reverb.
- `tests/palette.cjs`: long/short reverb comparison, stereo, bounded output and spectral proxies. `tools/render_palette.cjs` creates six demo excerpts (uniform output gain only).

## v0.8.7 — TERRAIN Spectral Edition
K1 selects 128 banks, K2 scans the position continuously. Legacy banks 1–4 remain unchanged. The 124 new banks interpolate three AKWF source cycles each; see TERRAIN_LIBRARY.md for the bank map. The same bank controls work in FUSION source A/B. DNA and new factory recipes use the expanded bank range. The bright centre trace shows the selected position in the waveform grid. The original source cycles were downsampled to 64 samples and quantized to signed 8-bit for compactness; no mipmapped anti-aliasing is implemented. No WaveEdit multiframe files imported. Native testing pending.

## v0.8.8 — INFINITE

FX → SEL four times from TAPE opens INFINITE (page 5). K1 SHIM sets granular pitch-shift feedback, K2 SHIFT selects nominal +7/+12/+19/+24 semitone ratios, K3 FREEZE switches on/off (REC toggles), K4 REV mixes crossfaded reverse playback of existing delay history (roughly 93 ms windows). Set ABYSS WET above zero to hear shimmer/freeze. Freeze suppresses new reverb injection and reduces loss; it is not mathematically infinite and may slowly decay. SAVE still bypasses all effects. New INFINITE parameters are volatile and not stored; older saved patches remain compatible. Reverse is a short reverse-delay texture, not a full reverse reverb. Additional buffer 4096 bytes; audio quality, tuning, and native CPU/RAM not yet validated.

## v0.8.9 — Spectral Motion
TERRAIN: SEL or SELECT cycles through MAIN, SPECTRAL MOTION and SPECTRAL SHAPE. ALGORITHM still changes engine. MAIN retains BANK/POS/TONE/DRIFT. MOTION: WARP (phase bending), UNISON (three oscillators with linked symmetric detune), SCAN (sine scan depth), RATE (scan speed). SHAPE: RANDOM (smoothed sample-and-hold position modulation), SYNC (variable-ratio phase reset), SOFT (crossfade toward sine), POS (base wavetable position). All controls 0–127. Unison, warp, scan, random, sync and soft default to zero on preset load. Scan combines with existing position modulation; display uses effective scan position and warped oscillator waveform, not the full three-oscillator output. FUSION: SELECT pages 11–14 provide equivalent motion/shape controls for sources A/B (active only for TABLE sources). No new waveform buffers; existing 128 banks. Existing save format unchanged; new motion/shape controls are temporary and do not persist yet. Preset and user-patch loads reset these controls. Hard sync may alias at high pitches; native CPU, memory and musical listening remain unverified. SOFT is a sine crossfade, not a spectral EQ. No separate cross-bank morph or independent detune knob yet.

## v0.8.10 — Techno Lab
Press ENV, then SEL or SELECT to cycle through four pages:
- AMP: attack, decay, sustain, release (unchanged).
- FILTER ENVELOPE: attack, decay, sustain, bipolar cutoff amount (-127..127).
- PITCH ENVELOPE: initial pitch offset (-48..48 semitones), decay, filter-envelope release, drive. Pitch glides toward the played pitch with a linear frequency-ratio ramp. This is a one-shot pitch envelope, not a full pitch ADSR.
- FILTER / DRIVE: cutoff, resonance (0..100), drive, type (0 LP, 1 HP, 2 BP). Available for all engines.

Filter and pitch envelopes retrigger per voice. Zero amounts retain existing articulation. Selected factory bass, percussion and keys recipes use the new envelopes. New envelope controls persist in session/user slots; extended storage is 2264 bytes. Older 1976-byte base and 2196-byte FM-envelope sessions are accepted; new fields default to neutral. New-format saves are not backwards compatible. The previous Spectral Motion and Infinite Space parameters still have their prior persistence limitations.

Suggested starting recipes (control units, not milliseconds):
- Acid-style PULSE: saw, cutoff 25, resonance 75, drive 28, filter A 0 D 30 S 0 AMT +90, short amp decay.
- Kick-style PULSE: sine, detune/sub 0, amp A 0 D 24 S 0 R 8, pitch +36 D 12, cutoff 110.
- Dub stab TERRAIN: analog bank, cutoff 35, resonance 32, filter A 0 D 36 S 10 AMT +65, ABYSS and tempo delay.
- Industrial FOLD: pitch +12 D 18, filter A 0 D 20 S 12 AMT +70, drive 65.

Tests: 22 Node/WebAssembly suites. No native build, CPU benchmark or listening-based validation; high pitch shifts may alias. Existing filter topology is unchanged (not a component-level TB-303 emulation). Graphics are actual parameter diagrams, not audio spectrograms. Do not flash before hardware validation.

## v0.8.11 — Engine Character
PULSE now offers nine oscillator shapes: TRI, SAW, PULSE, SINE, OCTAVE, PHASE, HARM (fundamental plus 3rd/5th harmonics), SYNC (variable-ratio phase reset), RECT (crossfade to DC-centered full-wave rectification). K3 COLOR changes the harmonic mix, phase reset ratio or rectification depth for the three new shapes. DUST now offers six types, including AIR (high-pass noise) and CRUSH (2–9-bit quantized noise, K2 controls depth). These two noise modes also work in either FUSION noise source. ENV page 4 and ORBIT filter page offer LP2, HP, BP, NOTCH (complementary band rejection), LP1, DRY (filter bypass; drive and amp still active). These are responses from the existing filter topology, not new circuit models. Existing preset indices and memory layout are unchanged; new oscillator, noise and filter indices persist in the existing slots. Older firmware clamps the extended indices. Existing factory recipes are unchanged; DNA can select the extended PULSE shapes. No added waveform buffers. No bandlimiting for new sync/rectification modes; high pitches may alias. Native CPU, memory, sound quality and hardware testing remain outstanding. INFINITE and Spectral Motion controls still have previous persistence limitations.

## v0.8.12 — Genre Sound Library

200 factory patches (120 legacy + 80 new) across 19 nonempty browser categories. The 10 new categories have eight patches each, curated as explicit oscillator, envelope, filter and drive recipes. Each new category applies a shared FX profile including ABYSS, tape, chorus, delay and/or shimmer. Loading another genre replaces the FX profile; leaving genre patches for a legacy patch resets FX controls to dry defaults, while switching between legacy patches retains the existing FX behavior. Existing FX buffers are not cleared on patch change. HOME/REC opens LIBRARY, ALGORITHM selects category, SELECT browses, SEL loads. FX/SAVE bypasses all effects. The new 2460-byte storage includes exact ABYSS parameters, shimmer/interval, reverse and 14 wavetable motion controls for current patch and eight user slots. Old 2264-byte storage migrates; no frozen audio is serialized, FREEZE is off on recall. New storage is not backward readable. See FACTORY_LIBRARY.md for names. No subjective audition or native hardware validation. Do not flash.

Demo: `node tools/render_genre_demo.cjs output.wav` after building WASM; one patch per genre, with original note phrases, brief boundary fades and a uniform gain multiplier of 8. No external effects.

## v0.8.13 — Motion Graphics
Display-only changes: eight approximate spectral bins from the output scope (64 decimated samples, triangular window, smoothed display); full-bank TERRAIN perspective with actual modulated position highlighted; ABYSS/INFINITE feedback-reactive wireframe chambers; header transition scan. No changes to patch or audio processing. No additional framebuffer. 32 ms target unchanged. Short decimated scope analysis is illustrative, not a calibrated spectrum analyzer. Native CPU, display throughput and audio deadline behavior are not validated.

## v0.8.14 — Final Refinement
- FUSION visualization has layered orbits and uses the actual modulated wavetable shape for wavetable sources.
- INFINITE uses a deeper chamber and moving particles, distinct from ABYSS.
- Spectrum analysis executes only on screens displaying the spectrum.
- PULSE hard-sync waveform applies a PolyBLEP correction at the master phase reset. Aliasing reduction is not yet quantitatively measured.
- Extreme-effects stress test covers five genre presets, repeated four-key chords and releases, maximum requested effect settings and toggles. WebAssembly only; no native timing or hardware validation. No storage format changes.

## v0.9.0 Hardware pre-validation
Simulator-only candidate. `./fm1 dev` remains available; `./fm1 audit` performs native compile/link and FOMA checks in Docker without producing an install package. Flashing through the wrapper is disabled. See `HARDWARE_VALIDATION.md`. Audio algorithms and presets unchanged; delay/chorus buffers moved to POOL. Native and physical validation remain pending.

## v0.9.1 Filter Character
ENV > page 4 (FILTER / DRIVE): K4 selects LP2, HP, BP, NOTCH, LP1, DRY, LADDER, ACID BP. The last two are nonlinear four-pole-inspired modes with bounded feedback and input soft saturation. K1 cutoff, K2 resonance and K3 drive remain unchanged; filter envelope applies to both. The response drawing is schematic, not an analyzer. Existing preset defaults remain unchanged; user memory stores the new filter indices in the existing format. Native compilation and hardware validation remain pending. Do not flash.

## v0.9.2 Performance & Modulation
- GLO opens SIGNAL. SEL or SELECT cycles Routing, Clock, Expression. Expression has K1 TARGET (CUT/FM/MIX/DRIVE), K2 DEPTH (0–127), K3 BEND (1–12 semitones, default 2), K4 MACRO (0–127). Positive modulation is additive and bounded; zero macro/wheel/pressure preserves legacy sound. Macro applies to local keys, generator and incoming MIDI voices; incoming wheel/pressure apply only to their own channel's voices. FM and MIX targets are meaningful on applicable engines. DRIVE adds soft saturation. Expression meter displays selected input channel, or channel 1 in OMNI.
- Incoming MIDI Pitch Bend (14-bit, per channel), CC1 modulation wheel, channel pressure, CC64 sustain, CC120 all sound off (local voices only; effect tails remain), CC121 reset controllers, CC123 all notes off. Pedal release and note off are accepted even after input-channel changes. No controller forwarding to external synths. Controller and macro settings are volatile, not stored; no native/hardware validation.
- All 28 JS suites and preflight pass. Audit-only protection retained.

## v0.9.3 — Spectral HD
TERRAIN and both FUSION wavetable sources retain 128 bank indices. Four legacy procedural banks are unchanged; 124 derived banks now interpolate five anchors. Eight additional AKWF CC0 cycles imported at original 256-point unsigned 16-bit resolution, converted to signed Q15 with DC removal and phase alignment. The 27 previous 64-point sources are reconstructed, not original HD imports. Seven precomputed harmonic-limited levels are selected by oscillator phase increment, with conservative allowances for sync, warp and unison. This reduces potential aliasing but does not eliminate interpolation images, nonlinear or hard-sync aliasing. Existing patches retain their indices but may sound different. See TERRAIN_HD_LIBRARY.md. Build remains audit-only; no physical installation.

## v0.9.4 — CLOUD / Advanced Ambient Effects (first pass)
FX -> sixth page CLOUD (SEL five times from TAPE). K1 MIX (additive wet amount), K2 SIZE (window delay excursion), K3 MOTION (read-head rate), K4 WIDTH (stereo spread). Four triangular crossfaded moving read heads reuse the existing half-rate echo buffer; no extra audio buffer. CLOUD can be combined with ABYSS, INFINITE and other DECAY effects. Defaults to off and resets on factory preset load; not yet persisted. The core ABYSS and SHIMMER algorithms are unchanged. This is a granular-style moving-window delay effect, not a full granular synthesizer or a new BLACKHOLE reverb. Native build, subjective audio and hardware performance not validated. Installation remains disabled.

## v0.9.5 — Monochrome Interface / first refinement
- Corrected preview decoding: panel framebuffer stores RGB565 high byte first; the previous offline preview conversion showed false colors. Browser already decoded correctly. `tools/framebuffer_preview.py` reproduces the browser conversion (requires Pillow).
- CLOUD now displays four animated grain streams shaped by width, size, signal energy and stereo effect levels. No audio code changes.
- `tests/monochrome.cjs` checks 20 captured screen states for neutral RGB565 pixels (small channel differences from quantization and text antialiasing are expected).
- Native performance still unverified; audit-only protection retained.

## v0.9.6 — Sound Library Refinement
The 80 genre presets retain names and indices. Selected presets use LADDER, ACID BP, NOTCH or LP1, with revised cutoff/envelope for acid and selected techno/dub presets. Individual CLOUD profiles on 44 genre presets (see source for exact settings), varying delay/reverb levels within each genre. The first 120 factory synthesis recipes remain unchanged. CLOUD MIX/SIZE/MOTION/WIDTH are now saved in current session and all eight user slots, with a separate checksum and migration from the 2460-byte previous format; new format 2500 bytes. Previous versions cannot read new sessions. To save CLOUD, press EDIT then SAVE, select slot, SAVE again. No changes to display rendering; monochrome regression retained. All factory patches are numerically tested, not auditioned or loudness-matched. Native build/CPU/physical validation pending; audit-only protection retained.

## v0.9.7 — Hardware optimization (simulator-verified)
Avoid redundant PULSE waveform evaluation before replacement by the selected shape; omit third oscillator sample evaluation when detune is zero, preserving phase evolution. Skip pitch bend conversion when centered and 64-bit pitch-envelope products after the envelope reaches zero, preserving original step clamps. No changes to preset recipes, display or memory format. All 32 existing JavaScript suites and native-access static/preflight check passed. Optional `node tests/optimization_compare.cjs /path/to/0.9.6/firmware.wasm` compares exact stereo samples for all 200 presets using 80 blocks of 1024 samples, four held keys and release. This comparison passed. Native compiler, CPU timing, physical display performance and installation remain unverified; no firmware package is generated.

## v0.9.8 — BLACKHOLE / Advanced Reverb
FX page 7: MIX (default 0), DIFF (80), MOTION (24), WIDTH (100). Optional late stereo diffusion of the existing ABYSS feedback network, two allpass stages per channel with different lengths, and sinusoidal stereo motion. Four new int16 buffers total 2232 bytes in POOL. Existing ABYSS decay controls remain separate; this is not a new independent long-decay FDN or an emulation of a commercial reverb. SHIMMER and CLOUD unchanged. New parameters persist in session/user slots; 2500-byte legacy memory migrates to 2540 bytes. Existing presets retain default-off BLACKHOLE. Native audit and physical testing pending, install packages remain disabled. Graphics remain grayscale; FX7 included in framebuffer regression.

### v0.9.9 — Generative Art
- PULSE: perspective oscillator ribbon with transverse connections.
- FOLD: concentric folded polar ribbons.
- DUST: four rotating particle streams, influenced by noise color and signal energy.
- ABOUT version corrected. No audio or storage changes; native validation still pending.
- Verified all 21 sampled screens neutral in RGB565, all regression suites and preflight; 200 factory presets bit-identical against v0.9.8 in the reference scenario.

## v1.0.0-rc1 — cumulative release candidate
See RELEASE_CANDIDATE.md for changes, numeric preset level reports and remaining physical validation gates. Installation remains disabled.

## 1.0 RC2 — Deep Synthesis

EDIT, then SELECT encoder or SEL cycles the additional pages of PULSE (5 total), FOLD (3 total), DUST (3 total). ALGORITHM still switches engines. PULSE oscillator pages set waveform, semitones (-24..+24), level and color separately; editing an oscillator activates Deep mode, and the mixer page can disable it. FOLD adds up to four folding stages, input waveform, gain, bias, modulation-envelope depth and wet blend. DUST adds a pitched resonator blend, integer harmonic ratio, bandwidth and audio-rate amplitude modulation. These additions default off to retain legacy factory recipes. Existing graphical engine animations remain; new pages show parameter labels and values. Extended settings are 2760 bytes when used, otherwise the legacy 2540-byte format is retained. The session and user slot storage include the added controls. Native audit and physical testing remain required; install packaging stays disabled.

## 1.0.0-rc3 — Modulation Matrix
LFO (from EDIT), then SEL twice, or SELECT, reaches the new four-slot matrix. K1 slot, K2 source (OFF, LFO1, LFO2, velocity, amp envelope, mod envelope, live macro, channel pressure, deterministic noise state), K3 destination (cutoff, FM index, wavetable position, Fusion mix, drive, fold, pitch, resonance), K4 bipolar depth -127..127. Routes sum per voice per audio block. Destinations apply where relevant; FOLD also works with classic wavefolding. Envelope sources are block-rate, not sample-rate. Random is derived from the voice noise state, not an independent random LFO. Patch/session persistence adds a 112-byte extension (2872 bytes when used); legacy formats remain accepted. All routes default off. No native build or hardware test; flashing remains blocked. Tests exercise velocity on all eight destinations, positive/negative depth and session restore. Further engine pages and independent source controls remain to be implemented.

### 1.0.0 RC4 — Spectral Layering
TERRAIN EDIT page 4 and FUSION EDIT pages 15/16 expose independent wavetable harmonic layer mix, integer frequency ratio 1–4, positive morph offset and minimum harmonic band index. Band restriction applies to HD banks 4–127 only. Zero settings retain legacy behavior. Session and eight user patches persist the new controls; old settings are accepted. Simulator-only; native validation remains pending.

## 1.0 RC5 — Advanced FM
ORBIT now has eight pages: two new pages expose per-operator phase offset (0–127 steps of a full cycle), ratio, waveform, third-harmonic blend, drive and level. The six operators support integer ratios 1–16 and eight waveforms (sine, triangle, second harmonic, 1+3H, 1+5H, 1+2+3H, rectified, phase-distorted). Both FM sources in FUSION support the expanded ratio/waveform ranges; the new phase/sculpt controls address ORBIT/source A only. Phase is an offset, not fractional tuning. Drive is hard limiting after gain. The new parameters default to zero and do not alter the previous default signal path. Session and user slots include the 18 operator parameters, separately checksummed; the expanded storage size is 3116 bytes when used. Older formats remain readable; older firmware is not guaranteed to preserve new settings. EDIT, then SEL to cycle pages; SELECT or K1 selects the operator on the new pages. Existing animated visualizer retained. Test: five control differences, bounded four-note audio and session round-trip, 39 JS scripts (historical optimization comparison excluded), preflight. Native CPU, flash, physical display and installation remain unverified. Audit-only protection retained.

### 1.0 RC6 — FUSION cross modulation
FUSION EDIT page 17 adds A>B PM, B>A PM, A>B AM, DAMP (0–127). Phase offsets use bounded previous-sample source values, with adjustable one-pole damping in the modulation path. AM scales source B from source A. These are phase modulation and amplitude modulation, not frequency modulation of the phase increment. Noise sources may not respond to phase offsets. Settings are persisted in the session and user slots with a 40-byte optional extension; earlier formats remain readable. Default zero amounts preserve the original signal path. New monochrome modulation view is schematic, not an oscilloscope of the cross modulation signals. Native CPU and hardware still unverified; installation package remains disabled.

### 1.0 RC7 — PULSE advanced oscillators
PULSE EDIT pages 6 and 7 add independent fine tuning (-50..50 cents, linear interpolation between adjacent semitone frequencies), signed sub mix trim, three independent bipolar LFO2 color depths, and output boost with limiting. Deep Mode must be enabled in the mixer (or by editing oscillator pages) for these controls to affect sound. Color modulation is block-rate and depends on waveform. Defaults are zero, preserving old recipes; session and user patches use an optional 76-byte checksummed extension (3232 bytes when used). Previous settings formats remain readable. Eight controls tested for audio differences and session round-trip. Existing visualizer retained. 41 JS scripts completed, historical comparison excluded; preflight passed on clean retry after interrupted build left dummy test artifacts. Native hardware not validated; audit-only remains enabled.

### 1.0 RC8 — FOLD Harmonic Sculpting
FOLD now has six EDIT pages (SELECT/SEL). With multistage folding enabled and MIX nonzero, HARMONIC INPUT blends second/third harmonics and applies asymmetric shaping and input gain; FOLD MODULATION adds signed LFO2/amp envelope gain, LFO2 bias and a parallel softer fold; OUTPUT MIX blends sine/sub oscillator, adds output gain and blends the shaped pre-fold input. All 12 controls default to zero, preserving legacy recipes, and persist in session/user patches. Extended save size 3344 bytes when used; previous formats accepted. LFO controls are block-rate. Existing visual animation retained. Simulator only; native CPU and flash validation outstanding.

### 1.0 RC9 — Advanced Resonators
DUST has six edit pages. Two additional quadrature resonators (R3 and R4) are cascaded with the existing noise/resonator path, each with mix, integer ratio (displayed as offset 0–7, actual 1–8), and bandwidth/color. Added LFO-phase-derived tremolo with rate multiplier, random sample sparsity, smoothing, pitched sine blend, and bounded output gain. All default to zero (bypass); new per-voice state is reset at note allocation. Twelve controls are stored in session and user patches with checksum and migration from earlier formats. Maximum settings record 3456 bytes. No change to hardware installation protection. New pages retain existing DUST animation. CPU and audible quality not validated on physical FM-1.

### 1.0 RC10 — TERRAIN Spectral Sculpt
TERRAIN reaches six EDIT pages. SPECTRAL SCULPT adds second-harmonic phase modulation, offset morph blend, octave wavetable blend and rectification. SPECTRAL OUTPUT adds signed-square contrast, sine blend, third harmonic and bounded output gain. Eight parameters default to zero and affect standalone TERRAIN only; existing FUSION spectral controls are unchanged. Extra harmonic/nonlinear processing can introduce aliasing. Session and user slots support a checksummed optional 76-byte extension (3532 bytes); legacy record formats remain accepted. Existing monochrome animation retained. Eight control ablation tests, bounded polyphonic audio and session round-trip passed; 44 JS suites passed, one historical comparison excluded. Preflight passed separately after timeout during the combined run. Native performance remains unverified, flashing disabled.

### 1.0 RC11 — Deep Synth library and navigation
24 appended original factory recipes (four per engine), in a new DEEP SYNTH category; indices 0–199 remain unchanged. The new patches use the advanced editing controls, modulation matrix and selected spatial effects. Synth pages now show current/total page numbers and a segmented position indicator. Engine selection resets the editing page to its first page. ABOUT reports RC11. Settings layout unchanged; old builds cannot recall new factory indices reliably. No subjective listening or native hardware validation. Flashing remains disabled.

## 1.0.0 RC12 — Session expression and release audit
- SIGNAL / EXPRESSION target, depth, bend range and macro amount now persist globally when SAVE is pressed on the MIDI page. Wait for silence and the delayed save. These are session settings, not per-patch settings.
- Optional 3540-byte session extension with checksum; older formats restore default expression settings. Default expression continues to use the previous compact formats.
- PRESET_LEVELS_RC12.csv measures all 224 factory presets (four held keys, fixed test window, stereo RMS and peak). No normalization or audio recipe changes were applied.
- 46 JavaScript scripts passed, one optional reference comparison skipped; preflight passed. Native audit blocked by unavailable JieLi PI32v2 compiler; see HARDWARE_AUDIT_RC12.json. No physical validation or flash package.

## 1.0.0 RC13 — Factory level refinement
- Increase factory-only patch gain on one-based slots 4, 46, 73, 93, 137, 139, 163, 168 and 171, using twice the existing gain subject to the existing 255 cap. The raw recipe loader is kept separate so dependent recipes do not inherit these trims; saved user patch data and memory layout are unchanged.
- PRESET_LEVELS_RC13.csv records the same fixed four-key stereo audit as RC12: all nine targeted patches improve by 2.45–6.03 dB RMS (rounded), the other 215 rows are unchanged to the reported precision, and maximum peak remains -12.63 dBFS. Slots 73 and 171 remain below -45 dBFS RMS; perceptual listening is still required. No envelope, oscillator, or FX changes were made.
- Simulator-only candidate; native toolchain and physical validation remain required. Do not flash.

- RC13 regression: 47 JavaScript scripts passed, 1 optional historical comparison skipped; preflight passed.

## 1.0 RC14 — Monochrome editor refinement
Parameter-driven animated diagrams in advanced PULSE, FOLD, DUST, TERRAIN, ORBIT and FUSION pages. Signed negative values now have a directional indicator; FM page subtitles identify the editing function. No DSP or preset changes. Simulator framebuffer neutrality checked across 50 editor page visits and the existing 21 screen checks. Native hardware performance remains unverified; installation remains disabled.

## 1.0 RC15 — Release safety audit
No synthesis, preset or animation changes. Version labels updated. Browser install, external-package install, stock install and resume writes now fail closed when build metadata is absent or audit_only is set. Windows flash wrapper also refuses installation. This is a guard for the supplied UI, not a guarantee against external tools. 49 JavaScript regression scripts passed, one historical comparison skipped; separate RC14 comparison found all 224 factory presets bit-exact (80 blocks of 1024 stereo frames per preset). Static MMIO and stale package cleanup passed. Native compiler unavailable; see HARDWARE_AUDIT_RC15.json. No native CPU, memory, or physical validation. Do not flash.

## 1.0.0 RC16 — Extended Stress Test
No DSP or preset changes. Adds six combined simulator stress scenarios, updates version display, and retains audit-only install guards. See RC16_STRESS_RESULTS.txt and HARDWARE_AUDIT_RC16.json. Native and physical validation remain outstanding.

## RC17 — Native linker compatibility

RC16 native audit on the user's Mac failed with `__divdi3` in `audio()` (64-bit division/modulo unsupported by the target runtime). RC17 replaces wide division with exact 64/32 division implemented using 32-bit operations, and replaces nonnegative power-of-two divisions with shifts. No preset or graphics changes. WebAssembly compiled; expression, matrix, PULSE detail, techno, FOLD detail and monochrome tests passed. All 224 presets matched RC16 bit-for-bit in the 80-block comparison. Native audit must be rerun on the Mac; installation remains disabled. No physical validation claimed.

## RC18 — Native ROM-literal mitigation

RC17 native linking succeeded on the user's Mac, but the conservative ROM scan flagged 0xffc07f82, loaded into r2 and used in a signed comparison. This value is -32768*127-126, consistent with optimization of a signed PCM clamp after integer division by 127. RC18 separates all 26 signed PCM saturation calls into a noinline helper, retaining the exact arithmetic and leaving the ROM scan and audit-only protections intact. Native audit must be rerun on the Mac; no native pass or hardware validation is claimed. Six targeted WASM test scripts passed, and all 224 factory presets matched RC17 bit-for-bit in the 80-block stereo comparison.

## RC21
See HARDWARE_TEST_RC21.md and RC21_TEST_RESULTS.txt for performance changes, diagnostic navigation, build gate and limitations.

### RC23 — FM performance optimization
Dedicated stable-envelope ORBIT path, FM graph pruning, exact bounded gain division and specialized envelope/no-envelope operator paths. All four voices, 44.1 kHz, all 224 presets and existing effects and monochrome graphics retained. See HARDWARE_TEST_RC23.md for hardware baseline, tests and remaining limitations.
# RC24 — Smart Voice Allocation

Build with `./fm1 package-test`; only install using M-Flasher after native PASS and firmware-only map review. Never change bootloader. Keep RC23 package and verified original backup. Native and physical testing pending.

Four voice allocator: same held pitch/source retrigger, free slot, quietest released/pedal-held slot (oldest tie), oldest held slot. A replaced voice's last mono dry sample is attenuated over 128 frames (~2.9 ms at 44.1 kHz) while the replacement starts with a fresh amp envelope and reset filter/feedback histories. This is a scalar de-click ramp, not an additional oscillator or full crossfade. Global effects are not reset. No patch layout changes. PERFORMANCE reports VOICE STEALS, reset with SAVE. REC toggles graphics. Identical overlapping MIDI note-ons at the same pitch/channel retain retrigger semantics, not stacked note ownership.

Test: hold four notes, add fifth, release first, release another and add sixth, pedal test, rapid chord changes; record PEAK US, LATE BLOCKS and VOICE STEALS. Compare long four-note chord without replacement separately; voice allocation cannot fix CPU overruns during four held notes. 53 JS suites passed, one historical comparison skipped, static MMIO check passed. WASM 283178 bytes. Native timing and subjective click audibility unverified.

## RC25 — Wireless & Performance Test

Optional BLE MIDI (GLO > WIRELESS, K1; radio defaults off), experimental Big Screen v1/v2 via USB/BLE (K2), bounded transmission that yields to audio load, and exact block-level sustain-path phase/envelope optimizations. See HARDWARE_TEST_RC25.md for verification and limitations. No automatic install; native audit required. All previous engines, presets, effects and four-voice allocation retained.

## RC26 — DSP Performance Test

Specialized general FM path, exact half-rate wet caching, FDN reuse and BT state in PERFORMANCE. See HARDWARE_TEST_RC26.md. Native audit and physical timing required.

## RC27 — FUSION Performance Test

Full-rate specialized FUSION DSP and optional half-rate source rendering (ECO); see HARDWARE_TEST_RC27.md for controls, limitations and validation.

## RC28 — Sound & Workflow

Numbered factory library, 82 revoiced recipes, HOME filter shortcuts and direct monophonic STEP capture/editing; FLOW and CONSTELLATION retained. See HARDWARE_TEST_RC28.md for controls, limitations and physical validation.

## RC29 — STEP stability increment

Non-destructive resize and cycle-boundary playback length updates. See HARDWARE_TEST_RC29.md.

## RC30 — Sound Refinement
See HARDWARE_TEST_RC30.md, RC30_TEST_RESULTS.txt, RC30_STRESS_RESULTS.txt and PRESET_LEVELS_RC30.csv. Source and simulator only; hardware unverified.

## RC31 — Artist Signature
20 existing signature presets revised with independent envelope and cutoff contours, conservative modulation and no DSP loop changes. See HARDWARE_TEST_RC31.md.

## RC32 — Spectral Refinement
Nine existing genre presets revised in-place (FM, Fusion, Terrain); no additional synthesis or effects paths, voices, buffers, or recipe storage. All deep-engine base presets were excluded to prevent indirect changes. See HARDWARE_TEST_RC32.md.

## RC33 — Spatial Refinement
Eight factory effect wet amounts adjusted in place. No new DSP paths or buffers. See HARDWARE_TEST_RC33.md and RC33_CHANGED.json for scope and simulator results.

## RC34 — Musical Performance
Chromatic generator and optional STEP scale lock. See HARDWARE_TEST_RC34.md for controls, limitations and validation.

## RC35 — Continuous held-key ARP
See HARDWARE_TEST_RC35.md and RC35_TEST_RESULTS.txt. Simulator-only; native validation required.

## RC36 — Creative sequencing
See HARDWARE_TEST_RC36.md and RC36_TEST_RESULTS.txt. Simulator-only; native validation required.

## RC37 — Interface & Navigation
See HARDWARE_TEST_RC37.md and RC37_TEST_RESULTS.txt. Simulator-only; native validation required.

## RC38 — Final Optimization
Library selection now finds the family position in one pass instead of repeated scans. No DSP, preset, voice or persistent-state changes. See HARDWARE_TEST_RC38.md for final preflight and native audit limitations.

## RC39
STEP live editing and muted note visibility; native and physical validation pending. See HARDWARE_TEST_RC39.md.

## RC40
See HARDWARE_TEST_RC40.md for stopped STEP editing fix and regression results. Native and physical validation pending.

## RC41
See HARDWARE_TEST_RC41.md for live scale/root controls and validation limits.

## RC47 — Rhythmic Mutation
See HARDWARE_TEST_RC47.md for controls, tests and limitations.
