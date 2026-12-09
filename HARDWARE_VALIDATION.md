> Historical development notes: older reports cited below are preserved in the [pre-cleanup Git snapshot](https://github.com/signalstate-studio/drift-state-fm1/tree/b16951590ac4083441b6cfe8340ea6feaf45c2e5). Current release status: [RC49 validation record](docs/release-validation.md).

# DRIFT STATE 0.9.0 — hardware pre-validation (not a flash release)

## Run on your Mac
1. Keep the FM-1 disconnected. Start Docker Desktop.
2. In this directory run `./fm1 audit` (no install package is generated).
3. Share the terminal output or `build/hardware-audit.json`. A PASS means compilation/linking and static checks passed, not that hardware operation is validated.
4. `./fm1 dev` still starts the simulator; this candidate intentionally does not generate an FWSC. The `./fm1 flash` wrapper refuses installation. The inherited FOMA rescue and other-file tools are not a safety guarantee; do not use them to install this candidate.

## Checks in this release
- JieLi PI32v2 compiler required (not available in the development environment; download failed DNS resolution).
- FOMA source MMIO checks: PASS. Native linker and disassembly checks: NOT RUN here.
- Native audit builds the RAM update loader and the application, checks XIP entry, ROM addresses, RAM code calls, image size and native memory usage. No package is created. Output reports exact native memory if compilation/linking succeeds.
- FOMA linker budgets: 581564 bytes application slot (0x8DFBC); 96 KiB ordinary RAM; 336 KiB POOL; 24 KiB RAMTEXT. These are linker limits, not measurements of actual occupancy.
- Echo and chorus buffers moved to POOL (18,432 bytes relocated; total static buffer size unchanged). Source uses the same fixed-size arrays.
- A 32-bit i386 freestanding application-only object estimate: .bss + .data 14,244 bytes, .pool 38,912 bytes. Not the native compiler and does not include platform/stack or provide a flash-size estimate. Platform framebuffer alone uses 115,200 bytes in POOL (240x240 RGB565).
- Current settings 2,460 bytes, platform maximum 12,276 bytes; physical persistence and interrupted writes are unverified. FOMA writes header last, not a redundant backup.
- 26 existing WebAssembly regression suites plus preflight test passed. See TEST_RESULTS.txt.

## Remaining gates (do not flash yet)
- Actual native compile/link, memory and disassembly report.
- Confirm exact physical hardware/firmware version, update compatibility, stock backup and recovery plan. The upstream README describes Felucca rescue and stock V15; not verified for this individual device. Do not assume it is safe.
- Before physical testing: review native build output, power-loss recovery, flash layout and firmware packaging; explicitly approve a separate installation candidate.
- On hardware: measure worst-case audio callback CPU headroom (256 frames at 44.1 kHz = 5.80 ms), display refresh/interrupt contention, audio dropouts, temperature, MIDI and USB, flash save behavior. Test four voices + dual FM/wavetable unison + ABYSS/Shimmer + sequencer + graphics. Check clean boot, shutdown and recovery. No claims of physical validation until measured.

## RC15 update
Current maximum session record 3540 bytes (platform capacity 12276). Previous object estimates above are historical, not RC15 estimates. Native audit attempted again; source MMIO PASS, native NOT RUN (compiler missing), physical NOT TESTED. Browser write actions and Windows wrapper now explicitly blocked. Run `./fm1 audit` with device disconnected and share `build/hardware-audit.json` before any installation candidate is considered.

## RC16 extended stress
Six independent WASM sessions start with the first preset of each four-preset Deep Synth group, raise the seven FX pages' controls (except Freeze), play four keys, run the generator, send MIDI note/bend/modulation messages and navigate FX. 11,747,328 stereo frames total; finite bounded audio and neutral final framebuffer in each scenario. See RC16_STRESS_RESULTS.txt. This is a deterministic stress scenario, not exhaustive parameter coverage or a real-time benchmark. Native compiler still absent. Flashing remains blocked. No DSP or preset change in RC16.

For native verification on your Mac with FM-1 disconnected, run `./fm1 audit` and retain `build/hardware-audit.json`. For optional simulator stress, run `./fm1 build` then `./fm1 shell` and `node tests/extended_stress.cjs` inside the container. A successful native audit is not permission to flash.
