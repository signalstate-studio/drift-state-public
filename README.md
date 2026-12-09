# DRIFT STATE

![DRIFT STATE — monochrome edition](docs/card.png)

**An alternative multi-engine synthesis environment for the M-VAVE FM-1.**

By Signal State Studio × A War at Tarawa.

DRIFT STATE combines six synthesis engines (ORBIT, PULSE, FUSION, TERRAIN, FOLD and DUST), 224 factory sound recipes, spatial effects and a generative sequencer. It is an independent open-source firmware based on [FOMA](https://github.com/konsumer/foma) and [Felucca](https://github.com/hugelton/Felucca).

> **Release candidate 1.0.0-rc50 — FM-1_9222.** Native build, device identity, installation from stock V15 and FMINI 1, full stock recovery and web exit to FMINI 1 passed on one original-flash FM-1. Public distribution is pending final rights review and remaining validation.

## Explore

- [Quick Start & Reference (PDF)](docs/user-guide.pdf)
- [Factory sound library](FACTORY_LIBRARY.md)
- [Detailed firmware documentation](DRIFT_STATE_README.md)
- [Hardware validation record](docs/release-validation.md)
- [Publication instructions](docs/publication.md)

## Features

- Six sound engines, four-voice polyphony and 224 factory recipes.
- STEP and FLOW sequencing, up to 32 steps, eight pattern slots.
- Live scale and root quantization, octave transposition, swing and per-step probability.
- Reversible melodic and rhythmic mutation; CONSTELLATION generative modes.
- Monochrome interface, spatial effects, MIDI connectivity.

## Build locally

With Docker running, from the repository root:

```sh
./fm1 audit
./fm1 build
./fm1 package-test
```

The last command explicitly produces `build/hardware-test/DRIFT-STATE-RC50-test.fwsc` and a manifest. Use only on the intended FM-1 test unit after backing up and preparing a known recovery path. Automatic flashing remains disabled. For browser development use `./fm1 dev`. The static RC50 emulator in `docs/emu/` has been rebuilt and verified byte-identical to the RC49 WebAssembly binary; it contains no installable firmware. Serve over HTTPS or localhost.

## Installation and recovery

See the [hardware validation record](docs/release-validation.md) for tested routes and remaining limitations. Tested hardware uses flash ID 0x856014; newer flash hardware and direct web installation of DRIFT STATE have not been physically validated. Consult the [Firmware Hub rescue guide](https://thefirmwarehub.com/kb/#rescue) before switching. Never disconnect power or USB during writing. Back up sounds and patterns; switching firmware can erase or invalidate saved data.

## Licence and credits

GPL-3.0-only for the DRIFT STATE/FOMA/Felucca code, with separately licensed third-party components as documented in [LICENSING.md](LICENSING.md), [LICENSE](LICENSE), [SOUND-PROVENANCE.md](SOUND-PROVENANCE.md) and the original notices. Built on FOMA (konsumer), Felucca (Leo Kuroshita / Hügelton Instruments), SLOOP (isod89), Dinghy (zvenson), and related upstream work. TERRAIN uses CC0 Adventure Kid Waveforms. The unused alternative M-VAVE SDK backend is not distributed as a working build target; its engine and remaining binary SDK archives/resources are omitted from the current tree. Original notices are retained.

Not affiliated with or endorsed by M-VAVE or the upstream projects.
