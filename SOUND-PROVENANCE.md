# Sound provenance — review before submission

- Factory sounds are parameter recipes for synthesis, not a sampled instrument library. The source includes `src/library.h`, `src/library_revoice.h`, `src/genre.h` and legacy recipes in `src/main.c`. The repository licensing document identifies the FOMA foundation and GPL-3.0-only code.
- TERRAIN incorporates Adventure Kid Waveforms, Kristoffer Karl Axel Ekstrand, CC0 1.0, with C conversion credited to Brad Roy. See `TERRAIN_LIBRARY.md`, `TERRAIN_HD_LIBRARY.md`, `tools/akwf_sources.txt`, `tools/akwf_hd_sources.txt` and `LICENSING.md`. Original source: https://github.com/KristofferKarlAxelEkstrand/AKWF-FREE .
- No files with the Hub's listed sample/bank extensions were found in the RC49 archive. That is not proof of provenance of all embedded tables.
- The unused proprietary M-VAVE engine binary was excluded from this publication preparation; Felucca is the configured backend. Upstream notices remain.
- Before public distribution, the maintainer must confirm the origin and redistribution rights of all original and inherited recipe/table material, including any external sound-bank inspiration, and approve or correct the draft `sounds` declaration. Do not submit a rights confirmation until this is done.

RC50 review: the source tree contains 27 AKWF source cycles plus eight additional HD source cycles, and parameter recipes rather than recorded musical samples. No files with the Hub-listed sound extensions were found. This is a technical inventory, not independent verification of every embedded value or a rights declaration on behalf of the maintainer.
