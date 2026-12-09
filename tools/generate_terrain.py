from pathlib import Path
import numpy as np
fix={'distorted':[193,233,253]+[255]*27+[253,238,215,84,23,3]+[0]*25+[5,21,44], 'bitreduced':[161,212,254,252,212,159,111,70,38,25,25,49,86,102,102,85,75,51,52,76,76,64,51,26,26,26,26,41,83,121,153,153,153,153,174,178,187,186,178,144,102,76,83,115,128,117,97,99,123,152,153,130,153,177,178,164,145,128,153,153,153,129,128,128], 'theremin':[132,140,148,156,163,169,175,181,187,193,198,203,208,212,217,220,224,227,230,232,232,232,231,229,226,222,215,208,200,190,179,167,154,140,126,111,97,82,68,55,42,32,22,14,8,3,1,0,0,3,6,12,18,26,34,43,53,64,74,84,94,104,113,123]}
sources={}
for l in Path('tools/akwf_sources.txt').read_text().splitlines():
 n,h=l.split(); a=np.array(fix[n] if n in fix else list(bytes.fromhex(h)),dtype=float);assert len(a)==64,(n,len(a)); a-=a.mean(); # align fundamental phase for morphing; preserve spectral shape
 z=np.fft.rfft(a); shift=round((np.angle(z[1])+np.pi/2)*64/(2*np.pi));a=np.roll(a,-shift);a=np.rint(a/max(abs(a))*120).astype(int);sources[n]=a
names=list(sources); groups=[('ANALOG',['oscchip','theremin','ebass','dbass','eorgan','sinharm']),('SPECTRAL',['overtone','sinharm','fmsynth','eorgan','raw','epiano']),('VOCAL',['hvoice','altosax','clarinett','oboe','flute','theremin']),('METALLIC',['fmsynth','clavinet','epiano','overtone','eguitar','bitreduced']),('ORGANIC',['cello','violin','aguitar','piano','flute','dbass']),('AMBIENT',['granular','hvoice','cello','theremin','birds','sinharm']),('INDUSTRIAL',['distorted','pluckalgo','eguitar','bitreduced','oscchip','vgame']),('EXPERIMENT',['birds','raw','granular','vgame','fmsynth','oboe'])]
rows=[]; labels=[]; doc=[]; used=set()
for g,(label,ns) in enumerate(groups):
 for i in range(12 if g==0 else 16):
  a=i%6;b=(a+1+i//6)%6
  for off in range(6):
   b=(a+1+i//6+off)%6
   if a!=b and (ns[a],ns[b]) not in used:break
  else:raise ValueError((label,i))
  used.add((ns[a],ns[b]));c=(a+3+i//6)%6
  while c==a or c==b:c=(c+1)%6
  rows.append([names.index(ns[x]) for x in (a,b,c)]);labels.append(label);doc.append(f'{len(rows)+4:03d} | {label} | '+ ' -> '.join(ns[x] for x in (a,b,c)))
assert len(rows)==124 and len(set(map(tuple,rows)))==124
h='/* AKWF CC0 source cycles; 64-sample signed 8-bit, DC removed and phase aligned. */\n#define WT_BANKS 128\nstatic const int8_t akwf_cycles[27][64]={\n'+',\n'.join('{'+','.join(map(str,a))+'}' for a in sources.values())+'\n};\nstatic const uint8_t wt_morph[124][3]={\n'+',\n'.join('{'+','.join(map(str,r))+'}' for r in rows)+'\n};\nstatic const char *const wt_groups[]={"ANALOG","SPECTRAL","VOCAL","METALLIC","ORGANIC","AMBIENT","INDUSTRIAL","EXPERIMENT"};\nstatic const char *wt_group(int b){return b<4?"LEGACY":wt_groups[b/16];}\n'
Path('src/terrain_akwf.h').write_text(h)
