# TERRAIN HD — 128 banks

Four legacy procedural banks unchanged. 124 imported-source banks with five anchor frames. 27 reconstructed 64-point legacy sources plus eight newly imported 256-point AKWF cycles, original 16-bit data in `tools/akwf_hd_sources.txt`. Seven pitch-dependent harmonic limits (64, 32, 16, 8, 4, 2, 1). 35,840 bytes static Q15 data; no new waveform RAM.

## New source files (CC0)

- AKWF-c/AKWF_hvoice/AKWF_hvoice_0002.h
- AKWF-c/AKWF_fmsynth/AKWF_fmsynth_0002.h
- AKWF-c/AKWF_granular/AKWF_granular_0002.h
- AKWF-c/AKWF_cello/AKWF_cello_0002.h
- AKWF-c/AKWF_overtone/AKWF_overtone_0002.h
- AKWF-c/AKWF_bitreduced/AKWF_bitreduced_0002.h
- AKWF-c/AKWF_epiano/AKWF_epiano_0002.h
- AKWF-c/AKWF_eguitar/AKWF_eguitar_0002.h

## Bank anchors (one-based bank numbers)

005: oscchip -> eguitar_0002 -> theremin -> epiano_0002 -> dbass
006: theremin -> epiano_0002 -> ebass -> overtone_0002 -> eorgan
007: ebass -> overtone_0002 -> dbass -> fmsynth_0002 -> sinharm
008: dbass -> fmsynth_0002 -> eorgan -> eguitar_0002 -> oscchip
009: eorgan -> eguitar_0002 -> sinharm -> epiano_0002 -> theremin
010: sinharm -> epiano_0002 -> oscchip -> overtone_0002 -> ebass
011: oscchip -> overtone_0002 -> ebass -> fmsynth_0002 -> eorgan
012: theremin -> fmsynth_0002 -> dbass -> eguitar_0002 -> sinharm
013: ebass -> eguitar_0002 -> eorgan -> epiano_0002 -> oscchip
014: dbass -> epiano_0002 -> sinharm -> overtone_0002 -> theremin
015: eorgan -> overtone_0002 -> oscchip -> fmsynth_0002 -> ebass
016: sinharm -> fmsynth_0002 -> theremin -> eguitar_0002 -> dbass
017: overtone -> overtone_0002 -> sinharm -> epiano_0002 -> eorgan
018: sinharm -> fmsynth_0002 -> fmsynth -> epiano_0002 -> raw
019: fmsynth -> overtone_0002 -> eorgan -> epiano_0002 -> epiano
020: eorgan -> bitreduced_0002 -> raw -> overtone_0002 -> overtone
021: raw -> epiano_0002 -> epiano -> overtone_0002 -> sinharm
022: epiano -> epiano_0002 -> overtone -> fmsynth_0002 -> fmsynth
023: overtone -> overtone_0002 -> fmsynth -> bitreduced_0002 -> raw
024: sinharm -> bitreduced_0002 -> eorgan -> epiano_0002 -> epiano
025: fmsynth -> fmsynth_0002 -> raw -> overtone_0002 -> overtone
026: eorgan -> fmsynth_0002 -> epiano -> epiano_0002 -> sinharm
027: raw -> overtone_0002 -> overtone -> fmsynth_0002 -> fmsynth
028: epiano -> fmsynth_0002 -> sinharm -> overtone_0002 -> eorgan
029: overtone -> epiano_0002 -> eorgan -> bitreduced_0002 -> epiano
030: sinharm -> overtone_0002 -> raw -> epiano_0002 -> overtone
031: fmsynth -> overtone_0002 -> epiano -> bitreduced_0002 -> sinharm
032: eorgan -> fmsynth_0002 -> overtone -> overtone_0002 -> fmsynth
033: hvoice -> hvoice_0002 -> altosax -> granular_0002 -> oboe
034: altosax -> granular_0002 -> clarinett -> cello_0002 -> flute
035: clarinett -> cello_0002 -> oboe -> epiano_0002 -> theremin
036: oboe -> epiano_0002 -> flute -> hvoice_0002 -> hvoice
037: flute -> hvoice_0002 -> theremin -> granular_0002 -> altosax
038: theremin -> hvoice_0002 -> hvoice -> cello_0002 -> clarinett
039: hvoice -> hvoice_0002 -> clarinett -> epiano_0002 -> flute
040: altosax -> epiano_0002 -> oboe -> hvoice_0002 -> theremin
041: clarinett -> hvoice_0002 -> flute -> granular_0002 -> hvoice
042: oboe -> granular_0002 -> theremin -> cello_0002 -> altosax
043: flute -> granular_0002 -> hvoice -> epiano_0002 -> clarinett
044: theremin -> epiano_0002 -> altosax -> hvoice_0002 -> oboe
045: hvoice -> hvoice_0002 -> oboe -> granular_0002 -> theremin
046: altosax -> granular_0002 -> flute -> hvoice_0002 -> hvoice
047: clarinett -> cello_0002 -> theremin -> epiano_0002 -> altosax
048: oboe -> cello_0002 -> hvoice -> hvoice_0002 -> clarinett
049: fmsynth -> fmsynth_0002 -> clavinet -> overtone_0002 -> overtone
050: clavinet -> eguitar_0002 -> epiano -> bitreduced_0002 -> eguitar
051: epiano -> epiano_0002 -> eguitar -> bitreduced_0002 -> bitreduced
052: overtone -> overtone_0002 -> eguitar -> fmsynth_0002 -> fmsynth
053: eguitar -> eguitar_0002 -> bitreduced -> bitreduced_0002 -> clavinet
054: bitreduced -> bitreduced_0002 -> fmsynth -> epiano_0002 -> epiano
055: fmsynth -> eguitar_0002 -> overtone -> bitreduced_0002 -> eguitar
056: clavinet -> bitreduced_0002 -> overtone -> overtone_0002 -> bitreduced
057: epiano -> epiano_0002 -> bitreduced -> fmsynth_0002 -> fmsynth
058: overtone -> overtone_0002 -> bitreduced -> bitreduced_0002 -> clavinet
059: eguitar -> eguitar_0002 -> fmsynth -> epiano_0002 -> epiano
060: bitreduced -> bitreduced_0002 -> clavinet -> overtone_0002 -> overtone
061: fmsynth -> fmsynth_0002 -> eguitar -> bitreduced_0002 -> bitreduced
062: clavinet -> eguitar_0002 -> eguitar -> fmsynth_0002 -> fmsynth
063: epiano -> epiano_0002 -> fmsynth -> overtone_0002 -> clavinet
064: overtone -> overtone_0002 -> clavinet -> epiano_0002 -> epiano
065: cello -> cello_0002 -> violin -> epiano_0002 -> piano
066: violin -> epiano_0002 -> aguitar -> eguitar_0002 -> flute
067: aguitar -> eguitar_0002 -> piano -> hvoice_0002 -> dbass
068: piano -> cello_0002 -> flute -> epiano_0002 -> cello
069: flute -> cello_0002 -> dbass -> epiano_0002 -> violin
070: dbass -> cello_0002 -> cello -> eguitar_0002 -> aguitar
071: cello -> cello_0002 -> aguitar -> hvoice_0002 -> flute
072: violin -> hvoice_0002 -> piano -> cello_0002 -> dbass
073: aguitar -> eguitar_0002 -> flute -> cello_0002 -> cello
074: piano -> epiano_0002 -> dbass -> eguitar_0002 -> violin
075: flute -> epiano_0002 -> cello -> hvoice_0002 -> aguitar
076: dbass -> hvoice_0002 -> violin -> cello_0002 -> piano
077: cello -> cello_0002 -> piano -> epiano_0002 -> dbass
078: violin -> fmsynth -> flute -> cello_0002 -> cello
079: aguitar -> eguitar_0002 -> dbass -> hvoice_0002 -> violin
080: piano -> eguitar_0002 -> cello -> cello_0002 -> aguitar
081: granular -> overtone_0002 -> hvoice -> hvoice_0002 -> theremin
082: hvoice -> hvoice_0002 -> cello -> cello_0002 -> birds
083: cello -> overtone_0002 -> theremin -> granular_0002 -> sinharm
084: theremin -> overtone_0002 -> birds -> granular_0002 -> granular
085: birds -> granular_0002 -> sinharm -> hvoice_0002 -> hvoice
086: sinharm -> granular_0002 -> granular -> cello_0002 -> cello
087: granular -> granular_0002 -> cello -> overtone_0002 -> birds
088: hvoice -> fmsynth -> theremin -> granular_0002 -> sinharm
089: cello -> cello_0002 -> birds -> granular_0002 -> granular
090: theremin -> hvoice_0002 -> sinharm -> cello_0002 -> hvoice
091: birds -> hvoice_0002 -> granular -> cello_0002 -> cello
092: sinharm -> fmsynth -> hvoice -> granular_0002 -> theremin
093: granular -> hvoice -> theremin -> hvoice_0002 -> sinharm
094: hvoice -> hvoice_0002 -> birds -> granular_0002 -> granular
095: cello -> cello_0002 -> sinharm -> hvoice_0002 -> hvoice
096: theremin -> cello_0002 -> granular -> overtone_0002 -> cello
097: distorted -> bitreduced_0002 -> pluckalgo -> eguitar_0002 -> bitreduced
098: pluckalgo -> bitreduced_0002 -> eguitar -> fmsynth_0002 -> oscchip
099: eguitar -> eguitar_0002 -> oscchip -> granular_0002 -> vgame
100: bitreduced -> bitreduced_0002 -> oscchip -> eguitar_0002 -> distorted
101: oscchip -> bitreduced_0002 -> vgame -> eguitar_0002 -> pluckalgo
102: vgame -> eguitar_0002 -> distorted -> fmsynth_0002 -> eguitar
103: distorted -> granular_0002 -> eguitar -> bitreduced_0002 -> oscchip
104: pluckalgo -> bitreduced_0002 -> bitreduced -> eguitar_0002 -> vgame
105: eguitar -> eguitar_0002 -> vgame -> fmsynth_0002 -> distorted
106: bitreduced -> fmsynth_0002 -> vgame -> granular_0002 -> pluckalgo
107: oscchip -> fmsynth_0002 -> distorted -> eguitar_0002 -> eguitar
108: vgame -> granular_0002 -> pluckalgo -> bitreduced_0002 -> bitreduced
109: distorted -> fmsynth_0002 -> bitreduced -> eguitar_0002 -> vgame
110: pluckalgo -> fmsynth_0002 -> oscchip -> granular_0002 -> distorted
111: eguitar -> bitreduced_0002 -> distorted -> granular_0002 -> pluckalgo
112: bitreduced -> granular_0002 -> distorted -> eguitar_0002 -> eguitar
113: birds -> granular_0002 -> raw -> bitreduced_0002 -> vgame
114: raw -> bitreduced_0002 -> granular -> fmsynth_0002 -> fmsynth
115: granular -> granular_0002 -> vgame -> hvoice_0002 -> oboe
116: vgame -> granular_0002 -> fmsynth -> bitreduced_0002 -> birds
117: fmsynth -> fmsynth_0002 -> oboe -> bitreduced_0002 -> raw
118: oboe -> bitreduced_0002 -> birds -> granular_0002 -> granular
119: birds -> overtone_0002 -> vgame -> fmsynth_0002 -> fmsynth
120: raw -> hvoice_0002 -> vgame -> granular_0002 -> oboe
121: granular -> hvoice_0002 -> fmsynth -> bitreduced_0002 -> birds
122: vgame -> bitreduced_0002 -> oboe -> overtone_0002 -> raw
123: fmsynth -> fmsynth_0002 -> birds -> granular_0002 -> granular
124: oboe -> hvoice_0002 -> raw -> granular_0002 -> vgame
125: birds -> hvoice -> fmsynth -> bitreduced_0002 -> oboe
126: raw -> cello -> fmsynth -> overtone_0002 -> birds
127: granular -> granular_0002 -> oboe -> hvoice_0002 -> raw
128: vgame -> granular_0002 -> birds -> bitreduced_0002 -> granular
