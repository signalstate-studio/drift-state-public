/* DRIFT STATE 1.0 RC30 — GPL-3.0-only, based on FOMA. */
#include "fm1.h"

#define VOICES 4
/* Full 16-bit phase lookup: same values as the original sine, with no
 * quadrant folding, variable shift or packed-word extraction in the DSP. */
static int16_t sine_full[65536] POOL;
static void init_sine_pairs(void){for(unsigned k=0;k<65536u;k++)sine_full[k]=(int16_t)sine(k<<16);}
static inline __attribute__((always_inline)) int32_t ds_sine(uint32_t p){return sine_full[p>>16];}
#if defined(__wasm__)
__attribute__((export_name("web_ds_sine_errors"))) unsigned web_ds_sine_errors(void){unsigned n=0;for(unsigned i=0;i<65536;i++)if(ds_sine(i<<16)!=sine(i<<16))n++;return n;}
#endif
#define sine ds_sine

static struct {
  volatile uint32_t inc; /* phase step per frame; 0 = free */
  volatile int32_t gate; /* target level, Q15: 0 = released */
  int32_t amp;           /* the level now: glides to gate, no clicks */
  uint32_t phase, phase2, phase3, subphase, wt_offset[2];
  int32_t feedback[2], source_lp[2], cross_prev[2];
  int32_t filtered, amp_q, filter2, filter3, filter4, mod_env; uint8_t mod_stage; int32_t mod_env_b; uint8_t mod_stage_b; uint32_t noise[2]; int32_t noise_lp[2];
  uint8_t stage;
  int32_t filter_env,pitch_env; uint8_t filter_stage;
  uint8_t note, generated, velocity, sustained;
  int32_t op_env[6]; uint8_t op_stage[6]; int32_t dust_i[4],dust_q[4]; int32_t dust_tone;
  int fusion_sample; unsigned fusion_parity;
  uint32_t age; int32_t last_sample, steal_tail; unsigned steal_left;
} voice[VOICES];
static uint32_t voice_serial;
static volatile int fusion_economy=0; /* optional 22.05kHz source rendering */
#if defined(__wasm__)
__attribute__((export_name("web_ds_fusion_eco"))) int web_ds_fusion_eco(void){return fusion_economy;}
#endif
static volatile unsigned diag_steals;
#define STEAL_FADE 128u
#if defined(__wasm__)
__attribute__((export_name("web_ds_voice_note"))) int web_ds_voice_note(unsigned i){return i<VOICES&&voice[i].gate?voice[i].note:-1;}
__attribute__((export_name("web_ds_voice_steals"))) unsigned web_ds_voice_steals(void){return diag_steals;}
#endif

static struct {
  int8_t octave;
  uint8_t wave;
} saved = {0, 0};

enum { ENGINE_FM, ENGINE_VA, ENGINE_FUSION, ENGINE_TABLE, ENGINE_FOLD, ENGINE_NOISE, ENGINE_COUNT };
static volatile int engine=ENGINE_FM, fm_ratio=2, fm_index=44, tone=90, drift=12;
static volatile int va_shape=0, detune=12, blend=64;
static volatile int source[2]={0,1}, detune_a=0, ratio_b=2,index_b=44, detune_b=12, mix_mod=0;
static volatile int source_tone[2]={127,127},source_drift[2]={0,0};
static volatile int algorithm_b=0,feedback_b=0,harmonic_b=0,carrier_mix_b=64;
static volatile int op_ratio_b[6],op_level_b[6],op_wave_b[6];
static uint8_t op_adsr[6][4]; /* A,D,127-S,R: all zero = legacy bypass */
static volatile int ring_amount=0, delay_sync=0, delay_bpm=120;
static volatile int deep[24];
static volatile int dust_detail[12];
static volatile int fold_detail[12];
static volatile int pulse_detail[8]; /* fine cents magnitude encoded signed, color LFO depths, balance */
static int deep_page=0;
static volatile int matrix[4][3]; /* source, destination, signed depth */
static int matrix_slot=0;
static const char *const mxsrc[]={"OFF","LFO 1","LFO 2","VEL","AMP ENV","MOD ENV","MACRO","PRESSURE","RANDOM"};
static const char *const mxdst[]={"CUTOFF","FM INDEX","TABLE","MIX","DRIVE","FOLD","PITCH","RESO"};
static void matrix_reset(void){for(int i=0;i<4;i++)for(int j=0;j<3;j++)matrix[i][j]=0;matrix_slot=0;}
static void deep_reset(void){for(int j=0;j<12;j++)dust_detail[j]=0;for(int j=0;j<12;j++)fold_detail[j]=0;for(int j=0;j<8;j++)pulse_detail[j]=0;for(int i=0;i<24;i++)deep[i]=0;deep_page=0;matrix_reset();}
static volatile int terrain_detail[8];
static volatile int spectral[2][4];
static volatile int cross[4]; /* A>B phase, B>A phase, cross AM, damping */
static volatile int fm_detail[6][3]; /* phase, harmonic blend, drive */
static int fusion_page=0, fm_page=0, op_selected=0, terrain_page=0;
/* independent motion controls for each wavetable source; zero preserves legacy PCM */
static volatile int wt_warp[2],wt_unison[2],wt_scan[2],wt_rate[2]={32,32},wt_random[2],wt_sync[2],wt_tilt[2];
static volatile int wt_position[2]={45,45};
static uint32_t wt_phase[2],wt_rng[2]={12345,67890};
static int wt_hold[2],wt_smooth[2];
static void wt_reset(void){for(int k=0;k<8;k++)terrain_detail[k]=0;for(int k=0;k<4;k++)cross[k]=0;for(int j=0;j<6;j++)for(int k=0;k<3;k++)fm_detail[j][k]=0;terrain_page=0;for(int b=0;b<2;b++){for(int k=0;k<4;k++)spectral[b][k]=0;wt_warp[b]=wt_unison[b]=wt_scan[b]=wt_random[b]=wt_sync[b]=wt_tilt[b]=0;wt_rate[b]=32;}}

static volatile int algorithm=0, feedback=12;
static volatile int mod_attack=8,mod_decay=40,mod_sustain=100,mod_release=35;
static volatile int mod_b[4]={8,40,100,35};
static volatile int harmonic=0, carrier_mix=64, resonance=0, drive=0, filter_type=0;
static volatile int table_bank[2]={0,0}, table_pos[2]={45,45}, fold_amount[2]={40,40}, fold_bias[2]={64,64}, noise_type[2]={0,0}, noise_color[2]={64,64};
static volatile int pwm=64,sub=0;
/* Per-voice articulation, zero depth preserves existing patches. */
static volatile int filter_amt=0,filter_att=0,filter_dec=32,filter_sus=0,filter_rel=30,pitch_amt=0,pitch_dec=18;
static int env_page=0;
static void articulation_reset(void){filter_amt=pitch_amt=0;filter_att=filter_sus=0;filter_dec=32;filter_rel=30;pitch_dec=18;}
static volatile int op_wave[6];
#define ALG_COUNT 8
#define SRC_COUNT 7
#define PATCH_COUNT 224
static volatile int op_ratio[6]={1,2,1,3,2,1},op_level[6]={100,90,80,85,75,100};
static const char *const algorithms[]={"CASCADE","PARALLEL","PYRAMID","CLUSTER","TWIN STACK","FAN","ADDITIVE","SPLIT"};
static volatile int16_t scope[128]; static volatile unsigned scope_pos;
static const char *const source_names[]={"FM","TRI","SAW","PULSE","TABLE","FOLD","NOISE"};
static volatile int attack=18, decay=35, sustain=85, release=35;
static volatile int lfo_rate=18, lfo_amount=0, lfo_wave=0, lfo_dest=0;
static volatile int lfo2[4]={18,0,0,0};
static int lfo_page=0;
static volatile uint32_t lfo_phase2;
static volatile int32_t lfo_value2;
static volatile uint32_t lfo_phase;
static volatile int32_t lfo_value;
static int preset=0;
/* Conservative factory gain trim, calibrated on a single reference note; Q6. */
static const uint8_t factory_gain[120]={64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,255,140,64,110,255,64,138,252,64,64,147,255,64,185,112,64,187,186,64,64,64,64,64,64,64,64,64,64,64,64,130,64,205,255,64,255,169,64,64,64,64,64,64,64,64};
static volatile int patch_gain=64;
static const char *const engines[]={"ORBIT","PULSE","FUSION","TERRAIN","FOLD","DUST"};
static const char *const shapes[]={"TRI","SAW","PULSE","SINE","OCTAVE","PHASE","HARM","SYNC","RECT"};
static const char *const patches[]={"PURE ORBIT","LOST SIGNAL","VHS MEMORY","SILICON RAIN","COLD TERRAIN","SUB ORBIT","GHOST TAPE","DISTANT SUN","NIGHT TRANSIT","BROKEN SAT","GLASS KEYS","METAL PLUCK","HARMONIC PAD","TABLE SWELL","FOLD BASS","DUST CLOUD","HYBRID SKY","DIGITAL BELL"};
/* Values: engine, ratio, index, shape, detune, mix, tone, drift, A,D,S,R,LFO rate,amount */
static const uint8_t patch[18][14]={
 {0,2,0,0,12,64,110,0,8,35,100,35,18,0},
 {0,3,68,0,8,64,85,18,10,50,72,48,20,12},
 {2,2,35,0,14,76,62,43,20,45,95,54,10,16},
 {0,5,80,0,0,64,100,6,0,48,14,42,18,0},
 {2,1,18,1,16,92,42,14,96,60,90,95,8,20},
 {1,1,0,1,8,64,48,2,3,25,100,15,12,0},
 {2,3,60,2,25,70,42,65,35,70,75,78,8,25},
 {1,1,0,0,22,64,88,18,88,45,100,85,13,12},
 {1,1,0,2,12,64,70,8,0,40,38,23,30,8},
 {2,7,103,2,35,40,77,52,15,75,60,70,30,35},
 {0,3,95,0,0,64,115,3,1,55,55,60,15,0},
 {0,5,110,0,0,64,120,0,0,45,20,20,12,0},
 {0,2,54,0,0,64,85,18,80,70,100,95,8,10},
 {3,2,0,0,9,64,105,6,75,50,100,90,8,45},
 {4,1,0,0,0,64,105,2,2,35,100,20,15,0},
 {5,1,0,0,0,64,70,10,75,60,100,100,10,0},
 {2,2,60,0,18,85,105,12,60,70,100,90,8,20},
 {0,7,85,0,0,64,127,0,0,70,45,85,12,0}};
#include "library.h"
#include "genre.h"
static void genre_effects(int group);
static void genre_refine(int id);
static void library_revoice(int id);
static void deep_factory(int id);
static const char *const deep_names[]={"ORBIT GLASS","ORBIT STEEL","ORBIT CHOIR","ORBIT PULSE","PULSE VELVET","PULSE STACK","PULSE SYNC","PULSE DRIFT","FUSION TIDES","FUSION STATIC","FUSION GLASS","FUSION RELAY","TERRAIN HALO","TERRAIN PRISM","TERRAIN DUSK","TERRAIN FRACTURE","FOLD SILK","FOLD ACID","FOLD STEEL","FOLD DRONE","DUST RAIN","DUST BELLS","DUST ASH","DUST HALO"};
static const char *patch_name(int p){return p>=200?deep_names[p-200]:p>=120?genre_names[p-120]:p<18?patches[p]:library_names[p-18];}
static void load_patch_raw(int p){
 if(p>=200){static const uint8_t bases[6][4]={{123,131,141,175},{125,128,129,176},{124,135,138,169},{120,121,130,137},{127,133,147,165},{122,126,134,158}};int id=p-200;load_patch_raw(bases[id/4][id%4]);preset=p;deep_factory(id);return;}
 if(p>=120){
  int id=p-120,g=id/8,k=id%8; const int16_t *q=genre_recipe[id];
  load_patch_raw(0);preset=p;engine=q[0];patch_gain=96;
  attack=q[3];decay=q[4];sustain=q[5];release=q[6];tone=q[7];resonance=q[8];drive=q[9];pitch_amt=q[10];pitch_dec=g==1||g==6?9:18;filter_amt=q[11];filter_dec=g==3?27:g==2?42:25;filter_sus=g==3?12:5;filter_rel=release/2;
  lfo_rate=(g==0||g>=8)?6+k:18+k*3;lfo_amount=(g==0||g>=8)?18+k*5:g==5?35+k*4:0;
  if(engine==ENGINE_VA){va_shape=q[1];pwm=q[2];detune=(g==0||g==7||g==9)?38+k*7:0;sub=(g==1||g==3||g==6)?48:0;lfo_dest=1;}
  if(engine==ENGINE_FM){algorithm=q[1];fm_index=q[2];fm_ratio=1+k%4;feedback=g==4?45:12;for(int j=0;j<6;j++){op_ratio[j]=j==5?1:1+(j+k)% (g==4?7:4);op_level[j]=j==5?127:75+j*7;op_adsr[j][0]=attack/2;op_adsr[j][1]=decay;op_adsr[j][2]=j==5?0:127-sustain;op_adsr[j][3]=release;}mod_sustain=sustain;}
  if(engine==ENGINE_TABLE){table_bank[0]=q[1];table_pos[0]=q[2];wt_warp[0]=g==4?65:g==5?35:0;wt_unison[0]=(g==0||g>=7)?46:0;wt_scan[0]=(g==0||g>=8)?65:g==5?40:0;wt_rate[0]=8+k*3;wt_random[0]=g==5?70:0;lfo_dest=3;}
  if(engine==ENGINE_FOLD){fold_amount[0]=q[1];fold_bias[0]=q[2];lfo_dest=1;}
  if(engine==ENGINE_NOISE){noise_type[0]=q[1];noise_color[0]=q[2];patch_gain=144;}
  if(engine==ENGINE_FUSION){source[0]=q[1];source[1]=q[1]==4?0:q[1]==0?4:q[1]==5?6:3;blend=q[2];fm_index=40+k*7;index_b=58+k*5;table_bank[0]=80+k;table_bank[1]=112+k;table_pos[0]=40+k*8;table_pos[1]=92;fold_amount[0]=80;noise_type[1]=5;noise_color[1]=75;detune_b=g>=7?24:0;ring_amount=g==4||g==5?45:0;wt_scan[0]=wt_scan[1]=g>=8||g==0?55:0;}
  if(g==4&&engine==ENGINE_NOISE)filter_type=1;
  genre_effects(g);genre_refine(id);return;
 }
 if(preset>=120)genre_effects(-1);
 int full=p; wt_reset(); articulation_reset(); deep_reset(); ring_amount=0; for(int j=0;j<6;j++)for(int k=0;k<4;k++)op_adsr[j][k]=0; if(p>=18)p=0;
 const uint8_t *v=full<18?patch[p]:library_patch[full-18]; preset=full; patch_gain=full>=100?96:factory_gain[full]; engine=v[0];fm_ratio=v[1];fm_index=v[2];va_shape=v[3];detune=v[4];blend=v[5];tone=v[6];drift=v[7];attack=v[8];decay=v[9];sustain=v[10];release=v[11];lfo_rate=v[12];lfo_amount=v[13];lfo_wave=0;lfo_dest=0;source[0]=0;source[1]=1+va_shape;ratio_b=fm_ratio;index_b=fm_index;detune_b=detune;detune_a=0;mix_mod=0;fusion_page=0;fm_page=0;algorithm=p%ALG_COUNT;feedback=p?((p*8)%65):0;mod_attack=p==12?90:4;mod_decay=40+p*3;mod_sustain=p==10||p==11||p==17?0:100;mod_release=release;mod_b[0]=mod_attack;mod_b[1]=mod_decay;mod_b[2]=mod_sustain;mod_b[3]=mod_release;lfo2[0]=18;lfo2[1]=0;lfo2[2]=0;lfo2[3]=0;lfo_page=0;harmonic=p==12?40:0;carrier_mix=64;resonance=0;drive=0;filter_type=0;pwm=64;sub=p==5?60:0;for(int j=0;j<2;j++){table_bank[j]=p%4;table_pos[j]=45;fold_amount[j]=p==14?85:40;fold_bias[j]=64;noise_type[j]=p%3;noise_color[j]=64;}if(p==13){lfo_dest=3;}if(p==16){source[1]=4;mix_mod=35;}for(int j=0;j<6;j++){op_ratio[j]=j==0||j==2||j==5?1:j==1||j==4?2:3;op_level[j]=100;op_wave[j]=0;op_ratio_b[j]=op_ratio[j];op_level_b[j]=op_level[j];op_wave_b[j]=0;}algorithm_b=algorithm;feedback_b=feedback;harmonic_b=harmonic;carrier_mix_b=carrier_mix;for(int j=0;j<2;j++){source_tone[j]=127;source_drift[j]=0;}
 if(full>=18){const uint8_t *x=library_extra[full-18];algorithm=x[0];feedback=x[1];harmonic=x[2];carrier_mix=x[3];resonance=x[4];drive=x[5];filter_type=x[6];pwm=x[7];sub=x[8];table_bank[0]=x[9];table_pos[0]=x[10];fold_amount[0]=x[11];fold_bias[0]=x[12];noise_type[0]=x[13];noise_color[0]=x[14];source[0]=x[15];source[1]=x[16];mix_mod=x[17];mod_attack=x[18];mod_decay=x[19];mod_sustain=x[20];mod_release=x[21];lfo_dest=x[22];
 algorithm_b=(algorithm+3)%ALG_COUNT;feedback_b=feedback/2;harmonic_b=harmonic/2;carrier_mix_b=127-carrier_mix;ratio_b=1+(fm_ratio%3);index_b=fm_index/2;table_bank[1]=(table_bank[0]+1)%4;table_pos[1]=127-table_pos[0];fold_amount[1]=fold_amount[0]/2;noise_type[1]=(noise_type[0]+1)%3;noise_color[1]=noise_color[0];for(int j=0;j<6;j++){op_level[j]=85+(j*13+full*3)%43;op_ratio[j]=j==5?1:1+(j+full)%3;op_level_b[j]=85+((5-j)*13+full*3)%43;op_ratio_b[j]=j==5?1:1+(j+full+1)%3;op_wave[j]=(harmonic>32&&j%3==0)?1:0;op_wave_b[j]=op_wave[j];}for(int j=0;j<4;j++)mod_b[j]=j==0?mod_attack/2:j==1?mod_decay:j==2?mod_sustain:mod_release;}
 if(full>=18){
  int f=patch_family[full], k=full-18, variant=k%4;
  if(f==8){static const uint8_t artist_style[20]={0,1,0,5,7,0,3,7,2,2,4,3,5,7,1,2,6,6,1,7};f=artist_style[full-100];}
  /* Family-specific articulation; each engine has independent spectral recipes. */
  static const uint8_t profile[8][7]={{78,85,110,110,91,9,38},{0,30,95,12,79,15,0},{0,66,35,48,111,12,8},{2,45,94,25,118,28,18},{0,24,0,8,121,42,0},{12,70,80,65,68,8,23},{4,42,68,44,114,42,47},{105,90,120,125,94,5,48}};
  const uint8_t *q=profile[f];attack=q[0];decay=q[1];sustain=q[2];release=q[3];tone=q[4];lfo_rate=q[5];lfo_amount=q[6];
  /* Small intentional changes in envelope and contour within each family. */
  decay=decay+variant*6; if(decay>127)decay=127;
  if(f==0||f==7){attack=attack-variant*12; release=release-variant*5;}
  if(f==4){decay=23+variant*14;release=10+variant*4;}
  if(f==1){sustain=variant==3?24:110;decay=16+variant*12;}
  lfo_wave=(f==6)?variant%3:0; filter_type=0; resonance=0;drive=0;drift=f==5?30+variant*17:f==6?variant*9:variant*3;
  if(engine==ENGINE_FM){
   static const uint8_t ratios[4][6]={{1,1,2,1,3,1},{1,2,3,4,5,1},{2,1,5,2,7,1},{1,3,2,1,4,1}};
   algorithm=(int[]){1,4,0,7}[variant]; fm_ratio=(f==4?3+variant:1+variant);fm_index=(int[]){15,45,76,108}[variant];feedback=variant*14;harmonic=variant==3?22:0;carrier_mix=variant==1?40:76;
   for(int j=0;j<6;j++){op_ratio[j]=ratios[variant][j];op_level[j]=(j==5?127:65+(j*17+variant*13)%57);op_wave[j]=(variant==3&&j%2==0)?3:0;op_adsr[j][0]=(f==0||f==7)?(uint8_t)(12+j*11):0;op_adsr[j][1]=(uint8_t)(25+j*5);op_adsr[j][2]=(uint8_t)((f==2||f==4)?(j==5?75:112):j==5?0:24+j*9);op_adsr[j][3]=(uint8_t)release;}
   mod_attack=f==0?55:0;mod_decay=f==4?20:65;mod_sustain=f==2||f==4?8:85;lfo_dest=0;
  }else if(engine==ENGINE_VA){
   va_shape=variant==0?0:variant==1?1:2;pwm=variant==2?30:variant==3?96:64;sub=f==1?55+variant*18:variant*7;detune=f==1?variant*2:8+variant*23;tone=f==1?42+variant*16:tone;resonance=variant==3?70:variant*8;drive=f==1?variant*22:0;lfo_dest=1;
  }else if(engine==ENGINE_TABLE){
   table_bank[0]=4+(f*16+variant*3)%124;table_pos[0]=(int[]){35,85,107,122}[variant];lfo_dest=3;lfo_amount=f==1?8:35+variant*20;lfo_rate=f==7?4:8+variant*7;filter_type=variant==3&&f==6?1:0;
  }else if(engine==ENGINE_FOLD){
   fold_amount[0]=(int[]){8,36,72,115}[variant];fold_bias[0]=(int[]){64,42,85,110}[variant];drive=variant*13;resonance=variant*10;lfo_dest=1;lfo_amount=f==1?0:12+variant*10;sub=0;
  }else if(engine==ENGINE_NOISE){
   noise_type[0]=variant;noise_color[0]=(int[]){105,36,12,90}[variant];filter_type=0;patch_gain=variant==2||variant==3?192:128;lfo_dest=1;
  }else if(engine==ENGINE_FUSION){
   static const uint8_t pairs[4][2]={{0,4},{2,3},{4,5},{0,6}};
   source[0]=pairs[variant][0];source[1]=pairs[variant][1];if(f==1&&variant==3)source[1]=1;blend=variant==3?38:64;ring_amount=variant==2?70:variant==3?25:0;fm_ratio=1+variant;fm_index=24+variant*16;ratio_b=2;index_b=36;algorithm=1;algorithm_b=4;table_bank[0]=4+(f*16+variant*3)%124;table_bank[1]=4+(f*16+variant*3+37)%124;table_pos[0]=37+variant*20;table_pos[1]=90;fold_amount[1]=42+variant*12;noise_type[1]=3;noise_color[1]=95;detune_b=variant*12;source_tone[0]=127;source_tone[1]=95;source_drift[1]=variant*8;mix_mod=f==1?0:30+variant*10;lfo_dest=2;
  }
  /* Preserve differences within each spectral recipe instead of collapsing variants. */
  tone+=((int)v[6]-90)/2; if(tone<12)tone=12;if(tone>127)tone=127;
  if(engine==ENGINE_FM){fm_index+=((int)v[2]-55)/3;if(fm_index<0)fm_index=0;if(fm_index>127)fm_index=127;}
  if(engine==ENGINE_VA){if(f==1&&variant==0)va_shape=3;else if(f==2)va_shape=4;else if(f==6||(variant==3&&f==3))va_shape=5;if(va_shape>=2&&f!=1)lfo_dest=3;detune+=v[4]%7;if(detune>127)detune=127;}
  if(engine==ENGINE_TABLE){table_pos[0]=(table_pos[0]+v[2]/5)%128;}
  if(engine==ENGINE_FOLD){fold_amount[0]+=v[2]%11;if(fold_amount[0]>127)fold_amount[0]=127;}
  if(engine==ENGINE_NOISE){noise_color[0]+=v[2]%11;if(noise_color[0]>127)noise_color[0]=127;}
  if(engine==ENGINE_FUSION){index_b=20+v[2]/2;blend+=((int)v[5]-64)/3;}
  lfo_rate+=v[12]%5;
  if(f==1){filter_amt=25+variant*15;filter_dec=18+variant*8;filter_sus=variant==3?0:20;filter_rel=12;}
  if(f==4){filter_amt=18+variant*12;filter_dec=12+variant*5;filter_rel=8;pitch_amt=(engine==ENGINE_NOISE&&noise_type[0]!=3)?0:12+variant*8;pitch_dec=5+variant*4;}
  if(f==2&&variant==3){filter_amt=30;filter_dec=30;filter_sus=5;}

 }

}
/* Factory-only gain adjustments; saved user patches remain unchanged. */
static void load_patch(int p){
 load_patch_raw(p);
 if(p<120)genre_effects(-1);
 if(p>=18&&p<100)library_revoice(p-18);
 /* RC31 artist contours: factory load only; no new oscillator/FX paths. */
 if(p>=100&&p<120){
  static const uint8_t artist[20][7]={
   {95,65,112,118,63,8,12},
   {1,32,105,14,54,9,0},
   {68,95,98,105,91,5,20},
   {9,65,78,75,58,8,13},
   {115,88,120,125,48,4,24},
   {76,60,110,110,104,6,16},
   {2,43,92,28,92,12,8},
   {110,90,116,124,71,5,22},
   {0,38,12,45,103,10,0},
   {3,74,32,72,86,7,5},
   {0,24,0,20,90,12,0},
   {5,47,85,42,76,11,12},
   {18,58,72,63,62,7,15},
   {120,80,110,125,55,4,18},
   {0,23,110,9,48,8,0},
   {1,49,15,54,112,9,0},
   {0,44,55,29,79,16,19},
   {28,72,92,87,68,6,27},
   {2,48,86,21,59,9,0},
   {100,92,118,127,82,3,14},
  };
  const uint8_t *a=artist[p-100];
  attack=a[0];decay=a[1];sustain=a[2];release=a[3];tone=a[4];lfo_rate=a[5];
  /* Never raise modulation over the RC30 recipe. */
  if(lfo_amount>a[6])lfo_amount=a[6];
  if(engine==ENGINE_FM){mod_attack=attack/4;mod_decay=decay;mod_release=release;if(p==109||p==115)mod_sustain=8;}
 }
 switch(p){case 3:case 45:case 72:case 92:case 136:case 138:case 162:case 167:case 170:
  patch_gain=patch_gain>127?255:patch_gain*2;break;default:break;}
}
static int limit(int x,int a,int b){return x<a?a:x>b?b:x;}
/* Keep signed PCM saturation separate from preceding division: PI32v2
 * otherwise folds the comparison into a literal in the forbidden ROM range. */
static __attribute__((noinline)) int pcm_clip(int x){return x < -32768 ? -32768 : x > 32767 ? 32767 : x;}
static int32_t extra_wave(uint32_t p,int shape,int color){
 if(shape==6)return (sine(p)*4+sine(p*3u)*color/32+sine(p*5u)*color/64)/10;
 if(shape==7)return sine((uint32_t)(((uint64_t)p*(256+color*6))>>8));
 int x=sine(p);int rect=((x<0?-x:x)-20860)*3/2;return (x*(127-color)+rect*color)/127;
}
static int32_t analog(uint32_t ph,int shape){
 if(shape>=6)return extra_wave(ph,shape,64);
 if(shape==0)return (int32_t)((ph>>31)?~ph:ph)/32768-32767;
 if(shape==1)return (int32_t)(ph>>16)-32768;
 if(shape==3)return sine(ph);
 if(shape==4)return (sine(ph)+sine(ph*2u))/2;
 if(shape==5)return sine(ph+(uint32_t)sine(ph)*8192u);
 return (ph>>31)?-22000:22000;
}
/* Band-limited approximation using a short polynomial correction at discontinuities. */
static int32_t blep(uint32_t ph,uint32_t step){
 if(!step)return 0;
 uint32_t width=step>>16;if(!width)return 0;
 if(ph<step){int x=(int)((ph>>16)*32768u/width);x=limit(x,0,32768);int z=32768-x;return -(z*z>>15);}
 if(ph>0xffffffffu-step){int x=(int)(((0xffffffffu-ph)>>16)*32768u/width);x=limit(x,0,32768);int z=32768-x;return z*z>>15;}return 0;
}
static int32_t analog_clean(uint32_t ph,uint32_t step,int shape){
 int32_t v=analog(ph,shape);
 if(shape==1)v-=blep(ph,step);
 if(shape==2)v+=(blep(ph,step)-blep(ph+0x80000000u,step))*22000/32768;
 return pcm_clip(v);
}
/* Correct the discontinuity at the master reset in the PULSE sync waveform. */
static int32_t sync_clean(uint32_t p,uint32_t step,int color){
 int v=extra_wave(p,7,color);int edge=extra_wave(0xffffffffu,7,color);
 return pcm_clip(v-(edge/2)*blep(p,step)/32768);
}
/* 6 phase-modulation operators, Q15 amplitude and unsigned wrapping phase.
 * Maximum per-edge deviation ~ 8 radians; cascades deliberately use full range. */
static uint32_t pm(int32_t sample,int idx){return (uint32_t)sample*(uint32_t)idx*1312u;}
static int32_t operator_sample(uint32_t ph,int n,uint32_t modulation,int side,const int32_t *env){
 int h=side?harmonic_b:harmonic;
 uint32_t p=ph+modulation;if(!side)p+=(uint32_t)fm_detail[n][0]<<25;int level=side?op_level_b[n]:op_level[n];if(!level)return 0;int x=sine(p), w=side?op_wave_b[n]:op_wave[n];
 if(w==1)x=analog(p,0);else if(w==2)x=sine(p*2u);else if(w==3)x=(x+sine(p*3u))/2;
 if(w==4)x=(sine(p)+sine(p*5u))/2;else if(w==5)x=(sine(p)+sine(p*2u)+sine(p*3u))/3;else if(w==6)x=(x<0?-x:x)*2-32767;else if(w==7)x=sine(p+(uint32_t)sine(p)*16384u);
 if(h)x=(x*(127-h)+sine(p*2u)*h)/127;
 if(!side){int a=fm_detail[n][1],d=fm_detail[n][2];if(a)x=(x*(127-a)+sine(p*3u)*a)/127;if(d){x=x*(127+d)/127;x=pcm_clip(x);}}
 if(level!=127)x=x*level/127;return env?x*(env[n]>>8)/7620:x;
}
static int32_t fm6(uint32_t ph,int idx,int ratio,int32_t *history,int side,const int32_t *env){
 int alg=side?algorithm_b:algorithm,fb=side?feedback_b:feedback,cm=side?carrier_mix_b:carrier_mix;
 uint32_t p[6]; for(int j=0;j<6;j++)p[j]=ph*(uint32_t)(side?op_ratio_b[j]:op_ratio[j])*(uint32_t)(j%2==0?ratio:1);
 int32_t a,b,c,d,e,f; int32_t prev=history?*history:0;
 a=operator_sample(p[0],0,pm(prev,fb),side,env);if(history)*history=a;
 if(!idx&&alg==0)return operator_sample(p[5],5,0,side,env);
 switch(alg){
 case 0: b=operator_sample(p[1],1,pm(a,idx),side,env);c=operator_sample(p[2],2,pm(b,idx),side,env);d=operator_sample(p[3],3,pm(c,idx),side,env);e=operator_sample(p[4],4,pm(d,idx),side,env);return operator_sample(p[5],5,pm(e,idx),side,env);
 case 1: b=operator_sample(p[1],1,0,side,env);c=operator_sample(p[2],2,0,side,env);d=operator_sample(p[3],3,pm(a,idx),side,env);e=operator_sample(p[4],4,pm(b,idx),side,env);f=operator_sample(p[5],5,pm(c,idx),side,env);return (d+e+f)/3;
 case 2: b=operator_sample(p[1],1,0,side,env);c=operator_sample(p[2],2,0,side,env);d=operator_sample(p[3],3,pm((a+b)/2,idx),side,env);e=operator_sample(p[4],4,pm((b+c)/2,idx),side,env);return operator_sample(p[5],5,pm((d+e)/2,idx),side,env);
 case 3: b=operator_sample(p[1],1,0,side,env);c=operator_sample(p[2],2,0,side,env);d=operator_sample(p[3],3,pm((a+b)/2,idx),side,env);e=operator_sample(p[4],4,pm(c,idx),side,env);f=operator_sample(p[5],5,0,side,env);return (d+e+f)/3;
 case 4: b=operator_sample(p[1],1,pm(a,idx),side,env);c=operator_sample(p[2],2,pm(b,idx),side,env);d=operator_sample(p[3],3,0,side,env);e=operator_sample(p[4],4,pm(d,idx),side,env);f=operator_sample(p[5],5,pm(e,idx),side,env);return (c*(127-cm)+f*cm)/127;
 case 5: b=operator_sample(p[1],1,pm(a,idx),side,env);c=operator_sample(p[2],2,pm(a,idx),side,env);d=operator_sample(p[3],3,pm(a,idx),side,env);e=operator_sample(p[4],4,pm(b,idx),side,env);f=operator_sample(p[5],5,pm((c+d)/2,idx),side,env);return (e*(127-cm)+f*cm)/127;
 case 6: b=operator_sample(p[1],1,pm(a,idx),side,env);c=operator_sample(p[2],2,pm(a,idx),side,env);d=operator_sample(p[3],3,pm(a,idx),side,env);e=operator_sample(p[4],4,pm(a,idx),side,env);f=operator_sample(p[5],5,pm(a,idx),side,env);return (b+c+d+e+f)/5;
 default: b=operator_sample(p[1],1,pm(a,idx),side,env);c=operator_sample(p[2],2,0,side,env);d=operator_sample(p[3],3,pm(c,idx),side,env);e=operator_sample(p[4],4,0,side,env);f=operator_sample(p[5],5,pm(e,idx),side,env);return ((b+d)*(127-cm)/2+f*cm)/127;
 }
}
/* Snapshot patch controls once per block. In particular, six phase
 * ratios, six level/wave/detail sets and the feedback scale are not read
 * from volatile patch state for every sample of every voice. */
typedef struct {uint32_t ratio,phase;int level,wave,harm,extra,drive,complex;} fm_op_cfg;
typedef struct {fm_op_cfg op[6];uint32_t fb_factor;int alg,cm;unsigned needed;} fm_cfg;
static void fm_prepare(fm_cfg *c,int side,int ratio){
 c->alg=side?algorithm_b:algorithm;c->cm=side?carrier_mix_b:carrier_mix;c->fb_factor=(uint32_t)(side?feedback_b:feedback)*1312u;
 int h=side?harmonic_b:harmonic;
 for(int j=0;j<6;j++){fm_op_cfg *o=&c->op[j];o->ratio=(uint32_t)(side?op_ratio_b[j]:op_ratio[j])*(uint32_t)((j&1)?1:ratio);
 o->phase=side?0u:(uint32_t)fm_detail[j][0]<<25;o->level=side?op_level_b[j]:op_level[j];o->wave=side?op_wave_b[j]:op_wave[j];o->harm=h;
 o->extra=side?0:fm_detail[j][1];o->drive=side?0:fm_detail[j][2];o->complex=o->wave||h||o->extra||o->drive;}
 /* Reverse graph reachability: a silent operator cannot pass modulation.
  * Keep operator 0 regardless of audibility to preserve its feedback state. */
 static const uint8_t parents[8][6]={
  {0,1,2,4,8,16},{0,0,0,1,2,4},{0,0,0,3,6,24},{0,0,0,3,4,0},
  {0,1,2,0,8,16},{0,1,1,1,2,12},{0,1,1,1,1,1},{0,1,0,4,0,16}};
 unsigned carriers=0;
 switch(c->alg){case 0:case 2:carriers=32;break;case 1:case 3:carriers=56;break;
 case 4:carriers=(c->cm<127?4u:0u)|(c->cm?32u:0u);break;
 case 5:carriers=(c->cm<127?16u:0u)|(c->cm?32u:0u);break;
 case 6:carriers=62;break;default:carriers=(c->cm<127?10u:0u)|(c->cm?32u:0u);break;}
 for(int j=5;j>=0;j--)if((carriers&(1u<<j))&&c->op[j].level)carriers|=parents[c->alg][j];
 c->needed=carriers|1u;
}
static __attribute__((noinline)) int fm_complex_sample(uint32_t p,const fm_op_cfg *o){
 int w=o->wave,x=sine(p);
 if(w==1)x=analog(p,0);else if(w==2)x=sine(p*2u);else if(w==3)x=(x+sine(p*3u))/2;
 if(w==4)x=(x+sine(p*5u))/2;else if(w==5)x=(x+sine(p*2u)+sine(p*3u))/3;else if(w==6)x=(x<0?-x:x)*2-32767;else if(w==7)x=sine(p+(uint32_t)x*16384u);
 if(o->harm)x=(x*(127-o->harm)+sine(p*2u)*o->harm)/127;
 if(o->extra)x=(x*(127-o->extra)+sine(p*3u)*o->extra)/127;
 if(o->drive)x=pcm_clip(x*(127+o->drive)/127);
 return x;
}
/* Exact division by 127 for bounded signed Q15 products. No 64-bit divide.
 * u/127 = u/128 + u/128^2 + ...; the estimate is at most one low
 * in the domain used here. The remainder correction preserves truncation. */
static inline __attribute__((always_inline)) int fm_div127(int x){
 unsigned u=x<0?0u-(unsigned)x:(unsigned)x;
 unsigned q=(u+(u>>7)+(u>>14)+(u>>21)+1u)>>7;
 q+=(u-q*127u>=127u);
 return x<0?-(int)q:(int)q;
}
static inline __attribute__((always_inline)) int fm_cached_op(const fm_op_cfg *o,uint32_t ph,uint32_t m,const int32_t *env,int n){
 int level=o->level;if(!level)return 0;uint32_t p=ph*o->ratio+m+o->phase;
 int x=o->complex?fm_complex_sample(p,o):sine(p);
 if(level!=127)x=fm_div127(x*level);
 if(env){int g=env[n]>>8;if(g!=7620)x=x*g/7620;}
 return x;
}
static inline __attribute__((always_inline)) int32_t fm_cached_core(uint32_t ph,int idx,int32_t *history,const fm_cfg *cfg,const int32_t *env){
 int alg=cfg->alg,cm=cfg->cm;uint32_t factor=(uint32_t)idx*1312u;
 #define FMOP(n,m) ((cfg->needed&(1u<<(n)))?fm_cached_op(&cfg->op[n],ph,m,env,n):0)
 int32_t a,b,c,d,e,f; int32_t prev=*history;
 a=FMOP(0,((uint32_t)prev*cfg->fb_factor));*history=a;
 if(!idx&&alg==0)return FMOP(5,0);
 switch(alg){
 case 0: b=FMOP(1,((uint32_t)(a)*factor));c=FMOP(2,((uint32_t)(b)*factor));d=FMOP(3,((uint32_t)(c)*factor));e=FMOP(4,((uint32_t)(d)*factor));return FMOP(5,((uint32_t)(e)*factor));
 case 1: b=FMOP(1,0);c=FMOP(2,0);d=FMOP(3,((uint32_t)(a)*factor));e=FMOP(4,((uint32_t)(b)*factor));f=FMOP(5,((uint32_t)(c)*factor));return (d+e+f)/3;
 case 2: b=FMOP(1,0);c=FMOP(2,0);d=FMOP(3,((uint32_t)((a+b)/2)*factor));e=FMOP(4,((uint32_t)((b+c)/2)*factor));return FMOP(5,((uint32_t)((d+e)/2)*factor));
 case 3: b=FMOP(1,0);c=FMOP(2,0);d=FMOP(3,((uint32_t)((a+b)/2)*factor));e=FMOP(4,((uint32_t)(c)*factor));f=FMOP(5,0);return (d+e+f)/3;
 case 4: b=FMOP(1,((uint32_t)(a)*factor));c=FMOP(2,((uint32_t)(b)*factor));d=FMOP(3,0);e=FMOP(4,((uint32_t)(d)*factor));f=FMOP(5,((uint32_t)(e)*factor));return (c*(127-cm)+f*cm)/127;
 case 5: b=FMOP(1,((uint32_t)(a)*factor));c=FMOP(2,((uint32_t)(a)*factor));d=FMOP(3,((uint32_t)(a)*factor));e=FMOP(4,((uint32_t)(b)*factor));f=FMOP(5,((uint32_t)((c+d)/2)*factor));return (e*(127-cm)+f*cm)/127;
 case 6: b=FMOP(1,((uint32_t)(a)*factor));c=FMOP(2,((uint32_t)(a)*factor));d=FMOP(3,((uint32_t)(a)*factor));e=FMOP(4,((uint32_t)(a)*factor));f=FMOP(5,((uint32_t)(a)*factor));return (b+c+d+e+f)/5;
 default: b=FMOP(1,((uint32_t)(a)*factor));c=FMOP(2,0);d=FMOP(3,((uint32_t)(c)*factor));e=FMOP(4,0);f=FMOP(5,((uint32_t)(e)*factor));return ((b+d)*(127-cm)/2+f*cm)/127;
 }

 #undef FMOP
}

/* Separate ordinary FM from per-operator envelope processing so the
 * compiler removes six envelope-pointer checks in the common path. */
static __attribute__((noinline)) int32_t fm_cached_plain(uint32_t ph,int idx,int32_t *history,const fm_cfg *cfg){return fm_cached_core(ph,idx,history,cfg,0);}
static __attribute__((noinline)) int32_t fm_cached_env(uint32_t ph,int idx,int32_t *history,const fm_cfg *cfg,const int32_t *env){return fm_cached_core(ph,idx,history,cfg,env);}

/* 4 banks of 8 single-cycle frames; generated once, linearly interpolated. */
static int16_t tables[4][8][128];
static void init_tables(void){for(int b=0;b<4;b++)for(int f=0;f<8;f++)for(int k=0;k<128;k++){
 uint32_t p=(uint32_t)k<<25;int x=sine(p), y=0;
 if(b==0)y=(sine(p)*8+sine(p*2u)*f+sine(p*3u)*f/2+sine(p*5u)*f/4)/17;
 if(b==1)y=(sine(p)*5+sine(p*3u)*f+sine(p*5u)*f/2+sine(p*7u)*f/3+sine(p*9u)*f/4)/20;
 if(b==2)y=sine(p+(uint32_t)sine(p*2u)*(uint32_t)f*4096u);
 if(b==3)y=(sine(p)*3+sine(p*4u)*f+sine(p*7u)*f+sine(p*11u)*f/2+sine(p*15u)*f/3)/22;
 tables[b][f][k]=(int16_t)((x*(7-f)+y*f)/7);
}}
static int32_t table_read(int b,int f,uint32_t p){unsigned k=p>>25, frac=(p>>17)&255;int a=tables[b][f][k],z=tables[b][f][(k+1)&127];return a+(z-a)*(int)frac/256;}
#include "terrain_akwf.h"
#include "terrain_hd.h"
static int16_t wt_hd_ram[WT_HD_SOURCES][WT_HD_STRIDE];
static void wt_hd_init(void){for(unsigned a=0;a<WT_HD_SOURCES;a++)for(unsigned k=0;k<WT_HD_STRIDE;k++)wt_hd_ram[a][k]=wt_hd_cycles[a][k];}
/* Pitch-dependent band selection: keep stored harmonics below 45% of Fs.
 * Discontinuous phase warp/sync may still introduce aliasing. */
static int wt_band(uint32_t step,int b){
 uint64_t effective=(uint64_t)step+(step>>13)*wt_unison[b];
 if(wt_sync[b])effective=(effective*(256+wt_sync[b]*6))>>8;
 if(wt_warp[b])effective=(effective*(256+wt_warp[b]*4))>>8;
 int band=0;uint32_t threshold=30198988u;
 while(band<6&&effective>threshold){band++;threshold*=2u;}
 return band;
}
static int32_t akwf_read(int a,uint32_t p,int band){
 static const uint16_t off[]={0,256,384,448,480,496,504};
 static const uint8_t bits[]={8,7,6,5,4,3,3};
 unsigned n=bits[band],k=p>>(32-n),frac=(p>>(20-n))&4095u;
 const int16_t *r=wt_hd_ram[a]+off[band];int x=r[k],y=r[(k+1)&((1u<<n)-1)];
 return x+(y-x)*(int)frac/4096;
}
static int32_t table_sample_band(uint32_t p,int b,int pos,int band){
 if(b>=4){const uint8_t *r=wt_hd_frames[limit(b,4,127)-4];int q=limit(pos,0,127)*1024/127,seg=q>>8,frac=q&255;int x=akwf_read(r[seg],p,band);return seg==4||!frac?x:x+(akwf_read(r[seg+1],p,band)-x)*frac/256;}
 int q=limit(pos,0,127)*7*256/127,f=q>>8,frac=q&255;int x=table_read(b,f,p);return f==7||!frac?x:x+(table_read(b,f+1,p)-x)*frac/256;
}
static int32_t table_sample(uint32_t p,int b,int pos){return table_sample_band(p,b,pos,0);}
/* Phase bending and variable-ratio hard sync; tilt crossfades toward a clean sine. */
static int32_t wt_one_band(uint32_t p,int b,int pos,int band){
 int warp=wt_warp[b],sync=wt_sync[b],tilt=wt_tilt[b];
 if(sync)p=(uint32_t)(((uint64_t)p*(256+sync*6))>>8);
 if(warp)p+=(uint32_t)(sine(p)*warp*256);
 int x=table_sample_band(p,table_bank[b],pos,band);
 if(tilt)x=(x*(127-tilt)+sine(p)*tilt)/127;
 return x;
}
/* Optional second harmonic layer, with independent morph offset and band limit. */
static int32_t wt_layer(uint32_t p,int b,int pos,int band,uint32_t step){
 int mix=spectral[b][0],ratio=1+spectral[b][1],shift=spectral[b][2],cap=spectral[b][3];
 if(table_bank[b]>=4&&cap>band)band=cap;
 int x=wt_one_band(p,b,pos,band);if(!mix)return x;
 uint64_t st=(uint64_t)step*ratio;int hb=table_bank[b]>=4?wt_band(st>0xffffffffu?0xffffffffu:(uint32_t)st,b):0;
 if(table_bank[b]>=4&&cap>hb)hb=cap;
 int y=wt_one_band(p*(uint32_t)ratio,b,limit(pos+shift,0,127),hb);
 return (x*(127-mix)+y*mix)/127;
}
static int32_t wt_sculpt(uint32_t p,int b,int pos,int band,uint32_t step){
 if(engine!=ENGINE_TABLE)return wt_layer(p,b,pos,band,step);
 int pm=terrain_detail[0],spread=terrain_detail[1],oct=terrain_detail[2],rect=terrain_detail[3];
 if(pm)p+=(uint32_t)(sine(p*2u)*pm*256);
 int x=wt_layer(p,b,pos,band,step);
 if(spread){int y=wt_layer(p,b,limit(pos+spread,0,127),band,step);x=(x*2+y)/3;}
 if(oct){uint32_t st=step>0x7fffffffu?0xffffffffu:step*2u;int hb=table_bank[b]>=4?wt_band(st,b):0;int y=wt_layer(p*2u,b,pos,hb,st);x=(x*(127-oct)+y*oct)/127;}
 if(rect){int y=(x<0?-x:x)-16384;x=(x*(127-rect)+y*rect)/127;}
 if(terrain_detail[4]){int y=x*x/32768;if(x<0)y=-y;x=(x*(127-terrain_detail[4])+y*terrain_detail[4])/127;}
 if(terrain_detail[5])x=(x*(127-terrain_detail[5])+sine(p)*terrain_detail[5])/127;
 if(terrain_detail[6])x=(x*(127-terrain_detail[6])+sine(p*3u)*terrain_detail[6])/127;
 if(terrain_detail[7])x=pcm_clip(x+x*terrain_detail[7]/127);
 return x;
}
static int32_t wt_one(uint32_t p,int b,int pos){return wt_sculpt(p,b,pos,0,0);}
static int32_t wt_audio(uint32_t p,int b,int pos,uint32_t offset,uint32_t step){
 int band=table_bank[b]>=4?wt_band(step,b):0;
 int x=wt_sculpt(p,b,pos,band,step);if(!wt_unison[b])return x;
 return (2*x+wt_sculpt(p+offset,b,pos,band,step)+wt_sculpt(p-offset,b,pos,band,step))/4;
}
/* Fixed-pitch per-voice/block wavetable plan. Frame addresses and spectral
 * band selection are invariant unless the pitch envelope is sweeping. */
typedef struct {const int16_t *a,*b;unsigned kshift,fshift,mask,fmask;int morph;} wt_lookup;
typedef struct {wt_lookup a,b;int mix,ratio;} wt_pair;
typedef struct {wt_pair base,spread,oct;int warp,sync,tilt,unison,sculpt[8],simple;} wt_plan;
static void wt_lookup_init(wt_lookup *w,int bank,int pos,int band){
 int q=limit(pos,0,127)*(bank>=4?1024:1792)/127,seg=q>>8,frac=q&255;
 w->morph=frac;
 if(bank>=4){static const uint16_t off[]={0,256,384,448,480,496,504};static const uint8_t bits[]={8,7,6,5,4,3,3};unsigned n=bits[band];const uint8_t *r=wt_hd_frames[bank-4];
 w->a=wt_hd_ram[r[seg]]+off[band];w->b=seg<4&&frac?wt_hd_ram[r[seg+1]]+off[band]:0;w->kshift=32-n;w->fshift=20-n;w->mask=(1u<<n)-1;w->fmask=4095;
 }else{w->a=tables[bank][seg];w->b=seg<7&&frac?tables[bank][seg+1]:0;w->kshift=25;w->fshift=17;w->mask=127;w->fmask=255;}
}
static inline __attribute__((always_inline)) int wt_lookup_read(uint32_t p,const wt_lookup *w){
 unsigned k=p>>w->kshift,j=(k+1)&w->mask;int frac=(p>>w->fshift)&w->fmask;
 int x=w->a[k],d=(w->a[j]-x)*frac;
 x+=w->fmask==4095?d/4096:d/256;
 if(w->b){int y=w->b[k],dy=(w->b[j]-y)*frac;y+=w->fmask==4095?dy/4096:dy/256;x+=(y-x)*w->morph/256;}
 return x;
}
static void wt_pair_init(wt_pair *w,int b,int pos,int band,uint32_t step){
 int bank=table_bank[b],cap=spectral[b][3],shift=spectral[b][2];w->mix=spectral[b][0];w->ratio=1+spectral[b][1];
 if(bank>=4&&cap>band)band=cap;wt_lookup_init(&w->a,bank,pos,band);
 if(w->mix){uint64_t st=(uint64_t)step*w->ratio;int hb=bank>=4?wt_band(st>0xffffffffu?0xffffffffu:(uint32_t)st,b):0;if(bank>=4&&cap>hb)hb=cap;wt_lookup_init(&w->b,bank,limit(pos+shift,0,127),hb);}
}
static void wt_prepare(wt_plan *w,int b,int pos,uint32_t step,int sculpt){
 int band=table_bank[b]>=4?wt_band(step,b):0;
 w->warp=wt_warp[b];w->sync=wt_sync[b];w->tilt=wt_tilt[b];w->unison=wt_unison[b];
 w->simple=!(w->warp||w->sync||w->tilt||w->unison||spectral[b][0]);
 for(int j=0;j<8;j++){w->sculpt[j]=sculpt?terrain_detail[j]:0;if(w->sculpt[j])w->simple=0;}
 wt_pair_init(&w->base,b,pos,band,step);
 if(w->sculpt[1])wt_pair_init(&w->spread,b,limit(pos+w->sculpt[1],0,127),band,step);
 if(w->sculpt[2]){uint32_t st=step>0x7fffffffu?0xffffffffu:step*2u;wt_pair_init(&w->oct,b,pos,table_bank[b]>=4?wt_band(st,b):0,st);}
}
static inline int wt_read_shape(uint32_t p,const wt_plan *w,const wt_lookup *r){
 if(w->sync)p=(uint32_t)(((uint64_t)p*(256+w->sync*6))>>8);
 if(w->warp)p+=(uint32_t)(sine(p)*w->warp*256);
 int x=wt_lookup_read(p,r);if(w->tilt)x=(x*(127-w->tilt)+sine(p)*w->tilt)/127;return x;
}
static int wt_read_pair(uint32_t p,const wt_plan *w,const wt_pair *r){int x=wt_read_shape(p,w,&r->a);if(r->mix){int y=wt_read_shape(p*(uint32_t)r->ratio,w,&r->b);x=(x*(127-r->mix)+y*r->mix)/127;}return x;}
static int wt_read_sculpt(uint32_t p,const wt_plan *w){
 const int *d=w->sculpt;if(d[0])p+=(uint32_t)(sine(p*2u)*d[0]*256);int x=wt_read_pair(p,w,&w->base);
 if(d[1])x=(x*2+wt_read_pair(p,w,&w->spread))/3;
 if(d[2])x=(x*(127-d[2])+wt_read_pair(p*2u,w,&w->oct)*d[2])/127;
 if(d[3]){int y=(x<0?-x:x)-16384;x=(x*(127-d[3])+y*d[3])/127;}
 if(d[4]){int y=x*x/32768;if(x<0)y=-y;x=(x*(127-d[4])+y*d[4])/127;}
 if(d[5])x=(x*(127-d[5])+sine(p)*d[5])/127;
 if(d[6])x=(x*(127-d[6])+sine(p*3u)*d[6])/127;
 if(d[7])x=pcm_clip(x+x*d[7]/127);return x;
}
static inline int wt_read_plan(uint32_t p,uint32_t offset,const wt_plan *w){
 if(w->simple)return wt_lookup_read(p,&w->base.a);
 int x=wt_read_sculpt(p,w);if(!w->unison)return x;return (2*x+wt_read_sculpt(p+offset,w)+wt_read_sculpt(p-offset,w))/4;
}
static int32_t fold_sample(uint32_t p,int amount,int bias){int x=sine(p)*(16+amount)/16+(bias-64)*400;int q=(x+32768)%131072;if(q<0)q+=131072;return q<65536?q-32768:98303-q;}
static uint32_t rng(uint32_t x){x^=x<<13;x^=x>>17;x^=x<<5;return x?x:1;}
/* DNA uses a separate random stream: generating a patch never changes the riff. */
static int dna_family=0,dna_complexity=65,dna_instability=30,dna_target=0,dna_active=0;
static uint32_t dna_seed=0x73544154u,dna_id=0;
static const char *const dna_names[]={"ATMOSPHERE","BASS","KEYS","LEAD","PERCUSSION","LO-FI","EXPERIMENT","DRONE"};
static const char *const dna_targets[]={"AUTO","ORBIT","PULSE","FUSION","TERRAIN","FOLD","DUST"};
static int dna_rand(int n){dna_seed=rng(dna_seed);return (int)(dna_seed%(unsigned)n);}
static int dna_pick(int base,int range){return limit(base+dna_rand(range*2+1)-range,0,127);}
static void dna_generate(int mutate){
 int f=dna_family,c=dna_complexity,u=dna_instability;
 if(!mutate||!dna_active){
  const int base[]={12,5,10,1,11,2,9,15};
  const int autoeng[8][3]={{3,2,0},{1,0,4},{0,1,2},{0,1,4},{0,4,5},{2,1,3},{2,4,5},{3,2,5}};
  load_patch(base[f]);engine=dna_target?dna_target-1:autoeng[f][dna_rand(3)];
  const int aa[]={90,2,4,8,0,24,12,120},dd[]={65,35,52,45,24,65,56,90},ss[]={100,100,55,90,0,80,65,115},rr[]={94,18,53,35,14,68,65,120};
  attack=dna_pick(aa[f],f==4?1:6);decay=dna_pick(dd[f],12);sustain=dna_pick(ss[f],f==4?0:10);release=dna_pick(rr[f],f==4?4:9);
  fm_ratio=1+dna_rand(2+c/20);fm_index=dna_pick(12+c*8/10,c/5);feedback=dna_pick(c/3,c/5);algorithm=dna_rand(c>65?8:4);harmonic=dna_pick(c/3,c/6);carrier_mix=35+dna_rand(58);
  mod_attack=f==0||f==7?65+dna_rand(50):dna_rand(10);mod_decay=20+dna_rand(65);mod_sustain=f==4?0:35+dna_rand(80);mod_release=release;
  tone=dna_pick(f==1?65:f==5?60:105,12);resonance=dna_rand(15+c/4);drive=f==1||f==6?dna_rand(12+c/4):0;filter_type=0;
  drift=dna_rand(1+u/2);va_shape=dna_rand(9);detune=dna_rand(2+u/3);pwm=30+dna_rand(68);sub=f==1?45+dna_rand(40):dna_rand(20);
  source[0]=f==5?1+dna_rand(3):f==7?4:f==6?dna_rand(7):0;source[1]=f==1?2:f==7||f==0?4:f==6?dna_rand(7):1+dna_rand(4);blend=30+dna_rand(68);mix_mod=dna_rand(1+c/2);
  ratio_b=1+dna_rand(2+c/20);index_b=dna_pick(15+c/2,c/5);algorithm_b=dna_rand(8);feedback_b=dna_rand(1+c/2);harmonic_b=dna_rand(1+c/2);carrier_mix_b=35+dna_rand(58);detune_a=dna_rand(1+u/3);detune_b=dna_rand(1+u/3);
  for(int j=0;j<2;j++){table_bank[j]=dna_rand(WT_BANKS);table_pos[j]=dna_rand(128);fold_amount[j]=15+dna_rand(1+c*9/10);fold_bias[j]=dna_pick(64,c/4);noise_type[j]=dna_rand(3);noise_color[j]=30+dna_rand(70);source_tone[j]=85+dna_rand(43);source_drift[j]=dna_rand(1+u/3);}
  for(int j=0;j<6;j++){op_ratio[j]=j==5?1:1+dna_rand(2+c/25);op_level[j]=75+dna_rand(53);op_wave[j]=c>65?dna_rand(4):0;op_ratio_b[j]=j==5?1:1+dna_rand(2+c/25);op_level_b[j]=75+dna_rand(53);op_wave_b[j]=c>65?dna_rand(4):0;}
  for(int j=0;j<4;j++)mod_b[j]=j==0?dna_pick(mod_attack,10):j==1?dna_pick(mod_decay,10):j==2?mod_sustain:mod_release;
  lfo_rate=4+dna_rand(25);lfo_amount=dna_rand(1+c/3);lfo_wave=0;lfo_dest=engine==ENGINE_TABLE?3:engine==ENGINE_FUSION?2:engine==ENGINE_FM?0:1;
  lfo2[0]=5+dna_rand(25);lfo2[1]=engine==ENGINE_FUSION?dna_rand(1+u/3):0;lfo2[2]=0;lfo2[3]=source[1]==4?1:source[1]==0?0:2;
 }else{
  int r=3+c/7; /* mutation preserves engine, routing, envelopes and rhythm */
  tone=dna_pick(tone,r);drift=dna_pick(drift,u/5);lfo_amount=dna_pick(lfo_amount,r);
  if(engine==ENGINE_FM||engine==ENGINE_FUSION){fm_index=dna_pick(fm_index,r);feedback=dna_pick(feedback,r/2);index_b=dna_pick(index_b,r);blend=dna_pick(blend,r);}
  if(engine==ENGINE_VA){detune=dna_pick(detune,r);pwm=dna_pick(pwm,r);}
  for(int j=0;j<2;j++){table_pos[j]=dna_pick(table_pos[j],r);fold_amount[j]=dna_pick(fold_amount[j],r);noise_color[j]=dna_pick(noise_color[j],r);}
 }
 dna_active=1;dna_id=dna_seed%10000u;
}

static int32_t noise_sample(uint32_t *state,int32_t *lp,int type,int color){*state=rng(*state);int x=(int)(*state>>16)-32768;if(type==2)x=((*state&127)<(unsigned)(1+color/4))?x:0;if(type==3)return x;if(type==4){*lp+=(x-*lp)*(4+color*3)/1024;return pcm_clip(x-*lp);}if(type==5){int n=2+color/16;int q=(x+32768)>> (16-n);return (q<<(16-n))+(1<<(15-n))-32768;}int c=type==1?4+color*2:16+color*7;*lp+=((x-*lp)*c)>>10;return type==1?pcm_clip(*lp*3):*lp;}
/* Stable quadrature resonator: heterodyne white noise to baseband, lowpass,
 * and remodulate around the played pitch. COLOR controls bandwidth. */
static int32_t dust_resonate(int32_t x,uint32_t ph,int32_t *i,int32_t *q,int color){
 int cs=sine(ph+0x40000000u),sn=sine(ph),c=3+(127-color)*(127-color)/128;
 int a=x*cs/32768,b=x*sn/32768;
 *i+=(a-*i)*c/1024;*q+=(b-*q)*c/1024;
 return pcm_clip((*i*cs/32768+*q*sn/32768)*5);
}
static int32_t deep_wave(uint32_t p,uint32_t step,int sh,int col){
 if(sh==2){uint32_t d=(uint32_t)(16+col*96/127)<<25;return (p<d?22000:-22000)+(blep(p,step)-blep(p-d,step))*22000/32768;}
 if(sh==4)return (sine(p)*2+sine(p*2u)*col/64)/4;
 if(sh==5)return sine(p+(uint32_t)sine(p)*(uint32_t)col*256u);
 if(sh==7)return sync_clean(p,step,col);
 if(sh>=6)return extra_wave(p,sh,col);
 return analog_clean(p,step,sh);
}
/* Exact 64/32 division without a compiler runtime division helper.
 * Divide the high word first, then shift the low word into the remainder.
 * All divisions below are explicitly 32-bit. */
static uint64_t native_udiv(uint64_t n,uint32_t d){
 uint32_t hi=(uint32_t)(n>>32),lo=(uint32_t)n;
 if(!hi)return lo/d;
 uint32_t qhi=hi/d,r=hi%d,qlo=0;
 for(int bit=31;bit>=0;--bit){uint32_t carry=r>>31;r=(r<<1)|((lo>>bit)&1u);if(carry||r>=d){r-=d;qlo|=1u<<bit;}}
 return ((uint64_t)qhi<<32)|qlo;
}
static int64_t native_sdiv(int64_t n,uint32_t d){
 uint64_t mag=n<0?0u-(uint64_t)n:(uint64_t)n;
 uint64_t q=native_udiv(mag,d);return n<0?-(int64_t)q:(int64_t)q;
}
static uint32_t deep_step(uint32_t step,int ratio){uint64_t q=(uint64_t)step*ratio>>12;return q>0x7fffffffu?0x7fffffffu:(uint32_t)q;}
static int deep_fold(int x,int stages,int gain,int bias){for(int j=0;j<stages;j++){int q=(x*(16+gain)/16+bias*300+32768)%131072;if(q<0)q+=131072;x=q<65536?q-32768:98303-q;}return x;}
static int32_t source_audio(int src,uint32_t ph,uint32_t step,int ratio,int idx,int32_t *h,int b,uint32_t *noise,int32_t *nlp,int modulation){
 if(src==0)return fm6(ph,idx,ratio,h,b,0);
 if(src==4)return table_sample(ph,table_bank[b],table_pos[b]+modulation);
 if(src==5)return fold_sample(ph,fold_amount[b],fold_bias[b]);
 if(src==6)return noise_sample(noise,nlp,noise_type[b],noise_color[b]);
 return analog_clean(ph,step,src-1);
}
static int32_t source_sample(int src,uint32_t ph,uint32_t step,int ratio,int idx,int b){uint32_t n=ph|1;int32_t lp=0;return source_audio(src,ph,step,ratio,idx,0,b,&n,&lp,0);}
static int32_t mod_shape(uint32_t ph,int shape){if(shape==1)return analog(ph,0);if(shape==2)return analog(ph,2);return sine(ph);}
static int32_t mod_wave(uint32_t ph){return mod_shape(ph,lfo_wave);}
static int32_t env_step(int control,int max){int t=1+control*control/4; int d=(max*256*10)/(441*t);return d>0?d:1;}

static volatile int signal_sync=0;
static volatile uint32_t signal_ticks,signal_transport_seq;
static volatile uint8_t signal_transport;
static volatile int bend[16],wheel[16],pressure[16],pedal[16];
static volatile int perf_target=0,perf_depth=64,perf_range=2,perf_amount=0;
static int wireless_on,wireless_rc;
static int signal_out=0,signal_in=0,signal_route=0,signal_transpose=0,signal_clockout=1,signal_page=0;
static int gen_sent=-1,gen_local=0,sequence_choice=0;
static uint32_t signal_seen_ticks,signal_seen_transport,signal_in_at,signal_out_at;
static volatile uint8_t beat; /* written by audio(): the clock's beat is on */

/* DECAY: bounded fixed-point, half-rate delay/reverb storage. */
static volatile int fx[3][4]={{0,48,0,0},{0,64,48,64},{0,64,64,0}};
static volatile int fx_bypass=0;
static int fx_page=0;
/* Half-rate granular pitch shifter: two overlapping delay heads. Reverse uses
 * the existing echo history, with two crossfaded backwards read windows. */
static volatile int shimmer=0, shimmer_interval=42, freeze=0, reverse_mix=0;
static int16_t shimmer_buf[2048] POOL;
static unsigned shimmer_phase;
static int reverse_out;
/* CLOUD: four crossfaded, moving read heads on the existing echo history. */
static volatile int cloud_mix=0,cloud_size=64,cloud_motion=48,cloud_width=64;
/* BLACKHOLE: optional stereo late diffuser, fed from the existing FDN. */
static volatile int bh_mix=0,bh_diff=80,bh_motion=24,bh_width=100;
static int16_t bh_l1[149] POOL,bh_l2[337] POOL,bh_r1[211] POOL,bh_r2[419] POOL;
static int bh_l,bh_r;static unsigned bh_phase;
static int cloud_l,cloud_r;
static unsigned cloud_phase;


static int16_t echo_buf[8192] POOL, chorus_buf[1024] POOL;
static int16_t room_lines[4][2048] POOL;
static int16_t room_ap1[113],room_ap2[173];
static int room_lp[4]; static uint32_t room_phase;
static volatile int room_decay=76,room_damp=54,room_motion=36;
static void genre_effects(int group){
 bh_mix=0;bh_diff=80;bh_motion=24;bh_width=100;
 static const uint8_t dry[19]={0,48,0,0,0,64,48,64,0,64,64,0,76,54,36,0,42,0,0};
 const uint8_t *q=group<0?dry:genre_fx[group];
 for(int j=0;j<3;j++)for(int k=0;k<4;k++)fx[j][k]=q[j*4+k];
 room_decay=q[12];room_damp=q[13];room_motion=q[14];shimmer=q[15];shimmer_interval=q[16];reverse_mix=q[17];delay_sync=q[18];freeze=0;fx_bypass=0;cloud_mix=0;cloud_size=64;cloud_motion=48;cloud_width=64;
}

/* Individual effects and filter choices; preserve legacy patch indices. */
static void genre_refine(int id){
 int g=id/8,k=id%8;
 static const uint8_t cloud[10][8]={{24,38,62,20,45,12,35,28},{0,0,0,0,0,0,0,0},{0,12,18,8,0,14,20,0},{0,0,0,0,0,0,0,0},{0,16,0,0,12,18,0,10},{12,32,8,70,25,18,40,0},{0,0,0,0,0,0,0,0},{8,12,0,0,20,0,25,15},{30,0,48,55,18,64,70,36},{35,20,42,55,28,12,18,48}};
 cloud_mix=cloud[g][k];cloud_size=limit((g==5?30:82)+k*5,0,127);cloud_motion=limit((g==5?70:12)+k*3,0,127);cloud_width=cloud_mix?110:64;
 if(g==3){filter_type=k==2||k==5||k==7?7:6;tone=limit(tone+18,0,127);resonance=limit(resonance,0,82);filter_amt=limit(filter_amt-18,0,127);}
 if(g==1&&(k==1||k==3||k==5||k==7)){filter_type=6;tone=limit(tone+12,0,127);}
 if(g==2&&(k==0||k==2||k==4||k==6)){filter_type=6;tone=limit(tone+22,0,127);}
 if(g==4&&(k==0||k==7)){filter_type=7;tone=limit(tone-22,0,127);}
 if(g==5&&(k==1||k==6))filter_type=3;
 if(g==7&&(k==0||k==4||k==6))filter_type=4;
 if(k){fx[2][3]=limit(fx[2][3]+((k%3)-1)*9,0,127);fx[2][0]=limit(fx[2][0]+((k%4)-1)*5,0,127);}
 /* Conservative factory-only trims from four-note level audit. Preserve transients. */
 if(id==38){tone=78;decay=38;filter_amt=0;patch_gain=220;} /* AIR HAMMER: high-pass cutoff previously suppressed the attack */
 if(id==16||id==18||id==22||id==42||id==47)patch_gain=limit(patch_gain*3/2,64,255);
}

/* New sonic profiles for the original generic factory bank. No DSP loop changes. */
#include "library_revoice.h"
static void library_revoice(int id){
 const int16_t *q=revoice_recipe[id];int c=q[0],wet=q[10],motion=q[11],family=patch_family[id+18];
 attack=q[1];decay=q[2];sustain=q[3];release=q[4];tone=q[5];resonance=q[6];filter_amt=q[7];filter_type=q[8];
 filter_att=attack/3;filter_dec=decay/2+4;filter_sus=0;filter_rel=release/2;pitch_amt=0;drive=0;
 lfo_rate=motion?5+motion/2:5;lfo_amount=motion;lfo_wave=c==7?1:0;drift=(family==5?motion/2:motion/8);
 /* Each character gives an independent oscillator/ratio topology rather than a small increment. */
 static const uint8_t ratios[8][6]={{1,1,1,1,1,1},{1,3,7,1,5,1},{3,5,7,2,9,1},{1,2,2,1,3,1},{1,1,2,2,3,1},{2,3,1,1,2,1},{1,4,6,2,5,1},{1,1,1,2,3,1}};
 static const uint8_t alg[8]={0,4,0,7,6,1,2,3},idx[8]={0,68,109,35,18,53,92,7},fb[8]={0,9,40,0,5,12,56,0};
 if(engine==ENGINE_FM){
  algorithm=alg[c];fm_ratio=c==2?2:1;fm_index=idx[c];feedback=fb[c];carrier_mix=c==1?92:64;harmonic=0;lfo_dest=0;
  mod_attack=attack/4;mod_decay=decay;mod_sustain=(family==2||family==4)?7:family==1?38:100;mod_release=release;
  for(int j=0;j<6;j++){op_ratio[j]=ratios[c][j];op_level[j]=c==0&&j!=5?0:c==4?127:j==5?127:70+((j*17+c*9)%58);op_wave[j]=0;for(int k=0;k<4;k++)op_adsr[j][k]=0;}
  if(c==6)op_wave[0]=1;if(c==2)op_wave[4]=2;if(c==7)op_wave[5]=3;
 }else if(engine==ENGINE_VA){
  static const uint8_t va[8]={3,0,2,1,4,5,7,8};va_shape=va[c];pwm=(int[]){64,64,28,64,64,84,95,35}[c];
  sub=family==1?(c==0?115:38+c*8):(c==4?38:0);detune=family==1?c*2:(int[]){0,24,8,36,13,48,5,0}[c];lfo_dest=c==2||c==5?3:1;
 }else if(engine==ENGINE_TABLE){
  static const uint8_t banks[8]={0,22,47,63,79,98,115,126};table_bank[0]=c==0?0:4+(banks[c]-4+id*3)%124;
  table_pos[0]=(int[]){0,31,96,62,15,113,80,127}[c];wt_scan[0]=motion/2;wt_rate[0]=5+motion/3;wt_warp[0]=c==6?38:c==3?15:0;wt_unison[0]=c==5?24:0;lfo_dest=3;
 }else if(engine==ENGINE_FOLD){
  fold_amount[0]=(int[]){3,24,52,75,92,120,105,14}[c];fold_bias[0]=(int[]){64,58,87,64,35,100,12,106}[c];lfo_dest=1;if(c==6)drive=12;
 }else if(engine==ENGINE_NOISE){
  noise_type[0]=(int[]){0,3,4,3,5,2,1,5}[c];noise_color[0]=(int[]){112,57,92,38,78,32,115,18}[c];lfo_dest=1;
  if(noise_type[0]==3)patch_gain=limit(patch_gain,96,192);else patch_gain=limit(patch_gain,96,210);
 }else if(engine==ENGINE_FUSION){
  /* Prefer light source combinations for the legacy palette; keep all pairs available in EDIT. */
  static const uint8_t pairs[8][2]={{1,3},{0,1},{2,5},{2,3},{4,1},{4,2},{5,6},{3,6}};
  source[0]=pairs[c][0];source[1]=pairs[c][1];blend=(int[]){36,47,75,52,82,60,30,22}[c];
  fm_ratio=1;fm_index=idx[c];algorithm=alg[c];feedback=fb[c];harmonic=0;carrier_mix=64;
  for(int j=0;j<6;j++){op_ratio[j]=ratios[c][j];op_level[j]=j==5?127:80;op_wave[j]=0;}
  detune_a=0;detune_b=family==1?0:10+c*5;source_tone[0]=source_tone[1]=127;source_drift[0]=source_drift[1]=0;
  ring_amount=c==2?25:c==6?38:0;mix_mod=motion/3;lfo_dest=2;
  table_bank[0]=4+(id*7+c*11)%124;table_bank[1]=4+(id*5+c*13)%124;table_pos[0]=32+c*11;wt_scan[0]=motion/3;wt_rate[0]=9;
  fold_amount[0]=fold_amount[1]=30+c*10;fold_bias[0]=fold_bias[1]=64;noise_type[1]=c==6?1:3;noise_color[1]=84;
 }
 /* Calibrate the factory palette independently of saved user patches. */
 static const uint8_t level[82]={
96,160,0,0,0,0,160,0,0,224,160,0,224,0,0,0,160,0,224,0,0,0,0,0,224,160,160,160,160,224,224,160,160,160,0,160,224,224,0,0,0,0,0,0,0,0,224,160,224,160,224,224,224,160,224,160,0,160,160,0,160,0,0,0,0,0,160,224,0,0,0,0,0,224,224,0,160,224,224,224,0,0};
 if(level[id]&&patch_gain<level[id])patch_gain=level[id];
 if(family==4){pitch_amt=engine==ENGINE_NOISE&&noise_type[0]!=3?0:(c==0?24:c==3?12:0);pitch_dec=7;}
 /* Every factory load starts with known effects; no accidental inheritance. */
 switch(q[9]){
 case 1: fx[2][3]=wet;room_decay=family==0||family==7?112:64;room_damp=52;room_motion=motion/2;break;
 case 2: fx[1][0]=wet;fx[1][1]=12+motion;fx[1][2]=38+motion/2;fx[1][3]=110;break;
 case 3: fx[2][0]=wet;fx[2][1]=40+c*10;fx[2][2]=37+c*5;break;
 case 4: fx[0][0]=wet;fx[0][1]=42+motion/2;fx[0][2]=motion;fx[0][3]=motion/4;break;
 case 5: cloud_mix=wet;cloud_size=family==7?116:54+c*8;cloud_motion=motion;cloud_width=112;break;
 case 6: fx[2][3]=wet;room_decay=122;room_damp=56;room_motion=12;bh_mix=wet/2;bh_diff=96;bh_width=115;break;
 case 7: fx[2][0]=wet/2;fx[2][1]=54;fx[2][2]=48;reverse_mix=wet;break;
 case 8: fx[2][3]=wet;room_decay=111;room_damp=54;room_motion=10;shimmer=wet/3;shimmer_interval=42;break;
 default:break;
 }
}

/* New independent recipes, leaving existing 200 factory slots untouched. */
static void deep_factory(int id){
 int e=id/4,k=id%4;engine=e;patch_gain=110;
 attack=(int[]){55,1,18,85}[k];decay=55;sustain=(int[]){100,60,85,115}[k];release=(int[]){85,18,45,115}[k];tone=(int[]){110,90,115,95}[k];filter_amt=0;pitch_amt=0;resonance=k==1?35:8;drive=k==1?28:0;filter_type=k==1?6:0;
 lfo2[0]=10+k*9;lfo2[1]=0;lfo2[2]=0;lfo2[3]=0;genre_effects(k==1?1:k==2?5:0);bh_mix=k==1?0:30+k*12;cloud_mix=k==3?45:0;
 if(e==ENGINE_FM){algorithm=k*2;fm_index=30+k*18;for(int j=0;j<6;j++){op_ratio[j]=j==5?1:1+(j*(k+1))%8;op_wave[j]=j==5?0:(j+k)%8;op_level[j]=j==5?127:75+j*6;fm_detail[j][0]=j*8;fm_detail[j][1]=j==5?0:15+k*10;fm_detail[j][2]=k==1?28:0;}}
 if(e==ENGINE_VA){deep[0]=1;for(int j=0;j<3;j++){int b=1+j*4;deep[b]=(k+j*2)%9;deep[b+1]=24+(j==2?(k==1?-12:12):0);deep[b+2]=j==0?127:j==1?85:55;deep[b+3]=40+k*18;pulse_detail[j]=(j-1)*(7+k*7);pulse_detail[4+j]=15+j*8+k*5;}sub=k==1?40:12;}
 if(e==ENGINE_FUSION){source[0]=k==1?6:k==3?5:4;source[1]=k==2?4:0;blend=60;table_bank[0]=40+k*21;table_bank[1]=85+k*7;cross[0]=25+k*18;cross[1]=12+k*10;cross[2]=k==1?50:15;cross[3]=45; spectral[0][0]=35;spectral[0][1]=1;}
 if(e==ENGINE_TABLE){table_bank[0]=15+k*29;table_pos[0]=35+k*20;spectral[0][0]=35+k*12;spectral[0][1]=k%3;spectral[0][2]=45;terrain_detail[0]=12+k*15;terrain_detail[1]=20+k*9;terrain_detail[2]=15+k*10;terrain_detail[4]=k*10;terrain_detail[5]=20;wt_scan[0]=35;}
 if(e==ENGINE_FOLD){deep[13]=1+k;deep[14]=k%3;deep[15]=45+k*18;deep[16]=64+k*6;deep[17]=30;deep[18]=100;fold_detail[0]=20+k*10;fold_detail[1]=15;fold_detail[4]=25;fold_detail[7]=30;fold_detail[8]=25;fold_detail[9]=k==1?45:10;}
 if(e==ENGINE_NOISE){noise_type[0]=k==1?3:k==2?5:0;noise_color[0]=70;deep[19]=35;deep[20]=1;deep[21]=60;dust_detail[0]=35+k*8;dust_detail[1]=1+k;dust_detail[2]=50;dust_detail[3]=30;dust_detail[4]=3+k;dust_detail[5]=60;dust_detail[6]=20;dust_detail[7]=k;dust_detail[9]=20;dust_detail[10]=k==1?55:15;patch_gain=150;}
 matrix[0][0]=2;matrix[0][1]=0;matrix[0][2]=12+k*4;
}

static int allpass(int x,int16_t *buf,unsigned pos){int z=buf[pos];int y=z-x/2;buf[pos]=(int16_t)pcm_clip(x+y/2);return y;}

static int bh_ap(int x,int16_t *buf,unsigned pos,int g){int z=buf[pos];int y=z-x*g/256;buf[pos]=(int16_t)pcm_clip(x+y*g/256);return y;}
static unsigned fx_pos, fx_half;
static uint32_t fx_phase, fx_noise=1;
static int fx_dark, fx_echo, fx_room, fx_previous, fx_room_side;
static int fx_smooth[8];
static unsigned room_clear,bh_clear;
static volatile unsigned diag_clip,diag_peak,diag_voices,diag_fx,diag_reset,diag_min_gain=1024;
static int headroom_gain=1024;
static unsigned diag_room_blocks,diag_bypass_blocks;
static volatile unsigned diag_synth_us,diag_fx_us;
static int graphics_paused;
#if defined(__wasm__)
__attribute__((export_name("web_ds_fx"))) unsigned web_ds_fx(void){return diag_fx;}
__attribute__((export_name("web_ds_voices"))) unsigned web_ds_voices(void){return diag_voices;}
__attribute__((export_name("web_ds_clip"))) unsigned web_ds_clip(void){return diag_clip;}
__attribute__((export_name("web_ds_min_gain"))) unsigned web_ds_min_gain(void){return diag_min_gain;}
__attribute__((export_name("web_ds_room_blocks"))) unsigned web_ds_room_blocks(void){return diag_room_blocks;}
__attribute__((export_name("web_ds_bypass_blocks"))) unsigned web_ds_bypass_blocks(void){return diag_bypass_blocks;}
__attribute__((export_name("web_ds_graphics_paused"))) unsigned web_ds_graphics_paused(void){return graphics_paused;}
#endif
/* Shared block peak management. A linear gain ramp preserves the stereo
 * ratio and reduces sustained clipping without per-sample division. Only
 * the first samples of a sudden peak may need the soft-knee fallback. */
static inline void raw_peak_update(int x,unsigned *peak,unsigned *over){unsigned a=x<0?0u-(unsigned)x:(unsigned)x;if(a>*peak)*peak=a;if(a>32767u)(*over)++;}
static __attribute__((noinline)) int soft_peak(int x){
 int a=x<0?-x:x;if(a>30000){int z=limit(a-30000,0,131071);a=30000+(2767*z)/(2767+z);}return x<0?-a:a;
}
static void headroom_apply(int32_t *out,uint32_t frames,unsigned peak){
 int start=headroom_gain,target=peak>28672u?(int)(28672u*1024u/peak):1024;
 if(target<1)target=1;
 if(target>start)target=start+(target-start+7)/8; /* gradual recovery */
 if(target==1024&&start==1024)return;
 if((unsigned)target<diag_min_gain)diag_min_gain=(unsigned)target;
 unsigned span=target<start&&frames>32?32:frames;
 int q=start*256,step=(target-start)*256/(int)span;
 for(uint32_t i=0;i<frames;i++){
   if(i<span){q+=step;if(i+1==span)q=target*256;}
   int g=q/256;
   /* The raw mix is bounded well below +/- 2^20 by the PCM sources.
      Guard the product explicitly for pathological external input. */
   int l=limit(out[i*2],-1048576,1048576)*g/1024;
   int r=limit(out[i*2+1],-1048576,1048576)*g/1024;
   out[i*2]=(l>30000||l< -30000)?soft_peak(l):l;
   out[i*2+1]=(r>30000||r< -30000)?soft_peak(r):r;
 }
 headroom_gain=target;
}
static inline __attribute__((always_inline)) int fx_read(const int16_t *buf,unsigned mask,unsigned pos,unsigned delay_q8){
 unsigned n=delay_q8>>8,f=delay_q8&255;int a=buf[(pos-n)&mask],b=buf[(pos-n-1)&mask];return a+(b-a)*(int)f/256;
}
static inline int safe_pcm(int x){return ((unsigned)x+32768u)<=65535u?x:pcm_clip(x);}
static void decay_idle(int32_t *out,uint32_t frames,int rate,int bypass){
 unsigned pos=fx_pos,half=fx_half,halves=0;
 int prev=fx_previous;
 for(uint32_t i=0;i<frames;i++){
   int x=safe_pcm(out[2*i]);int r=out[2*i+1];if(r!=out[2*i])x=(x+safe_pcm(r))/2;
   if(!(half++&1u)){echo_buf[pos&8191]=(int16_t)x;chorus_buf[pos&1023]=(int16_t)((x+prev)/2);pos++;halves++;}
   prev=x;
 }
 fx_pos=pos;fx_half=half;fx_previous=fx_dark=prev;
 fx_phase+=frames*(18000u+(uint32_t)rate*1400u);room_phase+=halves*31000u;
 fx_echo=fx_room=fx_room_side=reverse_out=cloud_l=cloud_r=bh_l=bh_r=0;
 diag_fx=0;diag_bypass_blocks+=bypass!=0;if(headroom_gain<1024)headroom_apply(out,frames,0);
}
static void decay_process(int32_t *out,uint32_t frames){
 int age=fx[0][0],wear=fx[0][1],wow=fx[0][2],flutter=fx[0][3];
 int chorus=fx[1][0],rate=fx[1][1],depth=fx[1][2],width=fx[1][3];
 int delay=fx[2][0],time=fx[2][1],feedback_fx=fx[2][2],room=fx[2][3];
 int target[8]={age,wow,flutter,chorus,delay,room,feedback_fx,fx_bypass?0:127};
 unsigned over=0,raw_peak=0,room_work=0,bypass_work=0,fx_flags=0;
 /* Constant delay/feedback coefficients need not be recalculated at audio rate. */
 unsigned dt=440u+(unsigned)time*59u;
 if(delay_sync){unsigned div=(unsigned)time/43;unsigned num=div==2?3:1,den=div==0?8:div==1?4:8;dt=1323000u*num/((unsigned)delay_bpm*den);if(dt>8191)dt=8191;}
 int frozen=freeze,sh=shimmer,rev=reverse_mix,cm=cloud_mix,bhm=bh_mix;
 int room_mod=frozen?0:room_motion,cloud_w=cloud_width,bh_w=bh_width,bh_m=bh_motion;
 unsigned cloud_span=512u+(unsigned)cloud_size*48u,cloud_step=24u+(unsigned)cloud_motion*7u;
 unsigned bh_step=16000u+(unsigned)bh_m*2200u;
 static const unsigned shimmer_rates[4]={128,256,511,768};
 unsigned shimmer_step=shimmer_rates[limit(shimmer_interval/32,0,3)];
 int damp=frozen?256:256-room_damp*225/127;
 int base=18000+room_decay*110+room_decay*room_decay/20;if(base>32500)base=32500;if(frozen)base=32760;
 if(sh&&!frozen)base=base*(127-sh/5)/127;
 static const unsigned lens[4]={887,1153,1531,1999};int gains[4];for(int j=0;j<4;j++)gains[j]=limit(32768-(32768-base)*(int)lens[j]/1531,0,frozen?32760:32650);
 unsigned changing=0;for(int j=0;j<8;j++)if(target[j]*256!=fx_smooth[j])changing|=1u<<j;
 if(!changing&&!room_clear&&!bh_clear&&(fx_bypass||!(age||wow||flutter||chorus||delay||room||frozen||rev||cm||bhm))){decay_idle(out,frames,rate,fx_bypass);return;}
 unsigned ap1=fx_pos%113u,ap2=fx_pos%173u,bl1=fx_pos%149u,bl2=fx_pos%337u,br1=fx_pos%211u,br2=fx_pos%419u;
 int bg=64+bh_diff*110/127,wear_gain=128-wear*3/4,wear_q=1+wear*wear/256;
 unsigned phase_step=18000u+(uint32_t)rate*1400u;
 int cached=0,echo_w=0,room_side_w=0,cloud_wl=0,cloud_wr=0,bh_wl=0,bh_wr=0;
 for(uint32_t i=0;i<frames;i++){
  unsigned was_changing=changing;
  if(changing)for(int j=0;j<8;j++)if(changing&(1u<<j)){int d=target[j]*256-fx_smooth[j];fx_smooth[j]+=d>=128||d<=-128?d/128:d;if(fx_smooth[j]==target[j]*256)changing&=~(1u<<j);}
  int a=fx_smooth[0]>>8,w=fx_smooth[1]>>8,fl=fx_smooth[2]>>8,ch=fx_smooth[3]>>8,dl=fx_smooth[4]>>8,rv=fx_smooth[5]>>8,fb=fx_smooth[6]>>8,wet=fx_smooth[7]>>8;
  int l=safe_pcm(out[i*2]),r=safe_pcm(out[i*2+1]),x=(l+r)/2;
  fx_phase+=phase_step;
  int wave=wet&&(ch||w||fl)?sine(fx_phase):0;
  int c1=0,c2=0;
  if(wet&&ch){unsigned tap=(unsigned)(256*(160+depth*2)+wave*(depth+1)/128+16384);c1=fx_read(chorus_buf,1023,fx_pos,tap);c2=fx_read(chorus_buf,1023,fx_pos,(unsigned)(256*(200+depth*2)-wave*(depth+1)/128+16384));fx_flags|=2;}
  int z=x;if(wet&&(w||fl)){int fast=fl?sine(fx_phase*13u):0;int tape=fx_read(chorus_buf,1023,fx_pos,(unsigned)limit(256*300+wave*w/128+fast*fl/256,256,256*950));z+=(tape-x)*limit(w+fl,0,127)/127;fx_flags|=1;}
  if(wet&&a){fx_flags|=1;fx_dark+=(z-fx_dark)*wear_gain/256;fx_noise=rng(fx_noise);int n=(int)(fx_noise&255)-128;int aged=fx_dark+n*wear/12;aged=aged/wear_q*wear_q;z+=(aged-z)*a/127;}
  else fx_dark=z;
  int half_tick=!(fx_half++&1);
  if(half_tick){
   if(wet&&(dl||delay||cm||rev)){int old=echo_buf[(fx_pos-dt)&8191];fx_echo+=(old-fx_echo)/3;fx_flags|=4;}else fx_echo=0;
   /* Shared history stays warm for CLOUD/REVERSE; expensive FDN runs only
      when audible or explicitly frozen. Clear retired history incrementally. */
   room_phase+=31000u;
   if(wet&&(rv||room||bhm||frozen)){
   room_work=1;fx_flags|=8;room_clear=2048;int taps[4];
   for(int j=0;j<4;j++){int delta=room_mod?sine(room_phase+(uint32_t)j*0x40000000u)*room_mod/1024:0;unsigned tap=(unsigned)(lens[j]*256+delta);taps[j]=delta?fx_read(room_lines[j],2047,fx_pos,tap):room_lines[j][(fx_pos-lens[j])&2047u];room_lp[j]+=(taps[j]-room_lp[j])*damp/256;}
   int a0=room_lp[0],a1=room_lp[1],a2=room_lp[2],a3=room_lp[3];
   int ab=a0+a1,cd=a2+a3,ad=a0-a1,cb=a2-a3;
   int mix4[4]={(ab+cd)/2,(ad+cb)/2,(ab-cd)/2,(ad-cb)/2};
   int injection=allpass(allpass(z/2,room_ap1,ap1),room_ap2,ap2);
   if(sh&&!frozen){fx_flags|=16;
    /* delay slope = 1 - pitch ratio; triangular overlap avoids head resets */
    shimmer_phase=(shimmer_phase+shimmer_step)&262143u;
    unsigned a=shimmer_phase,b=(a+131072u)&262143u;
    int wa=limit((32768-sine((a<<14)+0x40000000u))/256,0,256);
    int sa=fx_read(shimmer_buf,2047,fx_pos,262400u-a),sb=fx_read(shimmer_buf,2047,fx_pos,262400u-b);
    int pitched=(sa*wa+sb*(256-wa))/256;
    injection=(injection*(127-sh/3)+pitched*sh/2)/127;
   }
   if(frozen)injection=0;
   for(int j=0;j<4;j++){int v=(j&1?-injection:injection)/2+mix4[j]*gains[j]/32768;room_lines[j][fx_pos&2047]=(int16_t)pcm_clip(v);}
   fx_room=(taps[0]+taps[1]+taps[2]+taps[3])/2;fx_room_side=(taps[0]-taps[1]-taps[2]+taps[3])/2;
   shimmer_buf[fx_pos&2047]=(int16_t)pcm_clip(fx_room);
   }else{fx_room=fx_room_side=0;if(room_clear){for(int j=0;j<4;j++){room_lines[j][fx_pos&2047]=0;room_lp[j]=0;}room_ap1[ap1]=0;room_ap2[ap2]=0;shimmer_buf[fx_pos&2047]=0;room_clear--;}}
   if(wet&&rev){unsigned a=fx_pos&2047u,b=(a+1024u)&2047u;int wa=1024-(int)(a>1024?a-1024:1024-a);int ra=echo_buf[(fx_pos-2*a-1)&8191],rb=echo_buf[(fx_pos-2*b-1)&8191];reverse_out=(ra*wa+rb*(1024-wa))/1024;fx_flags|=32;}else reverse_out=0;
   if(wet&&bhm){bh_clear=419;fx_flags|=128;
    int g=bg;
    int l0=(fx_room+fx_room_side)/2,r0=(fx_room-fx_room_side)/2;
    bh_l=bh_ap(bh_ap(l0,bh_l1,bl1,g),bh_l2,bl2,g);
    bh_r=bh_ap(bh_ap(r0,bh_r1,br1,g),bh_r2,br2,g);
    bh_phase+=bh_step;
   }else{bh_l=bh_r=0;if(bh_clear){bh_l1[bl1]=0;bh_l2[bl2]=0;bh_r1[br1]=0;bh_r2[br2]=0;bh_clear--;}}
   echo_buf[fx_pos&8191]=(int16_t)pcm_clip(z+(fx_echo?fx_echo*fb/155:0));

   if(wet&&cm){fx_flags|=64;
    /* Delay windows are bounded to 8191 samples. Complementary triangular
       windows suppress discontinuities as each head wraps. */
    cloud_phase=(cloud_phase+cloud_step)&65535u;
    int acc[2]={0,0};
    for(int h=0;h<4;h++){
     unsigned ph=(cloud_phase+(unsigned)h*16384u)&65535u;
     unsigned win=ph<32768u?ph:65536u-ph;
     unsigned offset=256u+(unsigned)h*128u;
     unsigned d=offset+((ph*cloud_span)>>16);
     int v=echo_buf[(fx_pos-d)&8191u];
     acc[h&1]+=v*(int)(win>>7);
    }
    cloud_l=acc[0]/256;cloud_r=acc[1]/256;
   }else cloud_l=cloud_r=0;
   chorus_buf[fx_pos&1023]=(int16_t)((x+fx_previous)/2);fx_pos++;
   if(!fx_pos){ap1=ap2=bl1=bl2=br1=br2=0;}
   else{if(++ap1==113)ap1=0;if(++ap2==173)ap2=0;
    if(bhm||bh_clear){if(++bl1==149)bl1=0;if(++bl2==337)bl2=0;if(++br1==211)br1=0;if(++br2==419)br2=0;}}

  }fx_previous=x;
  if(!wet){bypass_work=1;continue;}
  if(!(a||w||fl||ch||dl||rv||rev||cm||bhm))continue;
  /* These taps only change at half rate. Reuse their exact integer
   * contributions for the second output sample unless smoothing is active. */
  if(!cached||half_tick||was_changing){
   echo_w=dl?fx_echo*dl/127:0;room_side_w=rv?fx_room_side*rv/127:0;
   cloud_wl=cloud_wr=bh_wl=bh_wr=0;
   if(cm){int mid=(cloud_l+cloud_r)/2,side=(cloud_l-cloud_r)*cloud_w/254;cloud_wl=(mid+side)*cm/127;cloud_wr=(mid-side)*cm/127;}
   if(bhm){int mid=(bh_l+bh_r)/2,side=(bh_l-bh_r)*bh_w/254;int pan=sine(bh_phase)*bh_m/32768;int moving=mid*pan/254;bh_wl=(mid+side+moving)*bhm/127;bh_wr=(mid-side-moving)*bhm/127;}
   cached=1;
  }
  int common=z-x+echo_w+(rv?(fx_room-x)*rv/127:0)+(rev?(reverse_out-x)*rev/127:0);
  int yl=common,yr=common;
  if(ch){int stereo=(c1-c2)*width/254,mono=(c1+c2)/2-x;yl+=(mono+stereo)*ch/127;yr+=(mono-stereo)*ch/127;}
  yl+=room_side_w+cloud_wl+bh_wl;yr+=-room_side_w+cloud_wr+bh_wr;
  out[i*2]=l+yl*wet/127;out[i*2+1]=r+yr*wet/127;raw_peak_update(out[i*2],&raw_peak,&over);raw_peak_update(out[i*2+1],&raw_peak,&over);
 }
 headroom_apply(out,frames,raw_peak);diag_clip+=over;diag_fx=fx_flags;diag_room_blocks+=room_work;diag_bypass_blocks+=bypass_work;
}

void audio(int32_t *out, uint32_t frames) {
  uint32_t stage_start=micros();
  if(diag_reset){diag_steals=0;diag_clip=diag_peak=0;diag_min_gain=(unsigned)headroom_gain;diag_reset=0;}
#if FOMA_MIDI_CLOCK
  static uint8_t tick, running;
  const clock_event_t *ev;
  for (int n = clock_events(&ev), i = 0; i < n; i++) { /* 24 ticks a beat: the light is on for the first 6 */
    if(signal_sync){if(ev[i].what==CLOCK_TICK)signal_ticks++;else {signal_transport=ev[i].what;signal_transport_seq++;}}
    if (ev[i].what == CLOCK_START || ev[i].what == CLOCK_CONTINUE) {
      running = 1, tick = 0;
    } else if (ev[i].what == CLOCK_STOP) {
      running = 0;
    } else if (ev[i].what == CLOCK_TICK && running) {
      beat = tick < 6;
      tick = (uint8_t)((tick + 1) % 24);
    }
  }
  beat &= running;
#endif
#if FOMA_USB_AUDIO
  const int32_t *in = audio_in(); /* the computer's sound, as it comes */
  for (uint32_t i = 0; in && i < 2 * frames; i++) {
    out[i] += in[i];
  }
#endif
#if FOMA_BLUETOOTH
  const int32_t *bt_in_audio = bt_audio_in(); /* a phone's */
  for (uint32_t i = 0; bt_in_audio && i < 2 * frames; i++) {
    out[i] += bt_in_audio[i];
  }
#endif
  uint32_t lp=lfo_phase;
  int32_t lv=mod_wave(lp); lfo_value=lv;
  lfo_phase=lp+frames*(4800u+(uint32_t)lfo_rate*lfo_rate*100u);
  int mod=(lv*lfo_amount)/32768;
  uint32_t lp2=lfo_phase2;int lv2=mod_shape(lp2,lfo2[2]);lfo_value2=lv2;
  lfo_phase2=lp2+frames*(4800u+(uint32_t)lfo2[0]*lfo2[0]*100u);
  int mod2=lv2*lfo2[1]/32768;
  int wt_mod[2];for(int b=0;b<2;b++){uint32_t old=wt_phase[b];wt_phase[b]+=frames*(3500u+(uint32_t)wt_rate[b]*wt_rate[b]*75u);if(wt_phase[b]<old){wt_rng[b]=rng(wt_rng[b]);wt_hold[b]=(int)(wt_rng[b]&255)-128;}wt_smooth[b]+=(wt_hold[b]*256-wt_smooth[b])/8;wt_mod[b]=sine(wt_phase[b])*wt_scan[b]/32768+(wt_smooth[b]/256)*wt_random[b]/128;wt_position[b]=limit(table_pos[b]+wt_mod[b]+(lfo_dest==3?mod:0)+(b&&lfo2[3]==1?mod2:0),0,127);}

  int mix2=lfo2[3]==2?mod2:0;
  int idx_b=limit(index_b+(lfo2[3]==0?mod2:0),0,127);
  int table_b_mod=lfo2[3]==1?mod2:0;
  int idx=limit(fm_index+(lfo_dest==0?mod:0),0,127);
  int cutoff=limit(tone+(lfo_dest==1?mod:0),0,127);
  int mix=limit(blend+(lfo_dest==2?mod:0)+(lv*mix_mod/32768)+mix2,0,127);
  static int smooth_mix=64*256,smooth_cut=90*256,smooth_idx=44*256;
  smooth_mix+=(mix*256-smooth_mix)/4; smooth_cut+=(cutoff*256-smooth_cut)/4; smooth_idx+=(idx*256-smooth_idx)/4;
  mix=(smooth_mix+128)/256;cutoff=smooth_cut/256;idx=smooth_idx/256;
  int coef=12+cutoff*cutoff/16;
  int a_step=env_step(attack,11430),d_step=env_step(decay,11430),r_step=env_step(release,11430);
  int ma=env_step(mod_attack,11430),md=env_step(mod_decay,11430),mr=env_step(mod_release,11430);
  int ba=env_step(mod_b[0],11430),bd=env_step(mod_b[1],11430),br=env_step(mod_b[3],11430),bt=mod_b[2]*15360;
  int fa=env_step(filter_att,11430),fd=env_step(filter_dec,11430),fr=env_step(filter_rel,11430),ft=filter_sus*15360;
  int pd=env_step(pitch_dec,11430),pitch_delta=pitch_amt? (int)(native_udiv((uint64_t)note_inc(60+pitch_amt)*4096,note_inc(60)))-4096:0;
  int e=engine, sh=va_shape;unsigned sounding=0;
  int p_amt=pitch_amt,f_amt=filter_amt,f_type=filter_type,perf_dst=perf_target,gain=patch_gain,mt=mod_sustain*15360;
  int src_a=source[0],src_b=source[1];fm_cfg fc[2];
  if(e==ENGINE_FM||(e==ENGINE_FUSION&&src_a==0))fm_prepare(&fc[0],0,fm_ratio);
  if(e==ENGINE_FUSION&&src_b==0)fm_prepare(&fc[1],1,ratio_b);
  int base_pulse_width=limit(pwm+(lfo_dest==3?mod:0),0,127); int op_enabled=0,op_steps[6][3];
  if(e==ENGINE_FM)for(int j=0;j<6;j++){op_enabled|=op_adsr[j][0]|op_adsr[j][1]|op_adsr[j][2]|op_adsr[j][3];op_steps[j][0]=env_step(op_adsr[j][0],11430)*16;op_steps[j][1]=env_step(op_adsr[j][1],11430)*16;op_steps[j][2]=env_step(op_adsr[j][3],11430)*16;}
  for(int v=0;v<VOICES;v++){
    int32_t amp=voice[v].amp,gate=voice[v].gate, f=voice[v].filtered;
    uint32_t ph=voice[v].phase,ph2=voice[v].phase2,inc=voice[v].inc;
    if(!voice[v].amp_q&&!gate&&!voice[v].steal_left){voice[v].last_sample=0;continue;}sounding++;
    int last_s=0;
    int ch=(int)voice[v].generated-2;
    int expression=perf_amount;
    if(ch>=0&&ch<16){int b=bend[ch],range=perf_range;if(b){int q=b*range;int semi=q/8192,frac=q%8192;uint32_t a=note_inc(limit(60+semi,0,127)),z=note_inc(limit(60+semi+(frac<0?-1:1),0,127));int64_t hz=(int64_t)a+native_sdiv(((int64_t)z-a)*(frac<0?-frac:frac),8192); inc=(uint32_t)(native_udiv((uint64_t)inc*(uint64_t)hz,note_inc(60)));} expression=limit(expression+wheel[ch]+pressure[ch]/2,0,127);}
    int pm=expression*perf_depth/127;
    int mx[8]={0};
    for(int j=0;j<4;j++){int src=matrix[j][0],dst=matrix[j][1],depth=matrix[j][2],val=0;if(!src||!depth)continue;
      switch(src){case 1:val=lv/256;break;case 2:val=lv2/256;break;case 3:val=voice[v].velocity;break;case 4:val=voice[v].amp_q/15360;break;case 5:val=voice[v].mod_env/15360;break;case 6:val=perf_amount;break;case 7:val=ch>=0&&ch<16?pressure[ch]:0;break;case 8:val=(int)(voice[v].noise[0]>>24)-128;break;}
      if(dst>=0&&dst<8)mx[dst]+=val*depth/127;
    }
    if(mx[6]){int q=limit(mx[6],-127,127)*24;int semi=q/127,frac=q%127;uint32_t a=note_inc(60+semi),b=note_inc(60+semi+(frac<0?-1:1));int64_t hz=(int64_t)a+native_sdiv(((int64_t)b-a)*(frac<0?-frac:frac),127);uint64_t ii=native_udiv((uint64_t)inc*hz,note_inc(60));inc=ii>0x7fffffffu?0x7fffffffu:(uint32_t)ii;}
    int live_res=limit(resonance+mx[7],0,127),live_drive=limit(drive+mx[4],0,127);
    int pulse_width=limit(base_pulse_width+(perf_target==5?pm:0),0,127);
    int pos_a=limit(wt_position[0]+mx[2]+(perf_target==4?pm:0),0,127),pos_b=limit(wt_position[1]+mx[2]+(perf_target==4?pm:0),0,127);
    int live_ring=limit(ring_amount+(perf_target==6?pm:0),0,127);
    int wobble=sine(lp+(uint32_t)v*0x456789abu)*drift/32768;
    uint32_t step=inc+(int32_t)(inc>>10)*wobble/2;
    uint32_t step_a=step+(e==ENGINE_FUSION?(step>>11)*detune_a:0);
    uint32_t step2=step+(step>>11)*(e==ENGINE_FUSION?detune_b:detune);
    if(e==ENGINE_FUSION&&lfo2[3]==3)step2+=(int32_t)(inc>>12)*mod2;
    if(e==ENGINE_FUSION){step_a+=(int32_t)(inc>>10)*(sine(lp+0x20000000u)*source_drift[0]/32768)/2;step2+=(int32_t)(inc>>10)*(sine(lp+0x90000000u)*source_drift[1]/32768)/2;}
    int target=gate*sustain/127*256;
    int aq=voice[v].amp_q, me=voice[v].mod_env, mbe=voice[v].mod_env_b, f2=voice[v].filter2,f3=voice[v].filter3,f4=voice[v].filter4;gate*=256;
    uint32_t base_step=step,base_a=step_a,base_b=step2;
    int use_wa=!p_amt&&(e==ENGINE_TABLE||(e==ENGINE_FUSION&&src_a==4)),use_wb=!p_amt&&e==ENGINE_FUSION&&src_b==4;wt_plan wa,wb;
    if(use_wa)wt_prepare(&wa,0,pos_a,step_a,e==ENGINE_TABLE);if(use_wb)wt_prepare(&wb,1,pos_b,step2,0);
    int mi_base=limit(idx+mx[1]+(perf_dst==1?pm:0),0,127),mb_base=limit(idx_b+mx[1]+(perf_dst==1?pm:0),0,127);
    int vel_scale=50+voice[v].velocity,mi_prev=-1,mb_prev=-1,mi=0,mb=0;
    int cf=coef,cf_prev=-1,cf_dynamic=mx[0]||f_amt||(pm&&perf_dst==0);
    int stage=voice[v].stage,mstage=voice[v].mod_stage,mbstage=voice[v].mod_stage_b,fstage=voice[v].filter_stage;
    uint32_t subphase=voice[v].subphase,phase3=voice[v].phase3,off_a=voice[v].wt_offset[0],off_b=voice[v].wt_offset[1];
    int wt_ua=wt_unison[0],wt_ub=wt_unison[1];
    int live_mix=limit(mix+mx[3]+(perf_dst==2?pm:0),0,127);
    int ratios[3]={4096,4096,4096};if(e==ENGINE_VA&&deep[0])for(int j=0;j<3;j++){int q=deep[2+j*4]-24,c=pulse_detail[j];uint32_t a=note_inc(60+q),b=note_inc(60+q+(c<0?-1:1));int64_t hz=(int64_t)a+native_sdiv(((int64_t)b-a)*(c<0?-c:c),100);ratios[j]=(int)(native_udiv((uint64_t)hz*4096,note_inc(60)));}
    uint32_t deep_inc[3]={0,0,0};int deep_mode=e==ENGINE_VA&&deep[0];
    if(deep_mode&&!p_amt)for(int j=0;j<3;j++)deep_inc[j]=deep_step(step,ratios[j]);
    int fe=voice[v].filter_env,pe=voice[v].pitch_env;
    /* Stable ORBIT voice: the common pad sustain case. Keep filter history,
     * feedback and phases exactly; bypass the generic multi-engine loop only
     * when all relevant envelopes/controls are stationary. */
    if(e==ENGINE_FM && gate && stage && aq==target && mstage && me==mt && !p_amt && !op_enabled && !cf_dynamic && f_type<6 && !live_drive && !(pm&&perf_dst==3)){
      amp=aq>>8;mi=mi_base*(me>>8)/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);
      int32_t hist=voice[v].feedback[0];
      for(uint32_t i=0;i<frames;i++){
        ph+=step_a;
        int s=fm_cached_plain(ph,mi,&hist,&fc[0]);
        int input=limit(s+(live_res?(f-f2)*live_res/90:0),-65535,65535);
        f+=((input-f)*cf)>>10;f2+=((f-f2)*cf)>>10;
        switch(f_type){case 1:s-=f;break;case 2:s=f-f2;break;case 3:s=s-f+f2;break;case 4:s=f;break;case 5:break;default:s=f2;break;}
        s=safe_pcm(s);s=(s*amp)>>15;s=limit(s*gain/64,-8191,8191);
        out[2*i]+=s;out[2*i+1]+=s;last_s=s;
      }
      voice[v].feedback[0]=hist;
      /* Pitch-envelope state also decays when its depth is zero. */
      ph2+=step2*frames;subphase+=(step/2)*frames;
      {uint32_t decay_total=(uint32_t)pd*frames;pe=(uint32_t)pe>decay_total?pe-(int)decay_total:0;}
    }else if(e==ENGINE_FM&&!p_amt){
      /* FM-only loop removes per-sample dispatch and inactive engine work.
       * The generic loop remains the reference path for pitch sweeps. */
      int32_t hist=voice[v].feedback[0];
      int stable=gate && stage && aq==target && mstage && me==mt;
      if(stable){amp=aq>>8;mi=mi_base*(me>>8)/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);}
      int op_target[6];unsigned op_mask=0;
      if(op_enabled)for(int j=0;j<6;j++){op_target[j]=(127-op_adsr[j][2])*15360;if(op_adsr[j][0]|op_adsr[j][1]|op_adsr[j][2]|op_adsr[j][3])op_mask|=1u<<j;}
      for(uint32_t i=0;i<frames;i++){
        if(f_amt){if(!gate)fe=fe>fr?fe-fr:0;else if(!fstage){fe+=fa;if(fe>=1950720){fe=1950720;fstage=1;}}else if(fe>ft)fe=fe-fd<ft?ft:fe-fd;else if(fe<ft)fe=fe+fd>ft?ft:fe+fd;}
        if(!stable){
          if(!gate)aq=aq>r_step?aq-r_step:0;
          else if(!stage){aq+=a_step;if(aq>=gate){aq=gate;stage=1;}}
          else if(aq>target)aq=aq-d_step<target?target:aq-d_step;
          else if(aq<target)aq=aq+d_step>target?target:aq+d_step;
          amp=aq>>8;
          if(!gate)me=me>mr?me-mr:0;
          else if(!mstage){me+=ma;if(me>=1950720){me=1950720;mstage=1;}}
          else if(me>mt)me=me-md<mt?mt:me-md;
          else if(me<mt)me=me+md>mt?mt:me+md;
          int q=me>>8;if(q!=mi_prev){mi_prev=q;mi=mi_base*q/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);}
          stable=gate && stage && aq==target && mstage && me==mt;
        }
        ph+=step_a;
        if(op_enabled&&!(i&15u))for(int j=0;j<6;j++){
          int q=voice[v].op_env[j],t=op_target[j];
          if(!(op_mask&(1u<<j)))q=1950720;
          else if(!gate)q=q>op_steps[j][2]?q-op_steps[j][2]:0;
          else if(!voice[v].op_stage[j]){q+=op_steps[j][0];if(q>=1950720){q=1950720;voice[v].op_stage[j]=1;}}
          else if(q>t)q=q-op_steps[j][1]<t?t:q-op_steps[j][1];else if(q<t)q=q+op_steps[j][1]>t?t:q+op_steps[j][1];
          voice[v].op_env[j]=q;
        }
        int s=op_enabled?fm_cached_env(ph,mi,&hist,&fc[0],voice[v].op_env):fm_cached_plain(ph,mi,&hist,&fc[0]);
        if(cf_dynamic){int q=f_amt?(fe>>8):0;if(q!=cf_prev){cf_prev=q;int c=limit(cutoff+mx[0]+f_amt*q/7620+(perf_dst==0?pm:0),0,127);cf=12+c*c/16;}}
        int input,live_cf=cf;
        if(f_type>=6){int x=limit(s-f4*live_res/32,-131072,131072);int ax=x<0?-x:x;input=x*8192/(8192+ax/8);live_cf=limit(live_cf,8,760);}
        else input=limit(s+(live_res?(f-f2)*live_res/90:0),-65535,65535);
        f+=((input-f)*live_cf)>>10;f2+=((f-f2)*live_cf)>>10;
        if(f_type>=6){f3+=((f2-f3)*live_cf)>>10;f4+=((f3-f4)*live_cf)>>10;}
        switch(f_type){case 6:s=f4;break;case 7:s=(f-f3)*2;break;case 1:s-=f;break;case 2:s=f-f2;break;case 3:s=s-f+f2;break;case 4:s=f;break;case 5:break;default:s=f2;break;}
        if(live_drive){int x=s*(127+live_drive*3)/127;int ax=x<0?-x:x;if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;}else s=safe_pcm(s);
        if(pm&&perf_dst==3){int x=s*(127+pm*3)/127;int ax=x<0?-x:x;if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;}
        s=(s*amp)>>15;s=limit(s*gain/64,-8191,8191);
        out[2*i]+=s;out[2*i+1]+=s;last_s=s;
      }
      voice[v].feedback[0]=hist;
      ph2+=step2*frames;subphase+=(step/2)*frames;
      {uint32_t decay_total=(uint32_t)pd*frames;pe=(uint32_t)pe>decay_total?pe-(int)decay_total:0;}
    }else if(e==ENGINE_FUSION&&!p_amt){
      int32_t hist_a=voice[v].feedback[0],hist_b=voice[v].feedback[1];
      int lp_a=voice[v].source_lp[0],lp_b=voice[v].source_lp[1];
      int cross_a=voice[v].cross_prev[0],cross_b=voice[v].cross_prev[1];
      int cross_ab=cross[0],cross_ba=cross[1],cross_am=cross[2],cross_damp=cross[3];
      int st_a=source_tone[0],st_b=source_tone[1],tone_a=12+st_a*st_a/16,tone_b=12+st_b*st_b/16;
      int filter_a=st_a<127,filter_b=st_b<127;
      int stable=gate&&stage&&aq==target&&mstage&&me==mt&&mbstage&&mbe==bt;
      if(stable){amp=aq>>8;mi=mi_base*(me>>8)/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);mb=mb_base*(mbe>>8)/7620;if(mb)mb=limit(mb*vel_scale/150,0,127);}
      /* ECO keeps phase, pitch and main envelopes at 44.1kHz; only the
       * nonlinear source pair and its local history run every second sample. */
      int eco=fusion_economy,previous=voice[v].fusion_sample,current=previous;unsigned parity=voice[v].fusion_parity;
      for(uint32_t i=0;i<frames;i++){
        if(f_amt){if(!gate)fe=fe>fr?fe-fr:0;else if(!fstage){fe+=fa;if(fe>=1950720){fe=1950720;fstage=1;}}else if(fe>ft)fe=fe-fd<ft?ft:fe-fd;else if(fe<ft)fe=fe+fd>ft?ft:fe+fd;}
        if(!stable){
          if(!gate)aq=aq>r_step?aq-r_step:0;else if(!stage){aq+=a_step;if(aq>=gate){aq=gate;stage=1;}}else if(aq>target)aq=aq-d_step<target?target:aq-d_step;else if(aq<target)aq=aq+d_step>target?target:aq+d_step;
          amp=aq>>8;
          if(!gate)me=me>mr?me-mr:0;else if(!mstage){me+=ma;if(me>=1950720){me=1950720;mstage=1;}}else if(me>mt)me=me-md<mt?mt:me-md;else if(me<mt)me=me+md>mt?mt:me+md;
          if(!gate)mbe=mbe>br?mbe-br:0;else if(!mbstage){mbe+=ba;if(mbe>=1950720){mbe=1950720;mbstage=1;}}else if(mbe>bt)mbe=mbe-bd<bt?bt:mbe-bd;else if(mbe<bt)mbe=mbe+bd>bt?bt:mbe+bd;
          if(src_a==0){int q=me>>8;if(q!=mi_prev){mi_prev=q;mi=mi_base*q/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);}}
          if(src_b==0){int q=mbe>>8;if(q!=mb_prev){mb_prev=q;mb=mb_base*q/7620;if(mb)mb=limit(mb*vel_scale/150,0,127);}}
          stable=gate&&stage&&aq==target&&mstage&&me==mt&&mbstage&&mbe==bt;
        }
        ph+=step_a;ph2+=step2;
        if(src_a==4)off_a+=(step_a>>13)*wt_ua;if(src_b==4)off_b+=(step2>>13)*wt_ub;
        int s;
        if(!eco||!(parity&1u)){
        uint32_t pa=ph+(uint32_t)(cross_b*cross_ba)*128u;
        uint32_t pb=ph2+(uint32_t)(cross_a*cross_ab)*128u;
        int x=src_a==0?fm_cached_plain(pa,mi,&hist_a,&fc[0]):src_a==4?(use_wa?wt_read_plan(pa,off_a,&wa):wt_audio(pa,0,pos_a,off_a,step_a)):source_audio(src_a,pa,step_a,fm_ratio,mi,&hist_a,0,&voice[v].noise[0],&voice[v].noise_lp[0],lfo_dest==3?mod:0);
        int y=src_b==0?fm_cached_plain(pb,mb,&hist_b,&fc[1]):src_b==4?(use_wb?wt_read_plan(pb,off_b,&wb):wt_audio(pb,1,pos_b,off_b,step2)):source_audio(src_b,pb,step2,ratio_b,mb,&hist_b,1,&voice[v].noise[1],&voice[v].noise_lp[1],(lfo_dest==3?mod:0)+table_b_mod);
        if(src_a==6&&noise_type[0]==3)x=dust_resonate(x,ph,&voice[v].dust_i[0],&voice[v].dust_q[0],noise_color[0]);
        if(src_b==6&&noise_type[1]==3)y=dust_resonate(y,ph2,&voice[v].dust_i[1],&voice[v].dust_q[1],noise_color[1]);
        if(cross_ab||cross_ba||cross_am){int c=128-cross_damp;cross_a+=(safe_pcm(x)-cross_a)*c/128;cross_b+=(safe_pcm(y)-cross_b)*c/128;if(cross_am){int m=safe_pcm(x)+32768;y=y*(127-cross_am+(m/512)*cross_am/127)/127;}}
        lp_a+=((x-lp_a)*tone_a)>>10;lp_b+=((y-lp_b)*tone_b)>>10;
        if(filter_a)x=lp_a;if(filter_b)y=lp_b;
        s=fm_div127(x*(127-live_mix)+y*live_mix);
        if(live_ring){int ring=(x*y)/32768;s=fm_div127(s*(127-live_ring)+ring*live_ring);}
          if(eco){current=s;s=(previous+current)/2;previous=current;}else previous=current=s;
        }else s=current;
        parity++;
        if(cf_dynamic){int q=f_amt?(fe>>8):0;if(q!=cf_prev){cf_prev=q;int c=limit(cutoff+mx[0]+f_amt*q/7620+(perf_dst==0?pm:0),0,127);cf=12+c*c/16;}}
        int input,live_cf=cf;
        if(f_type>=6){int x=limit(s-f4*live_res/32,-131072,131072);int ax=x<0?-x:x;input=x*8192/(8192+ax/8);live_cf=limit(live_cf,8,760);}
        else input=limit(s+(live_res?(f-f2)*live_res/90:0),-65535,65535);
        f+=((input-f)*live_cf)>>10;f2+=((f-f2)*live_cf)>>10;
        if(f_type>=6){f3+=((f2-f3)*live_cf)>>10;f4+=((f3-f4)*live_cf)>>10;}
        switch(f_type){case 6:s=f4;break;case 7:s=(f-f3)*2;break;case 1:s-=f;break;case 2:s=f-f2;break;case 3:s=s-f+f2;break;case 4:s=f;break;case 5:break;default:s=f2;break;}
        if(live_drive){int x=s*(127+live_drive*3)/127;int ax=x<0?-x:x;if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;}else s=safe_pcm(s);
        if(pm&&perf_dst==3){int x=s*(127+pm*3)/127;int ax=x<0?-x:x;if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;}
        s=(s*amp)>>15;s=limit(s*gain/64,-8191,8191);
        out[2*i]+=s;out[2*i+1]+=s;last_s=s;
      }
      voice[v].feedback[0]=hist_a;voice[v].feedback[1]=hist_b;
      voice[v].source_lp[0]=lp_a;voice[v].source_lp[1]=lp_b;voice[v].cross_prev[0]=cross_a;voice[v].cross_prev[1]=cross_b;
      voice[v].fusion_sample=previous;voice[v].fusion_parity=parity;
      subphase+=(step/2)*frames;
      {uint32_t decay_total=(uint32_t)pd*frames;pe=(uint32_t)pe>decay_total?pe-(int)decay_total:0;}
    }else for(uint32_t i=0;i<frames;i++){
      if(f_amt){if(!gate)fe=fe>fr?fe-fr:0;else if(!fstage){fe+=fa;if(fe>=1950720){fe=1950720;fstage=1;}}else if(fe>ft)fe=fe-fd<ft?ft:fe-fd;else if(fe<ft)fe=fe+fd>ft?ft:fe+fd;}
      if(p_amt&&pe){int ratio=4096+pitch_delta*(pe>>8)/7620;uint64_t q=(uint64_t)base_step*ratio>>12,qa=(uint64_t)base_a*ratio>>12,qb=(uint64_t)base_b*ratio>>12;step=q>0x7fffffffu?0x7fffffffu:(uint32_t)q;step_a=qa>0x7fffffffu?0x7fffffffu:(uint32_t)qa;step2=qb>0x7fffffffu?0x7fffffffu:(uint32_t)qb;}else if(p_amt){step=base_step>0x7fffffffu?0x7fffffffu:base_step;step_a=base_a>0x7fffffffu?0x7fffffffu:base_a;step2=base_b>0x7fffffffu?0x7fffffffu:base_b;}
      pe=pe>pd?pe-pd:0;
      if(!gate){aq=aq>r_step?aq-r_step:0;}
      else if(stage==0){aq+=a_step;if(aq>=gate){aq=gate;stage=1;}}
      else if(aq>target){aq=aq-d_step<target?target:aq-d_step;}
      else if(aq<target){aq=aq+d_step>target?target:aq+d_step;}
      amp=aq>>8;
      if(deep_mode){if(p_amt)for(int j=0;j<3;j++)deep_inc[j]=deep_step(step,ratios[j]);ph+=deep_inc[0];ph2+=deep_inc[1];phase3+=deep_inc[2];}else{ph+=step_a;ph2+=step2;if(e==ENGINE_VA)phase3+=step-(step>>11)*detune;}subphase+=step/2;
      
      if(!gate)me=me>mr?me-mr:0;else if(!mstage){me+=ma;if(me>=1950720){me=1950720;mstage=1;}}else if(me>mt)me=me-md<mt?mt:me-md;else if(me<mt)me=me+md>mt?mt:me+md;
      if(e==ENGINE_FUSION){if(!gate)mbe=mbe>br?mbe-br:0;else if(!mbstage){mbe+=ba;if(mbe>=1950720){mbe=1950720;mbstage=1;}}else if(mbe>bt)mbe=mbe-bd<bt?bt:mbe-bd;else if(mbe<bt)mbe=mbe+bd>bt?bt:mbe+bd;}
      if(e==ENGINE_FM||(e==ENGINE_FUSION&&src_a==0)){int q=me>>8;if(q!=mi_prev){mi_prev=q;mi=mi_base*q/7620;if(mi)mi=limit(mi*vel_scale/150,0,127);}}
      if(e==ENGINE_FUSION&&src_b==0){int q=mbe>>8;if(q!=mb_prev){mb_prev=q;mb=mb_base*q/7620;if(mb)mb=limit(mb*vel_scale/150,0,127);}}
      int32_t s;
      if(e==ENGINE_TABLE||(e==ENGINE_FUSION&&src_a==4))off_a+=(step_a>>13)*wt_ua;
      if(e==ENGINE_FUSION&&src_b==4)off_b+=(step2>>13)*wt_ub;
      if(e==ENGINE_FM){
        if(op_enabled&&!(i&15)){for(int j=0;j<6;j++){int q=voice[v].op_env[j],target=(127-op_adsr[j][2])*15360;
          if(!(op_adsr[j][0]|op_adsr[j][1]|op_adsr[j][2]|op_adsr[j][3]))q=1950720;
          else if(!gate)q=q>op_steps[j][2]?q-op_steps[j][2]:0;
          else if(!voice[v].op_stage[j]){q+=op_steps[j][0];if(q>=1950720){q=1950720;voice[v].op_stage[j]=1;}}
          else if(q>target)q=q-op_steps[j][1]<target?target:q-op_steps[j][1];else if(q<target)q=q+op_steps[j][1]>target?target:q+op_steps[j][1];voice[v].op_env[j]=q;}}
        s=op_enabled?fm_cached_env(ph,mi,&voice[v].feedback[0],&fc[0],voice[v].op_env):fm_cached_plain(ph,mi,&voice[v].feedback[0],&fc[0]);
      }
      else if(deep_mode){uint32_t p[]={ph,ph2,phase3};int sum=0,levels=0;for(int j=0;j<3;j++){int b=1+j*4,l=deep[b+2];if(l){sum+=deep_wave(p[j],deep_inc[j],deep[b],limit(deep[b+3]+lv2*pulse_detail[4+j]/32768,0,127))*l;levels+=l;}}int u=sum/(levels>127?levels:127);int submix=limit(sub+pulse_detail[3],0,127);s=(u*(127-submix)+sine(subphase)*submix)/127;if(pulse_detail[7])s=pcm_clip(s+s*pulse_detail[7]/127);}
      else if(e==ENGINE_VA){int x=0,y=0;if(sh<4&&sh!=2){x=analog_clean(ph,step,sh);y=analog_clean(ph2,step2,sh);}if(sh==2){uint32_t duty=(uint32_t)(16+pulse_width*96/127)<<25;x=(ph<duty?22000:-22000)+(blep(ph,step)-blep(ph-duty,step))*22000/32768;y=(ph2<duty?22000:-22000)+(blep(ph2,step2)-blep(ph2-duty,step2))*22000/32768;}uint32_t st3=step-(step>>11)*detune,p3=phase3;int z=0;if(detune&&sh<4&&sh!=2)z=analog_clean(p3,st3,sh);if(detune&&sh==2){uint32_t duty=(uint32_t)(16+pulse_width*96/127)<<25;z=(p3<duty?22000:-22000)+(blep(p3,st3)-blep(p3-duty,st3))*22000/32768;}if(sh==4){x=(sine(ph)*2+sine(ph*2u)*pulse_width/64)/4;y=(sine(ph2)*2+sine(ph2*2u)*pulse_width/64)/4;if(detune)z=(sine(p3)*2+sine(p3*2u)*pulse_width/64)/4;}if(sh==5){x=sine(ph+(uint32_t)sine(ph)*(uint32_t)pulse_width*256u);y=sine(ph2+(uint32_t)sine(ph2)*(uint32_t)pulse_width*256u);if(detune)z=sine(p3+(uint32_t)sine(p3)*(uint32_t)pulse_width*256u);}if(sh==7){x=sync_clean(ph,step,pulse_width);y=sync_clean(ph2,step2,pulse_width);if(detune)z=sync_clean(p3,st3,pulse_width);}else if(sh>=6){x=extra_wave(ph,sh,pulse_width);y=extra_wave(ph2,sh,pulse_width);if(detune)z=extra_wave(p3,sh,pulse_width);}int u=detune?(2*x+y+z)/4:(x+y)/2;s=(u*(127-sub)+sine(subphase)*sub)/127;}
      else if(e==ENGINE_FUSION){
        uint32_t pa=ph+(uint32_t)(voice[v].cross_prev[1]*cross[1])*128u;
        uint32_t pb=ph2+(uint32_t)(voice[v].cross_prev[0]*cross[0])*128u;
        int x=src_a==0?fm_cached_plain(pa,mi,&voice[v].feedback[0],&fc[0]):src_a==4?(use_wa?wt_read_plan(pa,off_a,&wa):wt_audio(pa,0,pos_a,off_a,step_a)):source_audio(src_a,pa,step_a,fm_ratio,mi,&voice[v].feedback[0],0,&voice[v].noise[0],&voice[v].noise_lp[0],lfo_dest==3?mod:0);
        int y=src_b==0?fm_cached_plain(pb,mb,&voice[v].feedback[1],&fc[1]):src_b==4?(use_wb?wt_read_plan(pb,off_b,&wb):wt_audio(pb,1,pos_b,off_b,step2)):source_audio(src_b,pb,step2,ratio_b,mb,&voice[v].feedback[1],1,&voice[v].noise[1],&voice[v].noise_lp[1],(lfo_dest==3?mod:0)+table_b_mod);
        if(src_a==6&&noise_type[0]==3)x=dust_resonate(x,ph,&voice[v].dust_i[0],&voice[v].dust_q[0],noise_color[0]);
        if(src_b==6&&noise_type[1]==3)y=dust_resonate(y,ph2,&voice[v].dust_i[1],&voice[v].dust_q[1],noise_color[1]);
        if(cross[0]||cross[1]||cross[2]){int c=128-cross[3];voice[v].cross_prev[0]+=(pcm_clip(x)-voice[v].cross_prev[0])*c/128;voice[v].cross_prev[1]+=(pcm_clip(y)-voice[v].cross_prev[1])*c/128;if(cross[2]){int m=pcm_clip(x)+32768;y=y*(127-cross[2]+(m/512)*cross[2]/127)/127;}}
        int st[2]={source_tone[0],source_tone[1]}, samples[2]={x,y};
        for(int j=0;j<2;j++){int c=12+st[j]*st[j]/16;voice[v].source_lp[j]+=((samples[j]-voice[v].source_lp[j])*c)>>10;if(st[j]<127)samples[j]=voice[v].source_lp[j];}
        s=(samples[0]*(127-live_mix)+samples[1]*live_mix)/127;
        if(live_ring){int ring=(samples[0]*samples[1])/32768;s=(s*(127-live_ring)+ring*live_ring)/127;}
      }
      else if(e==ENGINE_TABLE)s=use_wa?wt_read_plan(ph,off_a,&wa):wt_audio(ph,0,pos_a,off_a,step_a);
      else if(e==ENGINE_FOLD&&mx[5])s=fold_sample(ph,limit(fold_amount[0]+mx[5],0,127),fold_bias[0]);
      else s=source_audio(e==ENGINE_FOLD?5:6,ph,step,fm_ratio,mi,0,0,&voice[v].noise[0],&voice[v].noise_lp[0],lfo_dest==3?mod:0);
      if(e==ENGINE_NOISE&&noise_type[0]==3)s=dust_resonate(s,ph,&voice[v].dust_i[0],&voice[v].dust_q[0],noise_color[0]);
      if(e==ENGINE_FOLD&&deep[13]){int x=deep_wave(ph,step,deep[14],pwm);int g=limit(deep[15]+mx[5]+(me>>8)*deep[17]/7620,0,127);if(fold_detail[0])x=(x*(127-fold_detail[0])+sine(ph*2u)*fold_detail[0])/127;
      if(fold_detail[1])x=(x*(127-fold_detail[1])+sine(ph*3u)*fold_detail[1])/127;
      if(fold_detail[2])x=pcm_clip(x+((int)(((int64_t)x*x)>>15))*fold_detail[2]/127);
      if(fold_detail[3])x=pcm_clip(x+x*fold_detail[3]/127);
      g=limit(g+lv2*fold_detail[4]/32768+(aq>>8)*fold_detail[5]/7620,0,127);
      int bias=limit(deep[16]-64+lv2*fold_detail[6]/32768,-127,127);
      int q=deep_fold(x,deep[13],g,bias);
      if(fold_detail[7])q=(q*(127-fold_detail[7])+deep_fold(x,deep[13],g/2,-bias)*fold_detail[7])/127;
      if(fold_detail[8])q=(q*(127-fold_detail[8])+sine(ph)*fold_detail[8])/127;
      if(fold_detail[9])q=(q*(127-fold_detail[9])+sine(subphase)*fold_detail[9])/127;
      if(fold_detail[10])q=pcm_clip(q+q*fold_detail[10]/127);
      if(fold_detail[11])q=(q*(127-fold_detail[11])+x*fold_detail[11])/127;s=(s*(127-deep[18])+q*deep[18])/127;}
      if(e==ENGINE_NOISE&&(deep[19]||deep[22])){int q=dust_resonate(s,ph*(uint32_t)(1+deep[20]),&voice[v].dust_i[1],&voice[v].dust_q[1],deep[21]);s=(s*(127-deep[19])+q*deep[19])/127;if(deep[22]){int m=(sine(ph*(uint32_t)(1+deep[23]))+32768)/512;s=s*(127-deep[22]+m*deep[22]/127)/127;}}
      if(e==ENGINE_NOISE){
        if(dust_detail[0]){int q=dust_resonate(s,ph*(uint32_t)(1+dust_detail[1]),&voice[v].dust_i[2],&voice[v].dust_q[2],dust_detail[2]);s=(s*(127-dust_detail[0])+q*dust_detail[0])/127;}
        if(dust_detail[3]){int q=dust_resonate(s,ph*(uint32_t)(1+dust_detail[4]),&voice[v].dust_i[3],&voice[v].dust_q[3],dust_detail[5]);s=(s*(127-dust_detail[3])+q*dust_detail[3])/127;}
        if(dust_detail[6]){int m=limit((sine(lp*(uint32_t)(1+dust_detail[7]))+32768)/512,0,127);s=s*(127-dust_detail[6]+m*dust_detail[6]/127)/127;}
        if(dust_detail[8]){int m=(voice[v].noise[0]>>24)&127;if(m<dust_detail[8])s=0;}
        if(dust_detail[9]){voice[v].dust_tone+=(s-voice[v].dust_tone)*(128-dust_detail[9])/128;s=voice[v].dust_tone;}
        if(dust_detail[10])s=(s*(127-dust_detail[10])+sine(ph)*dust_detail[10])/127;
        if(dust_detail[11])s=pcm_clip(s+s*dust_detail[11]/127);
      }
      if(cf_dynamic){int q=f_amt?(fe>>8):0;if(q!=cf_prev){cf_prev=q;int c=limit(cutoff+mx[0]+f_amt*q/7620+(perf_dst==0?pm:0),0,127);cf=12+c*c/16;}}
      int live_cf=e==ENGINE_NOISE?limit(cf+wobble*2,8,1020):cf;
      /* two stable one-pole stages, bounded resonance feedback and drive */
      int input=limit(s+(f-f2)*live_res/90,-65535,65535);
      if(f_type>=6){ /* bounded nonlinear four-pole ladder-inspired modes */
        int x=limit(s-f4*live_res/32,-131072,131072);
        int ax=x<0?-x:x; input=x*8192/(8192+ax/8); /* bounded input soft saturation */
        live_cf=limit(live_cf,8,760);
      }
      f+=((input-f)*live_cf)>>10; f2+=((f-f2)*live_cf)>>10;
      if(f_type>=6){f3+=((f2-f3)*live_cf)>>10;f4+=((f3-f4)*live_cf)>>10;}
      switch(f_type){case 6:s=f4;break;case 7:s=(f-f3)*2;break;case 1:s-=f;break;case 2:s=f-f2;break;case 3:s=s-f+f2;break;case 4:s=f;break;case 5:break;default:s=f2;break;}
      if(live_drive){int x=s*(127+live_drive*3)/127;int ax=x<0?-x:x; /* continuous soft knee above half scale */
        if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;
      }else s=safe_pcm(s);
      if(pm&&perf_dst==3){int x=s*(127+pm*3)/127;int ax=x<0?-x:x;if(ax>16384){int z=ax-16384;ax=32767-(16383*16383)/(16383+z);}s=x<0?-ax:ax;}
      s=(s*amp)>>15;
      s=limit(s*gain/64,-8191,8191);
      out[i*2]+=s;out[i*2+1]+=s;last_s=s;
    }
    /* Fade a held scalar from the old voice, not a fifth oscillator. */
    unsigned left=voice[v].steal_left;int tail=voice[v].steal_tail;
    for(uint32_t i=0;i<frames&&left;i++,left--){int z=tail*(int)left/128;out[2*i]+=z;out[2*i+1]+=z;if(i+1==frames)last_s+=z;}
    voice[v].steal_left=left;voice[v].last_sample=last_s;
    voice[v].stage=stage;voice[v].mod_stage=mstage;voice[v].mod_stage_b=mbstage;voice[v].filter_stage=fstage;voice[v].phase3=phase3;voice[v].subphase=subphase;voice[v].wt_offset[0]=off_a;voice[v].wt_offset[1]=off_b;voice[v].filter_env=fe;voice[v].pitch_env=pe;voice[v].phase=ph;voice[v].phase2=ph2;voice[v].amp=amp;voice[v].amp_q=aq;voice[v].filtered=f;voice[v].filter2=f2;voice[v].filter3=f3;voice[v].filter4=f4;voice[v].mod_env=me;voice[v].mod_env_b=mbe;
  }
  diag_voices=sounding;
  uint32_t stage_mid=micros();
  decay_process(out,frames);
  uint32_t stage_end=micros();
  if(stage_mid>=stage_start&&stage_end>=stage_mid){diag_synth_us=stage_mid-stage_start;diag_fx_us=stage_end-stage_mid;}
  unsigned peak=0;
  for(uint32_t i=0;i<frames;i++){int a=out[i*2],b=out[i*2+1];unsigned pa=a<0?-a:a,pb=b<0?-b:b;if(pa>peak)peak=pa;if(pb>peak)peak=pb;}
  unsigned pos=scope_pos;for(uint32_t i=frames>128?frames-128:0;i<frames;i++)scope[(pos+i)&127]=(int16_t)safe_pcm(out[i*2]);scope_pos=pos+frames;
  if(peak>diag_peak)diag_peak=peak;
}

/* ---- notes */
static void note_on_kind(int note, int velocity, int generated) {
  int pick=-1, same=0;
  /* Retrigger the matching note; otherwise prefer a free slot, then the
   * quietest released/pedal-held voice, then the oldest held note. */
  for(int v=0;v<VOICES;v++)if(voice[v].note==note&&voice[v].generated==generated&&voice[v].gate&&!voice[v].sustained){pick=v;same=1;break;}
  if(pick<0)for(int v=0;v<VOICES;v++)if(!voice[v].gate&&!voice[v].amp_q&&!voice[v].steal_left){pick=v;break;}
  if(pick<0)for(int v=0;v<VOICES;v++)if(!voice[v].gate||voice[v].sustained){if(pick<0||voice[v].amp_q<voice[pick].amp_q||(voice[v].amp_q==voice[pick].amp_q&&voice_serial-voice[v].age>voice_serial-voice[pick].age))pick=v;}
  if(pick<0){pick=0;for(int v=1;v<VOICES;v++)if(voice_serial-voice[v].age>voice_serial-voice[pick].age)pick=v;}
  if(!same&&(voice[pick].gate||voice[pick].amp_q||voice[pick].steal_left)){
    diag_steals++;voice[pick].steal_tail=voice[pick].last_sample;voice[pick].steal_left=STEAL_FADE;
    voice[pick].amp=voice[pick].amp_q=0;voice[pick].filtered=voice[pick].filter2=0;
    voice[pick].feedback[0]=voice[pick].feedback[1]=0;
    voice[pick].noise_lp[0]=voice[pick].noise_lp[1]=0;
  }
  voice[pick].age=++voice_serial;
  voice[pick].sustained=0;voice[pick].velocity=(uint8_t)limit(velocity,1,127); voice[pick].note = (uint8_t)note; voice[pick].generated=generated;
  voice[pick].inc = note_inc(note);
  voice[pick].filter3=0;voice[pick].filter4=0;voice[pick].filter_env=0;voice[pick].filter_stage=0;voice[pick].pitch_env=1950720;
  voice[pick].wt_offset[0]=voice[pick].wt_offset[1]=0;voice[pick].phase3=voice[pick].phase;voice[pick].stage = 0;voice[pick].mod_stage=0;voice[pick].mod_env=0;voice[pick].mod_env_b=0;voice[pick].mod_stage_b=0;voice[pick].noise[0]=(uint32_t)(note+1)*1234567u;voice[pick].noise[1]=(uint32_t)(note+2)*7654321u;
  voice[pick].fusion_sample=0;voice[pick].fusion_parity=0;voice[pick].cross_prev[0]=voice[pick].cross_prev[1]=0;voice[pick].source_lp[0]=voice[pick].source_lp[1]=0;voice[pick].dust_tone=0;for(int j=0;j<4;j++){voice[pick].dust_i[j]=0;voice[pick].dust_q[j]=0;}
  for(int j=0;j<6;j++){voice[pick].op_env[j]=0;voice[pick].op_stage[j]=0;}
  voice[pick].gate = velocity * 60; /* 127 -> 7620: four voices fit within full scale */
}

static void note_on(int note,int velocity){note_on_kind(note,velocity,0);}
static void note_off_kind(int note,int generated) {
  for (int v = 0; v < VOICES; v++) {
    if (voice[v].note == note && voice[v].generated==generated) {
      if(generated>=2&&pedal[generated-2]&&voice[v].gate)voice[v].sustained=1;else {voice[v].gate=0;voice[v].sustained=0;}
    }
  }
}

static void note_off(int note){note_off_kind(note,0);}
/* CONSTELLATION: 16th-note patterns; timing on the 1 ms control loop. */
#define GEN_MAX 32
static const char *const gen_scales[]={"MAJOR","MINOR","DORIAN","PHRYGIAN","PENT MIN","HARM MIN","LYDIAN","WHOLE","CHROMATIC"};
static const char *const gen_roots[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *const gen_modes[]={"RIFF","ARP","MOTIF","EUCLID","EVOLVE"};
static const uint8_t scale_notes[8][7]={{0,2,4,5,7,9,11},{0,2,3,5,7,8,10},{0,2,3,5,7,9,10},{0,1,3,5,7,8,10},{0,3,5,7,10,0,0},{0,2,3,5,7,8,11},{0,2,4,6,7,9,11},{0,2,4,6,8,10,0}};
static const uint8_t scale_len[]={7,7,7,7,5,7,7,6,12};
static int gen_root=0,gen_scale=2,gen_density=75,gen_variation=20,gen_mode=0,gen_length=16,gen_bpm=120,gen_gate=65,gen_octaves=2,gen_page=0,gen_frozen=0;
static uint32_t arp_keys;
static uint8_t arp_phase; /* held-key arp phase independent of pattern length */
static int gen_step=-1,gen_note=-1,gen_active=0;
static uint32_t gen_seed=0x9b4a6231u,gen_due,gen_off;
static uint8_t gen_degree[GEN_MAX],gen_hit[GEN_MAX],gen_vel[GEN_MAX];
static unsigned gen_rand(unsigned n){gen_seed=rng(gen_seed);return gen_seed%n;}
static int gen_pitch(int i){int n=scale_len[gen_scale],d=gen_degree[i]%(n*gen_octaves);return 48+gen_root+12*(d/n)+(gen_scale==8?d%n:scale_notes[gen_scale][d%n]);}
static void gen_make(int mutate){int n=scale_len[gen_scale],max=n*gen_octaves;int count=(gen_density*gen_length+50)/100;int last=0;
 for(int i=0;i<gen_length;i++){
  if(mutate&&gen_rand(100)>=(unsigned)gen_variation)continue;
  int degree=0,hit=1;
  if(gen_mode==1){int chord[]={0,2,4,6};degree=(i/4)*n+chord[i%4];}
  else if(gen_mode==2&&i>=4){
   /* Four-step call/response: preserve rhythm, vary contour and resolve. */
   int phrase=i/4,offset=(phrase%4==1?2:phrase%4==2?-1:0);
   degree=limit((int)gen_degree[i%4]+offset,0,max-1);hit=gen_hit[i%4];
   if(i==gen_length-1){degree=0;hit=1;}
  }
  else {degree=i==0?0:limit(last+(int)gen_rand(7)-3,0,max-1);hit=(i==0||gen_rand(100)<(unsigned)gen_density);}
  if(gen_mode==3){int pulses=limit(count,1,gen_length);hit=((i*pulses)%gen_length)<pulses;}
  if(gen_mode==1)hit=(i==0||gen_rand(100)<(unsigned)gen_density);
  gen_degree[i]=degree%max;gen_hit[i]=hit;gen_vel[i]=i%4==0?110:78+gen_rand(25);last=degree;
 }
 gen_hit[0]=1;
}
/* FLOW: immutable snapshots of generated patterns; editing the generator never changes a saved riff. */
#define FLOW_SLOTS 8
#define FLOW_MAX 8
typedef struct {uint8_t length,gate,pitch[GEN_MAX],hit[GEN_MAX],vel[GEN_MAX];} flow_pattern;
static flow_pattern flow_slots[FLOW_SLOTS];
static uint8_t flow_order[FLOW_MAX],flow_repeat[FLOW_MAX]={1,1,1,1,1,1,1,1};
static int flow_length=1,flow_cursor=0,flow_active=0,flow_pos=0,flow_pass=0;
/* STEP edits the selected FLOW slot in place, keeping the RC28 storage format.
 * First recorded note replaces the previous pattern; an empty REC session does not erase it. */
static int step_view=1,step_cursor=0,step_record=0,step_started=0;
/* Per-slot harmonic metadata; serialized in unused high bits of hit bytes. */
static uint8_t slot_scale[FLOW_SLOTS],slot_root[FLOW_SLOTS];
static uint8_t slot_root_set[FLOW_SLOTS];
static int8_t slot_octave[FLOW_SLOTS];
#define STEP_SLOT (flow_order[flow_cursor])
#define step_lock (slot_scale[STEP_SLOT])
static int slot_root_value(int slot){return slot_root_set[slot]?slot_root[slot]:gen_root;}
static int step_allowed_at(int pitch,int slot){int lock=slot_scale[slot];if(!lock)return 1;int pc=(pitch-slot_root_value(slot)+12)%12;for(int j=0;j<scale_len[lock-1];j++)if(pc==scale_notes[lock-1][j])return 1;return 0;}
static int slot_quantize(int pitch,int slot){if(step_allowed_at(pitch,slot))return pitch;for(int d=1;d<12;d++){if(pitch-d>=0&&step_allowed_at(pitch-d,slot))return pitch-d;if(pitch+d<=127&&step_allowed_at(pitch+d,slot))return pitch+d;}return pitch;}
static int slot_play_pitch(int pitch,int slot){return limit(slot_quantize(pitch,slot)+12*slot_octave[slot],0,127);}
static int step_allowed(int pitch){return step_allowed_at(pitch,STEP_SLOT);}
static int step_quantize(int pitch){return slot_quantize(pitch,STEP_SLOT);}
static int step_move_note(int pitch,int delta){if(!step_lock)return limit(pitch+delta,0,127);int dir=delta>0?1:-1;int count=limit(delta>0?delta:-delta,0,127);while(count--){int n=pitch+dir;while(n>=0&&n<=127&&!step_allowed(n))n+=dir;if(n<0||n>127)break;pitch=n;}return pitch;}
static uint8_t groove_swing, groove_phase, groove_offset;
/* Probability is stored as chance of skipping: zero is the legacy 100% default.
 * Keep the existing session size and harmonic metadata. For steps 0..3, encode
 * seven bits each in the unused high bits of pitch[0..27]; other steps use hit.
 */
static uint8_t step_skip[FLOW_SLOTS][GEN_MAX], groove_slot, groove_step;
static uint32_t probability_seed=0x9e3779b9u;
static void probability_pack(flow_pattern *p,int slot){
 for(int j=4;j<GEN_MAX;j++)p->hit[j]=(p->hit[j]&1)|(step_skip[slot][j]<<1);
 for(int j=0;j<28;j++)p->pitch[j]=(p->pitch[j]&127)|(((step_skip[slot][j/7]>>(j%7))&1)<<7);
}
static void probability_unpack(flow_pattern *p,int slot){
 for(int j=0;j<4;j++){unsigned v=0;for(int b=0;b<7;b++)v|=(unsigned)(p->pitch[j*7+b]>>7)<<b;step_skip[slot][j]=limit(v,0,100);}
 for(int j=4;j<GEN_MAX;j++)step_skip[slot][j]=limit(p->hit[j]>>1,0,100);
 for(int j=0;j<GEN_MAX;j++)p->pitch[j]&=127;
}
static int probability_hit(int slot,int step){unsigned skip=step_skip[slot][step];if(!skip)return 1;if(skip>=100)return 0;probability_seed=rng(probability_seed);return probability_seed%100>=skip;}

/* Live melodic mutation: independent RNG, no stored note edits. */
static uint8_t mutation_amount, mutation_range=3;
static uint32_t mutation_seed=0x6d2b79f5u;
static int mutation_pitch(int pitch,int slot){
 if(!mutation_amount)return slot_play_pitch(pitch,slot);
 int base=slot_quantize(pitch,slot);
 mutation_seed=rng(mutation_seed);
 if(mutation_seed%100<mutation_amount){
  int count=0,chosen=base;
  for(int n=limit(base-mutation_range,0,127);n<=limit(base+mutation_range,0,127);n++){
   if(n==base||!step_allowed_at(n,slot))continue;
   mutation_seed=rng(mutation_seed);if(mutation_seed%(unsigned)++count==0)chosen=n;
  }
  base=chosen;
 }
 return limit(base+12*slot_octave[slot],0,127);
}

/* Rhythmic mutation changes articulation only, never the step clock. */
static uint8_t rhythm_chance, rhythm_range=25;
static uint32_t rhythm_seed=0x85ebca6bu;
static int rhythm_gate(int gate){
 if(!rhythm_chance)return gate;
 rhythm_seed=rng(rhythm_seed);
 if(rhythm_seed%100>=rhythm_chance)return gate;
 rhythm_seed=rng(rhythm_seed);
 int delta=(int)(rhythm_seed%(2u*rhythm_range+1u))-rhythm_range;
 return limit(gate+delta,1,100);
}
static uint8_t step_cycle_length; /* playback snapshot; no audio buffer changes */
static flow_pattern *step_pattern(void){return &flow_slots[flow_order[flow_cursor]];}
static void step_init(flow_pattern *p){for(int i=0;i<GEN_MAX;i++){p->hit[i]=0;p->pitch[i]=60;p->vel[i]=100;}p->length=1;p->gate=gen_gate;}
static void step_put(int pitch,int vel,int hit,int octave){
 if(!step_record)return;
 flow_pattern *p=step_pattern();if(!step_started){step_init(p);step_started=1;step_cursor=0;}
 int i=step_cursor;p->pitch[i]=limit(pitch-12*octave-signal_transpose,0,127);p->hit[i]=!!hit;p->vel[i]=limit(vel,1,127);p->length=i+1;
 if(i+1>=GEN_MAX)step_record=0;else step_cursor=i+1;
}
static void step_edit(int k,int d){flow_pattern *p=step_pattern();if(!p->length){step_init(p);if(k!=3)p->length=16;}
 if(k==0)step_cursor=limit(step_cursor+d,0,p->length-1);
 else if(k==1){step_cursor=limit(step_cursor,0,p->length-1);p->pitch[step_cursor]=step_move_note(step_quantize(p->pitch[step_cursor]),d);}
 else if(k==2){step_cursor=limit(step_cursor,0,p->length-1);p->vel[step_cursor]=limit(p->vel[step_cursor]+d,1,127);}
 else if(k==3){int old=p->length,n=limit(old+d,1,GEN_MAX);p->length=n;step_cursor=limit(step_cursor,0,n-1);}
}
static void flow_capture(void){flow_pattern *p=&flow_slots[flow_order[flow_cursor]];step_init(p);p->length=gen_length;p->gate=gen_gate;for(int i=0;i<gen_length;i++){p->pitch[i]=gen_pitch(i);p->hit[i]=gen_hit[i];p->vel[i]=gen_vel[i];}}
static int flow_ready(void){for(int i=0;i<flow_length;i++)if(!flow_slots[flow_order[i]].length)return 0;return 1;}
static void gen_release(void){if(gen_note>=0){if(gen_local)note_off_kind(gen_note,1);if(gen_sent>=0)midi_send(0x80|gen_sent,gen_note,0);gen_note=-1;gen_sent=-1;gen_local=0;}}
static void signal_stop(void){gen_active=0;flow_active=0;gen_release();gen_step=-1;}
static int sequence_ready(int chain){return chain==2?step_pattern()->length!=0:chain==1?flow_ready():1;}
static void signal_start(int chain,uint32_t now){if(!sequence_ready(chain))return;step_record=0;gen_active=1;flow_active=chain;flow_pos=chain==2?flow_cursor:0;flow_pass=0;step_cycle_length=chain==2?step_pattern()->length:0;gen_step=-1;arp_phase=0;groove_phase=0;groove_offset=0;gen_due=now;signal_seen_ticks=signal_ticks;}
static int signal_clock_step(void){if(signal_ticks-signal_seen_ticks<6)return 0;signal_seen_ticks+=6;return 1;}
static void gen_tick(uint32_t now){if(!gen_active)return;
 if(gen_note>=0&&(int32_t)(now-gen_off)>=0)gen_release();
 if(signal_sync){if(!signal_clock_step())return;}else if((int32_t)(now-gen_due)<0)return;
 gen_release();
 int pitch,hit,vel,gate;
 if(flow_active){
  flow_pattern *p=&flow_slots[flow_order[flow_pos]];
  if(++gen_step>=(flow_active==2?step_cycle_length:p->length)){gen_step=0;if(flow_active==2)step_cycle_length=p->length;if(flow_active==1&&++flow_pass>=flow_repeat[flow_pos]){flow_pass=0;flow_pos=(flow_pos+1)%flow_length;}p=&flow_slots[flow_order[flow_pos]];}
  hit=p->hit[gen_step]&&probability_hit(flow_order[flow_pos],gen_step);pitch=hit?mutation_pitch(p->pitch[gen_step],flow_order[flow_pos]):0;vel=p->vel[gen_step];gate=hit?rhythm_gate(p->gate):p->gate;
 }else{gen_step=(gen_step+1)%gen_length;if(gen_step==0&&gen_mode==4&&!gen_frozen)gen_make(1);pitch=gen_pitch(gen_step);if(gen_mode==1&&arp_keys){int n=0;for(int k=0;k<KEY_COUNT;k++)if(arp_keys&(1u<<k))n++;int ix=arp_phase%(n*gen_octaves),rank=ix%n;if(gen_hit[gen_step])arp_phase=(ix+1)%(n*gen_octaves);for(int k=0;k<KEY_COUNT;k++)if(arp_keys&(1u<<k)){if(rank--==0){pitch=KEY_FIRST_NOTE+k+12*(ix/n);break;}}}hit=gen_hit[gen_step];vel=gen_vel[gen_step];gate=gen_gate;}
 uint32_t bpm=gen_bpm;
#if FOMA_MIDI_CLOCK
 if(signal_sync&&clock_bpm())bpm=limit(clock_bpm()/100,20,300);
#endif
 uint32_t period=15000u/bpm;
 /* Swing pairs are continuous across odd-length patterns. External clock stays straight. */
 if(!signal_sync){if(!groove_phase){groove_offset=period*groove_swing/50;period+=groove_offset;}else{period-=groove_offset<period?groove_offset:period-1;}groove_phase^=1;}
 gen_due+=period;if((int32_t)(now-gen_due)>=0)gen_due=now+period;
 if(hit){gen_note=limit(pitch+signal_transpose+12*saved.octave,0,127);gen_local=signal_route!=2;if(gen_local)note_on_kind(gen_note,vel,1);if(signal_route!=1){gen_sent=signal_out;midi_send(0x90|gen_sent,gen_note,vel);signal_out_at=now;}gen_off=now+period*gate/100;}

}
/* Versioned, explicitly serialized settings; no pointers or live audio state. */
#define USER_COUNT 8
#define SESSION_MAGIC 0x44533831u
typedef struct { uint8_t v[116]; } user_patch;
typedef struct { uint32_t magic,checksum; user_patch current, users[USER_COUNT]; uint8_t used[USER_COUNT]; int8_t octave,transpose; uint8_t in,out,route,sync,clockout,choice,root,scale,density,variation,mode,length,bpm,gate,octaves,frozen,chain_length; uint8_t degree[GEN_MAX],hit[GEN_MAX],vel[GEN_MAX],order[FLOW_MAX],repeat[FLOW_MAX]; flow_pattern slots[FLOW_SLOTS]; } session_t;
typedef struct { session_t base; uint8_t env[USER_COUNT+1][6][4]; uint32_t env_hash; } legacy_memory;
typedef struct { legacy_memory old; uint8_t art[USER_COUNT+1][7]; uint32_t art_hash; } articulation_memory;
typedef struct { articulation_memory old; uint8_t motion[USER_COUNT+1][21]; uint32_t hash; } motion_memory;
typedef struct { motion_memory old; uint8_t cloud[USER_COUNT+1][4]; uint32_t hash; } cloud_mem_t;
typedef struct { cloud_mem_t old; uint8_t bh[USER_COUNT+1][4]; uint32_t hash; } spatial_mem_t;
typedef struct { spatial_mem_t old; uint8_t values[USER_COUNT+1][24]; uint32_t hash; } deep_mem_t;
typedef struct { deep_mem_t old; int8_t values[USER_COUNT+1][4][3]; uint32_t hash; } matrix_mem_t;
typedef struct { matrix_mem_t old; uint8_t values[USER_COUNT+1][2][4]; uint32_t hash; } spectral_mem_t;
typedef struct { spectral_mem_t old; uint8_t values[USER_COUNT+1][6][3]; uint32_t hash; } fm_mem_t;
typedef struct { fm_mem_t old; uint8_t values[USER_COUNT+1][4]; uint32_t hash; } cross_mem_t;
typedef struct { cross_mem_t old; int8_t values[USER_COUNT+1][8]; uint32_t hash; } pulse_mem_t;
typedef struct { pulse_mem_t old; int8_t values[USER_COUNT+1][12]; uint32_t hash; } fold_mem_t;
typedef struct { fold_mem_t old; int8_t values[USER_COUNT+1][12]; uint32_t hash; } dust_mem_t;
typedef struct { dust_mem_t old; int8_t values[USER_COUNT+1][8]; uint32_t hash; } terrain_mem_t;
static struct { terrain_mem_t old; uint8_t target,depth,range,amount; uint32_t hash; } expression_memory;
#define terrain_memory expression_memory.old
_Static_assert(sizeof expression_memory<=SETTINGS_MAX,"expression memory exceeds flash");
static uint32_t expression_hash(void){uint32_t h=2166136261u;h=(h^expression_memory.target)*16777619u;h=(h^expression_memory.depth)*16777619u;h=(h^expression_memory.range)*16777619u;return (h^expression_memory.amount)*16777619u;}
static void expression_defaults(void){expression_memory.target=0;expression_memory.depth=64;expression_memory.range=2;expression_memory.amount=0;}
static void expression_pack(void){expression_memory.target=perf_target;expression_memory.depth=perf_depth;expression_memory.range=perf_range;expression_memory.amount=perf_amount;expression_memory.hash=expression_hash();}
static void expression_load(void){perf_target=limit(expression_memory.target,0,6);perf_depth=limit(expression_memory.depth,0,127);perf_range=limit(expression_memory.range,1,12);perf_amount=limit(expression_memory.amount,0,127);}
static int expression_used(void){return expression_memory.target||expression_memory.depth!=64||expression_memory.range!=2||expression_memory.amount;}

#define dust_memory terrain_memory.old
_Static_assert(sizeof terrain_memory<=SETTINGS_MAX,"terrain memory exceeds flash");
static uint32_t terrain_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)h=(h^(uint8_t)terrain_memory.values[u][k])*16777619u;return h;}
static void terrain_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)terrain_memory.values[u][k]=0;}
static void terrain_pack(int u){for(int k=0;k<8;k++)terrain_memory.values[u][k]=terrain_detail[k];}
static void terrain_load(int u){for(int k=0;k<8;k++)terrain_detail[k]=limit(terrain_memory.values[u][k],0,127);}
static int terrain_used(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)if(terrain_memory.values[u][k])return 1;return 0;}
#define fold_memory dust_memory.old
_Static_assert(sizeof dust_memory<=SETTINGS_MAX,"dust memory exceeds flash");
static uint32_t dust_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)h=(h^(uint8_t)dust_memory.values[u][k])*16777619u;return h;}
static void dust_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)dust_memory.values[u][k]=0;}
static void dust_pack(int u){for(int k=0;k<12;k++)dust_memory.values[u][k]=dust_detail[k];}
static void dust_load(int u){for(int k=0;k<12;k++)dust_detail[k]=limit(dust_memory.values[u][k],0,k==1||k==4||k==7?7:127);}
static int dust_used(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)if(dust_memory.values[u][k])return 1;return 0;}
#define pulse_memory fold_memory.old
_Static_assert(sizeof fold_memory<=SETTINGS_MAX,"fold memory exceeds flash");
static uint32_t fold_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)h=(h^(uint8_t)fold_memory.values[u][k])*16777619u;return h;}
static void fold_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)fold_memory.values[u][k]=0;}
static void fold_pack(int u){for(int k=0;k<12;k++)fold_memory.values[u][k]=fold_detail[k];}
static void fold_load(int u){for(int k=0;k<12;k++)fold_detail[k]=limit(fold_memory.values[u][k],k>=4&&k<=6?-127:0,127);}
static int fold_used(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<12;k++)if(fold_memory.values[u][k])return 1;return 0;}
#define cross_memory pulse_memory.old
_Static_assert(sizeof pulse_memory<=SETTINGS_MAX,"pulse memory exceeds flash");
static uint32_t pulse_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)h=(h^(uint8_t)pulse_memory.values[u][k])*16777619u;return h;}
static void pulse_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)pulse_memory.values[u][k]=0;}
static void pulse_pack(int u){for(int k=0;k<8;k++)pulse_memory.values[u][k]=pulse_detail[k];}
static void pulse_load(int u){for(int k=0;k<8;k++)pulse_detail[k]=limit(pulse_memory.values[u][k],k<3?-50:k==3?-127:k<7?-127:0,k<3?50:127);}
static int pulse_used(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<8;k++)if(pulse_memory.values[u][k])return 1;return 0;}
#define fm_memory cross_memory.old
_Static_assert(sizeof cross_memory<=SETTINGS_MAX,"cross memory exceeds flash");
static uint32_t cross_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<4;k++)h=(h^cross_memory.values[u][k])*16777619u;return h;}
static void cross_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<4;k++)cross_memory.values[u][k]=0;}
static void cross_pack(int u){for(int k=0;k<4;k++)cross_memory.values[u][k]=cross[k];}
static void cross_load(int u){for(int k=0;k<4;k++)cross[k]=limit(cross_memory.values[u][k],0,127);}
static int cross_used(void){for(int u=0;u<=USER_COUNT;u++)for(int k=0;k<4;k++)if(cross_memory.values[u][k])return 1;return 0;}
#define spectral_memory fm_memory.old
_Static_assert(sizeof fm_memory<=SETTINGS_MAX,"FM memory exceeds flash");
static uint32_t fm_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int j=0;j<6;j++)for(int k=0;k<3;k++)h=(h^fm_memory.values[u][j][k])*16777619u;return h;}
static void fm_clear(void){for(int u=0;u<=USER_COUNT;u++)for(int j=0;j<6;j++)for(int k=0;k<3;k++)fm_memory.values[u][j][k]=0;}
static void fm_pack(int u){for(int j=0;j<6;j++)for(int k=0;k<3;k++)fm_memory.values[u][j][k]=fm_detail[j][k];}
static void fm_load(int u){for(int j=0;j<6;j++)for(int k=0;k<3;k++)fm_detail[j][k]=limit(fm_memory.values[u][j][k],0,127);}
static int fm_used(void){for(int u=0;u<=USER_COUNT;u++)for(int j=0;j<6;j++)for(int k=0;k<3;k++)if(fm_memory.values[u][j][k])return 1;return 0;}
#define matrix_memory spectral_memory.old
_Static_assert(sizeof spectral_memory<=SETTINGS_MAX,"spectral memory exceeds flash");
static uint32_t spectral_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int b=0;b<2;b++)for(int k=0;k<4;k++)h=(h^spectral_memory.values[n][b][k])*16777619u;return h;}
static void spectral_clear(void){for(int n=0;n<=USER_COUNT;n++)for(int b=0;b<2;b++)for(int k=0;k<4;k++)spectral_memory.values[n][b][k]=0;}
static void spectral_pack(int n){for(int b=0;b<2;b++)for(int k=0;k<4;k++)spectral_memory.values[n][b][k]=spectral[b][k];}
static void spectral_load(int n){for(int b=0;b<2;b++)for(int k=0;k<4;k++)spectral[b][k]=limit(spectral_memory.values[n][b][k],0,k==1?3:k==3?6:127);}
static int spectral_used(void){for(int n=0;n<=USER_COUNT;n++)for(int b=0;b<2;b++)for(int k=0;k<4;k++)if(spectral_memory.values[n][b][k])return 1;return 0;}
#define deep_memory matrix_memory.old
_Static_assert(sizeof matrix_memory<=SETTINGS_MAX,"matrix memory exceeds flash");
static uint32_t matrix_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int i=0;i<4;i++)for(int j=0;j<3;j++)h=(h^(uint8_t)matrix_memory.values[n][i][j])*16777619u;return h;}
static void matrix_clear(void){for(int n=0;n<=USER_COUNT;n++)for(int i=0;i<4;i++)for(int j=0;j<3;j++)matrix_memory.values[n][i][j]=0;}
static void matrix_pack(int n){for(int i=0;i<4;i++)for(int j=0;j<3;j++)matrix_memory.values[n][i][j]=matrix[i][j];}
static void matrix_load(int n){for(int i=0;i<4;i++){matrix[i][0]=limit(matrix_memory.values[n][i][0],0,8);matrix[i][1]=limit(matrix_memory.values[n][i][1],0,7);matrix[i][2]=limit(matrix_memory.values[n][i][2],-127,127);}matrix_slot=0;}
static int matrix_used(void){for(int n=0;n<=USER_COUNT;n++)for(int i=0;i<4;i++)for(int j=0;j<3;j++)if(matrix_memory.values[n][i][j])return 1;return 0;}
#define spatial_memory deep_memory.old
_Static_assert(sizeof deep_memory<=SETTINGS_MAX,"deep memory exceeds flash");
static uint32_t deep_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<24;j++)h=(h^deep_memory.values[n][j])*16777619u;return h;}
static void deep_clear(void){for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<24;j++)deep_memory.values[n][j]=0;}
static void deep_pack(int n){for(int j=0;j<24;j++)deep_memory.values[n][j]=deep[j];}
static void deep_load(int n){for(int j=0;j<24;j++){int hi=127;if(j==0)hi=1;if(j==1||j==5||j==9||j==14)hi=8;if(j==2||j==6||j==10)hi=48;if(j==13)hi=4;if(j==20||j==23)hi=7;deep[j]=limit(deep_memory.values[n][j],0,hi);}deep_page=0;}
static int deep_used(void){for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<24;j++)if(deep_memory.values[n][j])return 1;return 0;}
#define cloud_memory spatial_memory.old
static uint32_t bh_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<4;j++)h=(h^spatial_memory.bh[n][j])*16777619u;return h;}
static void bh_defaults(void){for(int n=0;n<=USER_COUNT;n++){uint8_t *a=spatial_memory.bh[n];a[0]=0;a[1]=80;a[2]=24;a[3]=100;}}
static void bh_pack(int n){uint8_t *a=spatial_memory.bh[n];a[0]=bh_mix;a[1]=bh_diff;a[2]=bh_motion;a[3]=bh_width;}
static void bh_load(int n){uint8_t *a=spatial_memory.bh[n];bh_mix=limit(a[0],0,127);bh_diff=limit(a[1],0,127);bh_motion=limit(a[2],0,127);bh_width=limit(a[3],0,127);}
_Static_assert(sizeof spatial_memory<=SETTINGS_MAX,"spatial session exceeds flash allocation");
#define full_memory cloud_memory.old
static uint32_t cloud_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<4;j++)h=(h^cloud_memory.cloud[n][j])*16777619u;return h;}
static void cloud_defaults(void){for(int n=0;n<=USER_COUNT;n++){uint8_t *a=cloud_memory.cloud[n];a[0]=0;a[1]=64;a[2]=48;a[3]=64;}}
static void cloud_pack(int n){uint8_t *a=cloud_memory.cloud[n];a[0]=cloud_mix;a[1]=cloud_size;a[2]=cloud_motion;a[3]=cloud_width;}
static void cloud_load(int n){uint8_t *a=cloud_memory.cloud[n];cloud_mix=limit(a[0],0,127);cloud_size=limit(a[1],0,127);cloud_motion=limit(a[2],0,127);cloud_width=limit(a[3],0,127);}
_Static_assert(sizeof cloud_memory<=SETTINGS_MAX,"cloud session exceeds flash allocation");
#define extended full_memory.old
_Static_assert(sizeof full_memory<=SETTINGS_MAX,"extended session exceeds flash allocation");
static uint32_t motion_hash(void){uint32_t h=2166136261u;for(int n=0;n<=USER_COUNT;n++)for(int j=0;j<21;j++)h=(h^full_memory.motion[n][j])*16777619u;return h;}
static void motion_pack(int n){uint8_t *a=full_memory.motion[n];for(int b=0;b<2;b++){int v[]={wt_warp[b],wt_unison[b],wt_scan[b],wt_rate[b],wt_random[b],wt_sync[b],wt_tilt[b]};for(int j=0;j<7;j++)a[7*b+j]=v[j];}a[14]=shimmer;a[15]=shimmer_interval;a[16]=reverse_mix;a[17]=room_decay;a[18]=room_damp;a[19]=room_motion;a[20]=1;}
static void motion_load(int n){const uint8_t *a=full_memory.motion[n];freeze=0;shimmer=reverse_mix=0;shimmer_interval=42;if(a[20]!=1)return;for(int b=0;b<2;b++){volatile int *v[]={&wt_warp[b],&wt_unison[b],&wt_scan[b],&wt_rate[b],&wt_random[b],&wt_sync[b],&wt_tilt[b]};for(int j=0;j<7;j++)*v[j]=limit(a[7*b+j],0,127);}shimmer=limit(a[14],0,127);shimmer_interval=limit(a[15],0,127);reverse_mix=limit(a[16],0,127);room_decay=limit(a[17],0,127);room_damp=limit(a[18],0,127);room_motion=limit(a[19],0,127);}

#define persistent extended.old
static void art_pack(int n){uint8_t *a=extended.art[n];a[0]=filter_amt+127;a[1]=filter_att;a[2]=filter_dec;a[3]=filter_sus;a[4]=filter_rel;a[5]=pitch_amt+48;a[6]=pitch_dec;}
static void art_load(int n){const uint8_t *a=extended.art[n];filter_amt=limit(a[0],0,254)-127;filter_att=limit(a[1],0,127);filter_dec=limit(a[2],0,127);filter_sus=limit(a[3],0,127);filter_rel=limit(a[4],0,127);pitch_amt=limit(a[5],0,96)-48;pitch_dec=limit(a[6],0,127);}
static void art_defaults(void){for(int i=0;i<=USER_COUNT;i++){uint8_t *a=extended.art[i];a[0]=127;a[1]=0;a[2]=32;a[3]=0;a[4]=30;a[5]=48;a[6]=18;}}
static uint32_t art_hash(void){uint32_t h=2166136261u;for(int i=0;i<=USER_COUNT;i++)for(int j=0;j<7;j++)h=(h^extended.art[i][j])*16777619u;return h;}
#define session persistent.base
static void env_copy(uint8_t dst[6][4],const uint8_t src[6][4]){for(int j=0;j<6;j++)for(int k=0;k<4;k++)dst[j][k]=src[j][k];}
static uint32_t env_hash(void){uint32_t h=2166136261u;for(int u=0;u<=USER_COUNT;u++)for(int j=0;j<6;j++)for(int k=0;k<4;k++)h=(h^persistent.env[u][j][k])*16777619u;return h;}
_Static_assert(sizeof session<=SETTINGS_MAX,"session exceeds flash allocation");
static int user_cursor=0, user_status=0;
static void pack_patch(user_patch *p){
 p->v[115]=patch_gain; p->v[0]=(uint8_t)engine;
 p->v[1]=(uint8_t)preset;
 p->v[2]=(uint8_t)fm_ratio;
 p->v[3]=(uint8_t)ratio_b;
 p->v[4]=(uint8_t)fm_index;
 p->v[5]=(uint8_t)tone;
 p->v[6]=(uint8_t)drift;
 p->v[7]=(uint8_t)detune;
 p->v[8]=(uint8_t)blend;
 p->v[9]=(uint8_t)detune_a;
 p->v[10]=(uint8_t)index_b;
 p->v[11]=(uint8_t)detune_b;
 p->v[12]=(uint8_t)mix_mod;
 p->v[13]=(uint8_t)feedback;
 p->v[14]=(uint8_t)feedback_b;
 p->v[15]=(uint8_t)harmonic;
 p->v[16]=(uint8_t)harmonic_b;
 p->v[17]=(uint8_t)carrier_mix;
 p->v[18]=(uint8_t)carrier_mix_b;
 p->v[19]=(uint8_t)resonance;
 p->v[20]=(uint8_t)drive;
 p->v[21]=(uint8_t)pwm;
 p->v[22]=(uint8_t)sub;
 p->v[23]=(uint8_t)attack;
 p->v[24]=(uint8_t)decay;
 p->v[25]=(uint8_t)sustain;
 p->v[26]=(uint8_t)release;
 p->v[27]=(uint8_t)lfo_rate;
 p->v[28]=(uint8_t)lfo_amount;
 p->v[29]=(uint8_t)mod_attack;
 p->v[30]=(uint8_t)mod_decay;
 p->v[31]=(uint8_t)mod_sustain;
 p->v[32]=(uint8_t)mod_release;
 p->v[33]=(uint8_t)va_shape;
 p->v[34]=(uint8_t)filter_type;
 p->v[35]=(uint8_t)lfo_wave;
 p->v[36]=(uint8_t)algorithm;
 p->v[37]=(uint8_t)algorithm_b;
 p->v[38]=(uint8_t)lfo_dest;
 p->v[39]=(uint8_t)source[0];
 p->v[40]=(uint8_t)source[1];
 p->v[41]=(uint8_t)source_tone[0];
 p->v[42]=(uint8_t)source_tone[1];
 p->v[43]=(uint8_t)source_drift[0];
 p->v[44]=(uint8_t)source_drift[1];
 p->v[45]=(uint8_t)table_pos[0];
 p->v[46]=(uint8_t)table_pos[1];
 p->v[47]=(uint8_t)fold_amount[0];
 p->v[48]=(uint8_t)fold_amount[1];
 p->v[49]=(uint8_t)fold_bias[0];
 p->v[50]=(uint8_t)fold_bias[1];
 p->v[51]=(uint8_t)noise_color[0];
 p->v[52]=(uint8_t)noise_color[1];
 p->v[53]=(uint8_t)table_bank[0];
 p->v[54]=(uint8_t)table_bank[1];
 p->v[55]=(uint8_t)noise_type[0];
 p->v[56]=(uint8_t)noise_type[1];
 p->v[57]=(uint8_t)op_ratio[0];
 p->v[58]=(uint8_t)op_ratio[1];
 p->v[59]=(uint8_t)op_ratio[2];
 p->v[60]=(uint8_t)op_ratio[3];
 p->v[61]=(uint8_t)op_ratio[4];
 p->v[62]=(uint8_t)op_ratio[5];
 p->v[63]=(uint8_t)op_ratio_b[0];
 p->v[64]=(uint8_t)op_ratio_b[1];
 p->v[65]=(uint8_t)op_ratio_b[2];
 p->v[66]=(uint8_t)op_ratio_b[3];
 p->v[67]=(uint8_t)op_ratio_b[4];
 p->v[68]=(uint8_t)op_ratio_b[5];
 p->v[69]=(uint8_t)op_level[0];
 p->v[70]=(uint8_t)op_level[1];
 p->v[71]=(uint8_t)op_level[2];
 p->v[72]=(uint8_t)op_level[3];
 p->v[73]=(uint8_t)op_level[4];
 p->v[74]=(uint8_t)op_level[5];
 p->v[75]=(uint8_t)op_level_b[0];
 p->v[76]=(uint8_t)op_level_b[1];
 p->v[77]=(uint8_t)op_level_b[2];
 p->v[78]=(uint8_t)op_level_b[3];
 p->v[79]=(uint8_t)op_level_b[4];
 p->v[80]=(uint8_t)op_level_b[5];
 p->v[81]=(uint8_t)op_wave[0];
 p->v[82]=(uint8_t)op_wave[1];
 p->v[83]=(uint8_t)op_wave[2];
 p->v[84]=(uint8_t)op_wave[3];
 p->v[85]=(uint8_t)op_wave[4];
 p->v[86]=(uint8_t)op_wave[5];
 p->v[87]=(uint8_t)op_wave_b[0];
 p->v[88]=(uint8_t)op_wave_b[1];
 p->v[89]=(uint8_t)op_wave_b[2];
 p->v[90]=(uint8_t)op_wave_b[3];
 p->v[91]=(uint8_t)op_wave_b[4];
 p->v[92]=(uint8_t)op_wave_b[5];
 p->v[93]=(uint8_t)mod_b[0];
 p->v[94]=(uint8_t)mod_b[1];
 p->v[95]=(uint8_t)mod_b[2];
 p->v[96]=(uint8_t)mod_b[3];
 p->v[97]=(uint8_t)lfo2[0];
 p->v[98]=(uint8_t)lfo2[1];
 p->v[99]=(uint8_t)lfo2[2];
 p->v[100]=(uint8_t)lfo2[3];
 p->v[101]=(uint8_t)dna_active;
 p->v[102]=(uint8_t)(fx_bypass|(delay_sync<<1)|(((room_decay/16)^4)<<2)|(((room_damp/16)^3)<<5));p->v[81]|=(uint8_t)((ring_amount&63)<<2);p->v[82]|=(uint8_t)(((ring_amount>>6)<<2)|(((room_motion/16)^2)<<3));
 p->v[103]=(uint8_t)fx[0][0];
 p->v[104]=(uint8_t)fx[0][1];
 p->v[105]=(uint8_t)fx[0][2];
 p->v[106]=(uint8_t)fx[0][3];
 p->v[107]=(uint8_t)fx[1][0];
 p->v[108]=(uint8_t)fx[1][1];
 p->v[109]=(uint8_t)fx[1][2];
 p->v[110]=(uint8_t)fx[1][3];
 p->v[111]=(uint8_t)fx[2][0];
 p->v[112]=(uint8_t)fx[2][1];
 p->v[113]=(uint8_t)fx[2][2];
 p->v[114]=(uint8_t)fx[2][3];
}
static void unpack_patch(const user_patch *p){
 wt_reset(); articulation_reset(); deep_reset();
 patch_gain=limit(p->v[115],64,255); engine=limit(p->v[0],0,5);
 preset=limit(p->v[1],0,PATCH_COUNT-1);
 fm_ratio=limit(p->v[2],1,8);
 ratio_b=limit(p->v[3],1,8);
 fm_index=limit(p->v[4],0,127);
 tone=limit(p->v[5],0,127);
 drift=limit(p->v[6],0,127);
 detune=limit(p->v[7],0,127);
 blend=limit(p->v[8],0,127);
 detune_a=limit(p->v[9],0,127);
 index_b=limit(p->v[10],0,127);
 detune_b=limit(p->v[11],0,127);
 mix_mod=limit(p->v[12],0,127);
 feedback=limit(p->v[13],0,127);
 feedback_b=limit(p->v[14],0,127);
 harmonic=limit(p->v[15],0,127);
 harmonic_b=limit(p->v[16],0,127);
 carrier_mix=limit(p->v[17],0,127);
 carrier_mix_b=limit(p->v[18],0,127);
 resonance=limit(p->v[19],0,127);
 drive=limit(p->v[20],0,127);
 pwm=limit(p->v[21],0,127);
 sub=limit(p->v[22],0,127);
 attack=limit(p->v[23],0,127);
 decay=limit(p->v[24],0,127);
 sustain=limit(p->v[25],0,127);
 release=limit(p->v[26],0,127);
 lfo_rate=limit(p->v[27],0,127);
 lfo_amount=limit(p->v[28],0,127);
 mod_attack=limit(p->v[29],0,127);
 mod_decay=limit(p->v[30],0,127);
 mod_sustain=limit(p->v[31],0,127);
 mod_release=limit(p->v[32],0,127);
 va_shape=limit(p->v[33],0,8);
 filter_type=limit(p->v[34],0,7);
 lfo_wave=limit(p->v[35],0,2);
 algorithm=limit(p->v[36],0,7);
 algorithm_b=limit(p->v[37],0,7);
 lfo_dest=limit(p->v[38],0,3);
 source[0]=limit(p->v[39],0,6);
 source[1]=limit(p->v[40],0,6);
 source_tone[0]=limit(p->v[41],0,127);
 source_tone[1]=limit(p->v[42],0,127);
 source_drift[0]=limit(p->v[43],0,127);
 source_drift[1]=limit(p->v[44],0,127);
 table_pos[0]=limit(p->v[45],0,127);
 table_pos[1]=limit(p->v[46],0,127);
 fold_amount[0]=limit(p->v[47],0,127);
 fold_amount[1]=limit(p->v[48],0,127);
 fold_bias[0]=limit(p->v[49],0,127);
 fold_bias[1]=limit(p->v[50],0,127);
 noise_color[0]=limit(p->v[51],0,127);
 noise_color[1]=limit(p->v[52],0,127);
 table_bank[0]=limit(p->v[53],0,127);
 table_bank[1]=limit(p->v[54],0,127);
 noise_type[0]=limit(p->v[55],0,5);
 noise_type[1]=limit(p->v[56],0,5);
 op_ratio[0]=limit(p->v[57],1,16);
 op_ratio[1]=limit(p->v[58],1,16);
 op_ratio[2]=limit(p->v[59],1,16);
 op_ratio[3]=limit(p->v[60],1,16);
 op_ratio[4]=limit(p->v[61],1,16);
 op_ratio[5]=limit(p->v[62],1,16);
 op_ratio_b[0]=limit(p->v[63],1,16);
 op_ratio_b[1]=limit(p->v[64],1,16);
 op_ratio_b[2]=limit(p->v[65],1,16);
 op_ratio_b[3]=limit(p->v[66],1,16);
 op_ratio_b[4]=limit(p->v[67],1,16);
 op_ratio_b[5]=limit(p->v[68],1,16);
 op_level[0]=limit(p->v[69],0,127);
 op_level[1]=limit(p->v[70],0,127);
 op_level[2]=limit(p->v[71],0,127);
 op_level[3]=limit(p->v[72],0,127);
 op_level[4]=limit(p->v[73],0,127);
 op_level[5]=limit(p->v[74],0,127);
 op_level_b[0]=limit(p->v[75],0,127);
 op_level_b[1]=limit(p->v[76],0,127);
 op_level_b[2]=limit(p->v[77],0,127);
 op_level_b[3]=limit(p->v[78],0,127);
 op_level_b[4]=limit(p->v[79],0,127);
 op_level_b[5]=limit(p->v[80],0,127);
 op_wave[0]=p->v[81]&7;
 op_wave[1]=p->v[82]&7;
 op_wave[2]=limit(p->v[83],0,7);
 op_wave[3]=limit(p->v[84],0,7);
 op_wave[4]=limit(p->v[85],0,7);
 op_wave[5]=limit(p->v[86],0,7);
 op_wave_b[0]=limit(p->v[87],0,7);
 op_wave_b[1]=limit(p->v[88],0,7);
 op_wave_b[2]=limit(p->v[89],0,7);
 op_wave_b[3]=limit(p->v[90],0,7);
 op_wave_b[4]=limit(p->v[91],0,7);
 op_wave_b[5]=limit(p->v[92],0,7);
 mod_b[0]=limit(p->v[93],0,127);
 mod_b[1]=limit(p->v[94],0,127);
 mod_b[2]=limit(p->v[95],0,127);
 mod_b[3]=limit(p->v[96],0,127);
 lfo2[0]=limit(p->v[97],0,127);
 lfo2[1]=limit(p->v[98],0,127);
 lfo2[2]=limit(p->v[99],0,2);
 lfo2[3]=limit(p->v[100],0,3);
 dna_active=limit(p->v[101],0,1);
 room_decay=(((p->v[102]>>2)&7)^4)*16+12;room_damp=(((p->v[102]>>5)&7)^3)*16+6;room_motion=(((p->v[82]>>3)&7)^2)*16+4;fx_bypass=p->v[102]&1;delay_sync=(p->v[102]>>1)&1;ring_amount=(p->v[81]>>2)|((p->v[82]&4)<<4);
 fx[0][0]=limit(p->v[103],0,127);
 fx[0][1]=limit(p->v[104],0,127);
 fx[0][2]=limit(p->v[105],0,127);
 fx[0][3]=limit(p->v[106],0,127);
 fx[1][0]=limit(p->v[107],0,127);
 fx[1][1]=limit(p->v[108],0,127);
 fx[1][2]=limit(p->v[109],0,127);
 fx[1][3]=limit(p->v[110],0,127);
 fx[2][0]=limit(p->v[111],0,127);
 fx[2][1]=limit(p->v[112],0,127);
 fx[2][2]=limit(p->v[113],0,127);
 fx[2][3]=limit(p->v[114],0,127);
}
static uint32_t session_hash(void){const uint8_t *p=(const uint8_t *)&session;uint32_t h=2166136261u;for(unsigned i=8;i<sizeof session;i++)h=(h^p[i])*16777619u;return h;}
static int save_session(void){session.magic=SESSION_MAGIC;pack_patch(&session.current);session.octave=saved.octave;session.transpose=signal_transpose;session.in=signal_in;session.out=signal_out;session.route=signal_route;session.sync=signal_sync;session.clockout=signal_clockout;session.choice=sequence_choice;session.root=gen_root;session.scale=gen_scale;session.density=gen_density;session.variation=gen_variation;session.mode=gen_mode;session.length=gen_length;session.bpm=gen_bpm;session.gate=gen_gate;session.octaves=gen_octaves;session.frozen=gen_frozen;session.chain_length=flow_length;for(int i=0;i<GEN_MAX;i++){session.degree[i]=gen_degree[i];session.hit[i]=gen_hit[i];session.vel[i]=gen_vel[i];}for(int i=0;i<FLOW_MAX;i++){session.order[i]=flow_order[i];session.repeat[i]=flow_repeat[i];}for(int i=0;i<FLOW_SLOTS;i++){session.slots[i]=flow_slots[i];session.slots[i].hit[0]=(flow_slots[i].hit[0]&1)|(slot_scale[i]<<1);session.slots[i].hit[1]=(flow_slots[i].hit[1]&1)|(slot_root_value(i)<<1)|32;session.slots[i].hit[2]=(flow_slots[i].hit[2]&1)|((slot_octave[i]+2)<<1)|16;probability_pack(&session.slots[i],i);}session.slots[0].hit[3]=(flow_slots[0].hit[3]&1)|(groove_swing<<1);session.checksum=session_hash();env_copy(persistent.env[0],op_adsr);persistent.env_hash=env_hash();art_pack(0);extended.art_hash=art_hash();motion_pack(0);full_memory.hash=motion_hash();cloud_pack(0);cloud_memory.hash=cloud_hash();bh_pack(0);spatial_memory.hash=bh_hash();deep_pack(0);deep_memory.hash=deep_hash();matrix_pack(0);matrix_memory.hash=matrix_hash();spectral_pack(0);spectral_memory.hash=spectral_hash();fm_pack(0);fm_memory.hash=fm_hash();cross_pack(0);cross_memory.hash=cross_hash();pulse_pack(0);pulse_memory.hash=pulse_hash();fold_pack(0);fold_memory.hash=fold_hash();dust_pack(0);dust_memory.hash=dust_hash();terrain_pack(0);terrain_memory.hash=terrain_hash();expression_pack();if(expression_used())return settings_save(&expression_memory,sizeof expression_memory);if(terrain_used())return settings_save(&terrain_memory,sizeof terrain_memory);if(dust_used())return settings_save(&dust_memory,sizeof dust_memory);if(fold_used())return settings_save(&fold_memory,sizeof fold_memory);if(pulse_used())return settings_save(&pulse_memory,sizeof pulse_memory);if(cross_used())return settings_save(&cross_memory,sizeof cross_memory);if(fm_used())return settings_save(&fm_memory,sizeof fm_memory);if(spectral_used())return settings_save(&spectral_memory,sizeof spectral_memory);if(matrix_used())return settings_save(&matrix_memory,sizeof matrix_memory);return deep_used()?settings_save(&deep_memory,sizeof deep_memory):settings_save(&spatial_memory,sizeof spatial_memory);}
static int restore_session(void){int rc=settings_load(&expression_memory,sizeof expression_memory);if(rc){expression_defaults();rc=settings_load(&terrain_memory,sizeof terrain_memory);}else if(expression_memory.hash!=expression_hash())expression_defaults();if(rc){terrain_clear();rc=settings_load(&dust_memory,sizeof dust_memory);}else if(terrain_memory.hash!=terrain_hash())terrain_clear();if(rc){dust_clear();rc=settings_load(&fold_memory,sizeof fold_memory);}else if(dust_memory.hash!=dust_hash())dust_clear();if(rc){fold_clear();rc=settings_load(&pulse_memory,sizeof pulse_memory);}else if(fold_memory.hash!=fold_hash())fold_clear();if(rc){pulse_clear();rc=settings_load(&cross_memory,sizeof cross_memory);}else if(pulse_memory.hash!=pulse_hash())pulse_clear();if(rc){cross_clear();rc=settings_load(&fm_memory,sizeof fm_memory);}else if(cross_memory.hash!=cross_hash())cross_clear();if(rc){fm_clear();rc=settings_load(&spectral_memory,sizeof spectral_memory);}else if(fm_memory.hash!=fm_hash())fm_clear();if(rc){spectral_clear();rc=settings_load(&matrix_memory,sizeof matrix_memory);}else if(spectral_memory.hash!=spectral_hash())spectral_clear();if(rc){matrix_clear();rc=settings_load(&deep_memory,sizeof deep_memory);}else if(matrix_memory.hash!=matrix_hash())matrix_clear();if(rc){deep_clear();rc=settings_load(&spatial_memory,sizeof spatial_memory);}else if(deep_memory.hash!=deep_hash())deep_clear();if(rc){bh_defaults();rc=settings_load(&cloud_memory,sizeof cloud_memory);}else if(spatial_memory.hash!=bh_hash())bh_defaults();if(rc){cloud_defaults();rc=settings_load(&full_memory,sizeof full_memory);}else if(cloud_memory.hash!=cloud_hash())cloud_defaults();if(rc){rc=settings_load(&extended,sizeof extended);for(int n=0;n<=USER_COUNT;n++)full_memory.motion[n][20]=0;}else if(full_memory.hash!=motion_hash()){for(int n=0;n<=USER_COUNT;n++)full_memory.motion[n][20]=0;}if(rc){art_defaults();rc=settings_load(&persistent,sizeof persistent);}else if(extended.art_hash!=art_hash()){session.magic=0;for(int i=0;i<USER_COUNT;i++)session.used[i]=0;art_defaults();return 0;}if(rc){rc=settings_load(&session,sizeof session);for(int u=0;u<=USER_COUNT;u++)for(int j=0;j<6;j++)for(int k=0;k<4;k++)persistent.env[u][j][k]=0;}else if(persistent.env_hash!=env_hash())rc=-1;if(rc||session.magic!=SESSION_MAGIC||session.checksum!=session_hash()){session.magic=0;for(int i=0;i<USER_COUNT;i++)session.used[i]=0;return 0;}unpack_patch(&session.current);env_copy(op_adsr,persistent.env[0]);art_load(0);motion_load(0);cloud_load(0);bh_load(0);deep_load(0);matrix_load(0);spectral_load(0);fm_load(0);cross_load(0);pulse_load(0);fold_load(0);dust_load(0);terrain_load(0);expression_load();saved.octave=limit(session.octave,-2,2);signal_transpose=limit(session.transpose,-24,24);signal_in=limit(session.in,0,16);signal_out=limit(session.out,0,15);signal_route=limit(session.route,0,2);signal_sync=limit(session.sync,0,3);signal_clockout=!!session.clockout;sequence_choice=!!session.choice;gen_root=limit(session.root,0,11);gen_scale=limit(session.scale,0,8);gen_density=limit(session.density,5,100);gen_variation=limit(session.variation,0,100);gen_mode=limit(session.mode,0,4);gen_length=session.length==8||session.length==32?session.length:16;gen_bpm=limit(session.bpm,40,220);gen_gate=limit(session.gate,5,95);gen_octaves=limit(session.octaves,1,3);gen_frozen=!!session.frozen;groove_swing=limit(session.slots[0].hit[3]>>1,0,25);flow_length=limit(session.chain_length,1,FLOW_MAX);for(int i=0;i<GEN_MAX;i++){gen_degree[i]=session.degree[i];gen_hit[i]=!!session.hit[i];gen_vel[i]=limit(session.vel[i],1,127);}for(int i=0;i<FLOW_MAX;i++){flow_order[i]=limit(session.order[i],0,FLOW_SLOTS-1);flow_repeat[i]=limit(session.repeat[i],1,16);}for(int i=0;i<FLOW_SLOTS;i++){flow_slots[i]=session.slots[i];slot_scale[i]=limit(flow_slots[i].hit[0]>>1,0,8);slot_root_set[i]=!!(flow_slots[i].hit[1]&32);slot_root[i]=limit((flow_slots[i].hit[1]>>1)&15,0,11);slot_octave[i]=(flow_slots[i].hit[2]&16)?limit((flow_slots[i].hit[2]>>1)&7,0,4)-2:0;probability_unpack(&flow_slots[i],i);for(int j=0;j<GEN_MAX;j++)flow_slots[i].hit[j]&=1;if(flow_slots[i].length>GEN_MAX)flow_slots[i].length=0;flow_slots[i].gate=limit(flow_slots[i].gate,5,95);for(int j=0;j<GEN_MAX;j++){flow_slots[i].pitch[j]=limit(flow_slots[i].pitch[j],0,127);flow_slots[i].vel[j]=limit(flow_slots[i].vel[j],1,127);}}return 1;}

/* DRIFT STATE: monochrome foundation UI, GPL-3.0-only. */
#define INK RGB(240, 240, 240)
#define DIM RGB(125, 125, 125)
#define FAINT RGB(48, 48, 48)
enum { HOME, SYNTH, GEN, CHAIN, FX, MIDI, LIVE, ENV, LFO, DNA, LIBRARY, USER, ABOUT, DIAG, PAGE_COUNT };
static int page = HOME, selected = 0, playing_ui = 0;
static uint8_t seq_shortcut; /* 1: entered GLOBAL from sequence; 2: shortcut active */
static int lib_family=0,lib_cursor=0;
static int lib_count(void){int n=0;for(int i=0;i<PATCH_COUNT;i++)if(patch_family[i]==lib_family)n++;return n;}
static int lib_item(int n){for(int i=0;i<PATCH_COUNT;i++)if(patch_family[i]==lib_family&&n--==0)return i;return 0;}
/* Count preceding family members in one pass, rather than rescanning the library per item. */
static void lib_select_id(int id){lib_family=patch_family[id];lib_cursor=0;for(int i=0;i<id;i++)if(patch_family[i]==lib_family)lib_cursor++;}
static void lib_open(void){lib_select_id(preset);page=LIBRARY;}
static void lib_move(int d){int n=lib_count();lib_cursor=(lib_cursor+d%n+n)%n;}
static void lib_group(int d){lib_family=(lib_family+d%20+20)%20;lib_cursor=0;}
static void lib_jump(int d){int id=(lib_item(lib_cursor)+d%PATCH_COUNT+PATCH_COUNT)%PATCH_COUNT;lib_select_id(id);}
static const char *const pages[] = {"HOME", "SYNTH", "GENERATE", "CHAIN", "TEXTURE", "MIDI", "PERFORM", "ENVELOPE", "MODULATION", "DNA", "LIBRARY", "USER", "ABOUT", "DIAGNOSTICS"};
static int clamp(int v,int lo,int hi) { return v<lo?lo:v>hi?hi:v; }
static void preset_number(char b[4],int id){unsigned n=(unsigned)limit(id+1,1,PATCH_COUNT);b[0]='0'+n/100;b[1]='0'+(n/10)%10;b[2]='0'+n%10;b[3]=0;}
static void center(int y,const char *s,uint16_t c,int f) { text((240-text_width(s,f))/2,y,s,c,f); }
/* Six 8-pixel glyphs fit in each 57px cell; text has a 2px bearing. */
static void param_text(int x,int y,const char *label,uint16_t c){char b[7];int n=0;while(label[n]&&n<6){b[n]=label[n];n++;}b[n]=0;text(x,y,b,c,FONT_SMALL);}
static void value(int x,int y,const char *label,int v) { char n[12]; format_int(n,v); param_text(x,y,label,DIM); param_text(x,y+19,n,INK); }
static void orbit(int cx,int cy,int rx,int ry,int tilt,uint16_t color) {
  int x0=0,y0=0; for(int i=0;i<=64;i++) { uint32_t ph=(uint32_t)i*67108864u; int x=(sine(ph+0x40000000u)*rx)/32768; int y=(sine(ph)*ry)/32768; int xx=cx+x, yy=cy+y; if(tilt==1){xx=cx+(x-y)/2;yy=cy+(x+y)/2;} if(tilt==2){xx=cx+(x+y)/2;yy=cy+(y-x)/2;} if(i)line(x0,y0,xx,yy,color);x0=xx;y0=yy; }
}
static void icon_draw(int id,int x,int y,uint16_t c) {
  switch(id){
  case SYNTH: for(int i=1;i<40;i++)line(x+i-1,y+20+sine((uint32_t)(i-1)*214748365u)/2400,x+i,y+20+sine((uint32_t)i*214748365u)/2400,c);break;
  case GEN: orbit(x+20,y+20,17,17,0,c); for(int i=0;i<8;i++){uint32_t ph=(uint32_t)i*536870912u;rect(x+19+sine(ph+0x40000000u)*17/32768,y+19+sine(ph)*17/32768,3,3,c);}break;
  case CHAIN: frame(x+1,y+13,15,12,c);frame(x+24,y+13,15,12,c);line(x+16,y+19,x+24,y+19,c);break;
  case FX: for(int i=0;i<3;i++){line(x+8+i*12,y+3,x+8+i*12,y+36,c);rect(x+4+i*12,y+8+i*8,9,5,c);}break;
  case MIDI: frame(x+13,y+13,14,14,c);line(x,y+4,x+13,y+17,c);line(x,y+35,x+13,y+23,c);line(x+27,y+17,x+39,y+4,c);line(x+27,y+23,x+39,y+35,c);break;
  default: for(int i=0;i<4;i++){frame(x+i*10,y+5,8,30,c);rect(x+i*10+2,y+22-i*4,4,12+i*4,c);}break;
  }
}
static int visual_values[4];
static void bar_params(const char **labels,const int *vals){
 if(page==SYNTH||page==LIVE)for(int i=0;i<4;i++)visual_values[i]=vals[i];
 line(8,181,231,181,DIM);
 for(int i=0;i<4;i++){int x=8+i*57;if(i)line(x-4,184,x-4,221,FAINT);rect(x,219,48,2,FAINT);if(vals[i]<0){rect(x+24,218,1,3,INK);rect(x+24-24*limit(-vals[i],0,127)/127,219,24*limit(-vals[i],0,127)/127,2,INK);}else rect(x,219,48*limit(vals[i],0,127)/127,2,INK);}
 for(int i=0;i<4;i++)value(8+i*57,184,labels[i],vals[i]);
}
static int deep_count(void){return engine==ENGINE_VA?7:engine==ENGINE_FOLD?6:engine==ENGINE_NOISE?6:1;}
static const char *deep_title(void){if(engine==ENGINE_VA)return ((const char*[]){"CLASSIC / SELECT PAGE","OSCILLATOR 1","OSCILLATOR 2","OSCILLATOR 3","OSCILLATOR MIXER","FINE TUNING","COLOR MODULATION"})[deep_page%7];if(engine==ENGINE_FOLD)return ((const char*[]){"WAVEFOLDING","FOLD STAGES","FOLD MOTION","HARMONIC INPUT","FOLD MODULATION","OUTPUT MIX"})[deep_page%6];return ((const char*[]){"NOISE TEXTURE","RESONATOR","TEXTURE MOTION","RESONATOR BANK","PARTICLE MOTION","TEXTURE OUTPUT"})[deep_page%6];}
static void deep_edit(int k,int d){int i=-1,hi=127;
 if(engine==ENGINE_VA){if(deep_page>=5){int j=(deep_page-5)*4+k;pulse_detail[j]=limit(pulse_detail[j]+d,j<3?-50:j<7?-127:0,j<3?50:127);return;}if(!deep[0]&&deep_page<4){if(!deep[3]&&!deep[7]&&!deep[11])for(int j=0;j<3;j++){deep[1+4*j]=va_shape;deep[2+4*j]=24;deep[3+4*j]=j==0?127:64;deep[4+4*j]=pwm;}deep[0]=1;}if(deep_page<4){i=1+(deep_page-1)*4+k;hi=k==0?8:k==1?48:127;}else if(k==3){deep[0]=limit(deep[0]+d,0,1);return;}else{i=3+4*k;if(!deep[0])return;}}
 else if(engine==ENGINE_FOLD){if(deep_page>=3){int j=(deep_page-3)*4+k;fold_detail[j]=limit(fold_detail[j]+d,j>=4&&j<=6?-127:0,127);return;}if(deep_page==1){i=13+k;hi=k==0?4:k==1?8:127;if(!deep[13]&&k==0&&d>0){deep[18]=127;deep[16]=64;}}else{i=k==0?17:k==1?18:k==2?15:16;}}
 else if(engine==ENGINE_NOISE){if(deep_page>=3){int j=(deep_page-3)*4+k;dust_detail[j]=limit(dust_detail[j]+d,0,j==1||j==4||j==7?7:127);return;}i=deep_page==1?(k==0?19:k==1?20:k==2?21:22):(k==0?22:k==1?23:k==2?19:21);hi=i==20||i==23?7:127;}
 if(i>=0)deep[i]=limit(deep[i]+d,0,hi);}
static void engine_params(void){
 if(engine==ENGINE_TABLE&&terrain_page>=4){const char *l[]={"PH MOD","SPREAD","OCTAVE","RECTIFY","CONTR","SINE","3RD H","GAIN"};int j=(terrain_page-4)*4;int v[]={terrain_detail[j],terrain_detail[j+1],terrain_detail[j+2],terrain_detail[j+3]};bar_params(l+j,v);return;}
 if(engine==ENGINE_NOISE&&deep_page>=3){const char *l[]={"R3 MIX","R3 RAT","R3 BND","R4 MIX","R4 RAT","R4 BND","TREMOLO","RATE","SPARSE","SMOOTH","SINE","GAIN"};int j=(deep_page-3)*4;int v[]={dust_detail[j],dust_detail[j+1],dust_detail[j+2],dust_detail[j+3]};bar_params(l+j,v);return;}
 if(engine==ENGINE_FOLD&&deep_page>=3){const char *l[]={"2ND H","3RD H","ASYM","PRE GN","LFO2","AMPENV","BIASLF","DUAL","SINE","SUB","PST GN","DRY IN"};int j=(deep_page-3)*4;int v[]={fold_detail[j],fold_detail[j+1],fold_detail[j+2],fold_detail[j+3]};bar_params(l+j,v);return;}
 if(engine==ENGINE_VA&&deep_page>=5){const char *l[]={"CENT 1","CENT 2","CENT 3","SUBTRM","LFO C1","LFO C2","LFO C3","BOOST"};int j=(deep_page-5)*4;int v[]={pulse_detail[j],pulse_detail[j+1],pulse_detail[j+2],pulse_detail[j+3]};bar_params(l+j,v);return;}
 if(deep_page&&deep_count()>1){const char *l[4];int v[4];if(engine==ENGINE_VA){if(deep_page<4){int b=1+(deep_page-1)*4;const char *q[]={"SHAPE","SEMI","LEVEL","COLOR"};for(int k=0;k<4;k++){l[k]=q[k];v[k]=deep[b+k];}if(!deep[0]&&!deep[3]&&!deep[7]&&!deep[11]){v[0]=va_shape;v[1]=24;v[2]=deep_page==1?127:64;v[3]=pwm;}v[1]-=24;}else{const char *q[]={"OSC 1","OSC 2","OSC 3","DEEP"};for(int k=0;k<4;k++)l[k]=q[k];v[0]=deep[3];v[1]=deep[7];v[2]=deep[11];v[3]=deep[0];}}else if(engine==ENGINE_FOLD){const char *q[]={"STAGES","SHAPE","GAIN","BIAS"};int a[]={13,14,15,16};if(deep_page==2){q[0]="ENV";q[1]="MIX";q[2]="GAIN";q[3]="BIAS";a[0]=17;a[1]=18;}for(int k=0;k<4;k++){l[k]=q[k];v[k]=deep[a[k]];}}else{const char *q[]={"MIX","RATIO","BAND","AM"};int a[]={19,20,21,22};if(deep_page==2){q[0]="AM";q[1]="RATE";q[2]="MIX";q[3]="BAND";a[0]=22;a[1]=23;a[2]=19;a[3]=21;}for(int k=0;k<4;k++){l[k]=q[k];v[k]=deep[a[k]];}}bar_params(l,v);return;}
 if(engine==ENGINE_FUSION&&fusion_page==16){const char *l[]={"A>B PM","B>A PM","A>B AM","DAMP"};int v[]={cross[0],cross[1],cross[2],cross[3]};bar_params(l,v);return;}
 if((engine==ENGINE_TABLE&&terrain_page==3)||(engine==ENGINE_FUSION&&fusion_page>=14)){int b=engine==ENGINE_FUSION&&fusion_page==15;const char *l[]={"LAYER","RATIO","SHIFT","BAND"};int v[]={spectral[b][0],spectral[b][1]+1,spectral[b][2],spectral[b][3]};bar_params(l,v);return;}

 if((engine==ENGINE_TABLE&&terrain_page)||(engine==ENGINE_FUSION&&fusion_page>=10)){int b=engine==ENGINE_FUSION&&(fusion_page>=12),p=engine==ENGINE_TABLE?terrain_page:1+(fusion_page&1);if(p==1){const char *l[]={"WARP","UNISON","SCAN","RATE"};int v[]={wt_warp[b],wt_unison[b],wt_scan[b],wt_rate[b]};bar_params(l,v);}else{const char *l[]={"RANDOM","SYNC","SOFT","POS"};int v[]={wt_random[b],wt_sync[b],wt_tilt[b],table_pos[b]};bar_params(l,v);}return;}

 const char *fm_l[]={"RATIO","INDEX","FDBK","DRIFT"};int fm_v[]={fm_ratio,fm_index,feedback,drift};
 if(engine==ENGINE_FM){
 if(fm_page==0)bar_params(fm_l,fm_v);
 else if(fm_page==1){const char *l[]={"OP","RATIO","LEVEL","WAVE"};int v[]={op_selected+1,op_ratio[op_selected],op_level[op_selected],op_wave[op_selected]+1};bar_params(l,v);rect(177,203,54,16,BLACK);text(179,203,((const char*[]){"SIN","TRI","2H","1+3H","1+5H","1+2+3","RECT","PHASE"})[op_wave[op_selected]],INK,FONT_SMALL);}
 else if(fm_page==2){const char *l[]={"CUTOFF","RESO","DRIVE","TYPE"};int v[]={tone,resonance,drive,filter_type+1};bar_params(l,v);rect(177,203,54,16,BLACK);text(179,203,((const char*[]){"LP2","HP","BP","NOTCH","LP1","DRY","LADDER","ACIDBP"})[filter_type],INK,FONT_SMALL);}
 else if(fm_page==3){const char *l[]={"ATT","DEC","SUS","REL"};int v[]={mod_attack,mod_decay,mod_sustain,mod_release};bar_params(l,v);}
 else if(fm_page==6){const char *l[]={"OP","RATIO","PHASE","WAVE"};int v[]={op_selected+1,op_ratio[op_selected],fm_detail[op_selected][0],op_wave[op_selected]+1};bar_params(l,v);}
 else if(fm_page==7){const char *l[]={"OP","HARM","DRIVE","LEVEL"};int v[]={op_selected+1,fm_detail[op_selected][1],fm_detail[op_selected][2],op_level[op_selected]};bar_params(l,v);}
 else if(fm_page==5){const char *l[]={"ATT","DEC","SUS","REL"};int v[]={op_adsr[op_selected][0],op_adsr[op_selected][1],127-op_adsr[op_selected][2],op_adsr[op_selected][3]};bar_params(l,v);}
 else {const char *l[]={"HARM","MIX","INDEX","FDBK"};int v[]={harmonic,carrier_mix,fm_index,feedback};bar_params(l,v);}return;}
 if(engine==ENGINE_VA){const char *l[]={"SHAPE","DETUN",va_shape==4?"OCT MIX":va_shape==5?"PHASE":va_shape>=6?"COLOR":"PWM","SUB"};int v[]={va_shape+1,detune,pwm,sub};bar_params(l,v);rect(6,203,54,16,BLACK);text(8,203,shapes[va_shape],INK,FONT_SMALL);return;}
 if(engine==ENGINE_FUSION&&fusion_page==9){const char *l[]={"RING","MIX","MOD","TONE"};int v[]={ring_amount,blend,mix_mod,tone};bar_params(l,v);return;}
 if(engine==ENGINE_FUSION&&fusion_page==0){const char *l[]={"SRC A","SRC B","MIX%","MOD%"};int v[]={source[0],source[1],blend*100/127,mix_mod*100/127};bar_params(l,v);for(int i=0;i<2;i++){rect(6+i*57,203,54,16,BLACK);text(8+i*57,203,source_names[source[i]],INK,FONT_SMALL);}return;}
 if(engine==ENGINE_FUSION&&fusion_page>=7&&fusion_page<9){const char *l[]={"ATT","DEC","SUS","REL"};int v[]={mod_attack,mod_decay,mod_sustain,mod_release};if(fusion_page==8)for(int j=0;j<4;j++)v[j]=mod_b[j];bar_params(l,v);return;}
 if(engine==ENGINE_FUSION&&fusion_page>=3){int b=(fusion_page==4||fusion_page==6);if(fusion_page<=4){const char *l[]={"ALG","FDBK","HARM","C MIX"};int v[]={1+(b?algorithm_b:algorithm),b?feedback_b:feedback,b?harmonic_b:harmonic,b?carrier_mix_b:carrier_mix};bar_params(l,v);}else{const char *l[]={"OP","RATIO","LEVEL","WAVE"};int v[]={op_selected+1,b?op_ratio_b[op_selected]:op_ratio[op_selected],b?op_level_b[op_selected]:op_level[op_selected],1+(b?op_wave_b[op_selected]:op_wave[op_selected])};bar_params(l,v);}return;}
 int b=engine==ENGINE_FUSION&&fusion_page==2,src=engine==ENGINE_FUSION?source[b]:engine==ENGINE_TABLE?4:engine==ENGINE_FOLD?5:6;
 const char *l[]={"RATIO","INDEX","TONE","DRIFT"};int v[]={b?ratio_b:fm_ratio,b?index_b:fm_index,tone,drift};
 if(engine==ENGINE_FUSION){v[2]=source_tone[b];v[3]=source_drift[b];}
 if(src>=1&&src<=3){l[0]="WAVE";l[1]="DETUN";v[0]=src;v[1]=b?detune_b:detune_a;}
 if(src==4){l[0]="BANK";l[1]="POS";v[0]=table_bank[b]+1;v[1]=table_pos[b];}
 if(src==5){l[0]="FOLD";l[1]="BIAS";v[0]=fold_amount[b];v[1]=fold_bias[b];}
 if(src==6){l[0]="TYPE";l[1]="COLOR";v[0]=noise_type[b]+1;v[1]=noise_color[b];}
 bar_params(l,v);if(src==6){rect(6,203,54,16,BLACK);text(8,203,((const char*[]){"WHITE","DARK","PULSE","TUNED","AIR","CRUSH"})[noise_type[b]],INK,FONT_SMALL);}
}
static int energy(void){static int q;int e=0,peak=0;for(int i=0;i<VOICES;i++)e+=voice[i].amp;unsigned pos=scope_pos;for(int i=0;i<128;i+=4){int a=scope[(pos+i)&127];if(a<0)a=-a;if(a>peak)peak=a;}int target=limit(e/1000+peak/1400,0,35)*256;q+=(target-q)/(target>q?2:5);return q/256;}
/* Cinematic overlays: bounded geometry and analytic trails, no extra framebuffer. */
static uint16_t gray(int g){g=limit(g,0,240);return RGB(g,g,g);}
static void scene_grid(int y){for(int x=12;x<232;x+=18){pixel(x,y,FAINT);pixel(x,y+4,FAINT);}line(8,y+8,26,y+8,DIM);line(214,y+8,231,y+8,DIM);}
/* Eight low-cost scope spectral bins. Display only, no DSP state changes. */
static int spec_smooth[8];static int8_t spec_basis[64];
static void spectrum_update(void){
 unsigned pos=scope_pos;int16_t snap[64];for(int k=0;k<64;k++)snap[k]=(scope[(pos+2*k)&127]/16)*(k<32?k:63-k)/32;
 const unsigned bins[8]={1,2,3,5,8,12,18,26};
 for(int j=0;j<8;j++){int32_t re=0,im=0;for(int k=0;k<64;k++){unsigned a=((unsigned)k*bins[j])&63;int v=snap[k];re+=v*spec_basis[(a+16)&63];im+=v*spec_basis[a];}int m=(re<0?-re:re)+(im<0?-im:im);int h=limit(m/18000,0,15)*16;spec_smooth[j]+=(h-spec_smooth[j])/(h>spec_smooth[j]?2:4);}
}
static void spectrum_strip(int y){for(int j=0;j<8;j++){int h=spec_smooth[j]/16,x=12+j*27;line(x,y,x+19,y,FAINT);for(int k=0;k<h;k+=3)rect(x,y-k,19,1,gray(85+k*10));}}
/* 3D chamber: four real feedback taps drive the vertices and brightness. */
static void chamber(int infinite,uint32_t t,int e){
 int px[12],py[12];int amp[4];for(int j=0;j<4;j++){int v=room_lp[j];amp[j]=limit((v<0?-v:v)/100,0,18);}
 for(int layer=0;layer<8;layer++){int nx[12],ny[12];int r=13+layer*8;uint32_t rot=t/3+(uint32_t)layer*0x05000000u;for(int j=0;j<12;j++){uint32_t a=(uint32_t)j*357913941u+rot;int q=r+sine(a*3u+t)*(3+(infinite?shimmer:room_motion)/16+e/8)/32768+amp[j&3]/3;int x=120+sine(a+0x40000000u)*q*3/2/32768,y=infinite?limit(121+sine(a)*q/2/32768+(layer-3)*6,79,163):119+sine(a)*q/3/32768+(layer-3)*3;nx[j]=x;ny[j]=y;}
 for(int j=0;j<12;j++){int k=(j+1)%12;line(nx[j],ny[j],nx[k],ny[k],gray(62+layer*22));if(layer&&j%2==0)line(px[j],py[j],nx[j],ny[j],gray(38+amp[j&3]*6));if(layer==7&&j%3==0)rect(nx[j]-1,ny[j]-1,3,3,INK);px[j]=nx[j];py[j]=ny[j];}}
 if(infinite){
  for(int j=0;j<20;j++){uint32_t a=t*(1+(j%3))+(uint32_t)j*214748365u;int r=18+j*4;int x=120+sine(a+0x40000000u)*r/32768,y=limit(120+sine(a)*r/2/32768,78,165);rect(x,y,1+(j%5==0),1+(j%5==0),gray(90+shimmer));}
  if(freeze)text(8,78,"FROZEN",INK,FONT_SMALL);
 }
 if(!infinite)for(int j=0;j<4;j++){int h=amp[j];rect(24+j*58,151-h/2,18,2+h/2,gray(95+h*7));}
}
/* Parameter-driven editor diagrams, bounded to the central viewport. */
static int detail_visual(uint32_t t,int e){
 int p=engine==ENGINE_FM?fm_page:engine==ENGINE_FUSION?fusion_page:engine==ENGINE_TABLE?terrain_page:deep_page;
 if(!p || (engine==ENGINE_FM&&p==5))return 0;
 if(engine==ENGINE_TABLE&&p<4)return 0;
 if(engine==ENGINE_FUSION&&p<14)return 0;
 if(engine==ENGINE_FM&&p<6)return 0;
 for(int j=0;j<4;j++){
  int x=13+j*56, v=limit(visual_values[j],-127,127),a=v<0?-v:v;
  int cx=x+23; uint32_t ph=t/4+(uint32_t)j*0x40000000u;
  line(x,125,x+46,125,FAINT);line(cx,83,cx,166,FAINT);
  if((p+j)%3==0){int px=x,py=125;for(int k=0;k<=46;k++){uint32_t q=(uint32_t)k*93368854u;int y=125+sine(q*(1u+(unsigned)a/32)+ph)*(5+a/5+e/12)/32768;y=limit(y,84,165);if(k)line(px,py,x+k,y,INK);px=x+k;py=y;}}
  else if((p+j)%3==1){int r=5+a/8;orbit(cx,125,r,4+a/5,0,DIM);int yy=125+sine(ph)*(4+a/5)/32768;int xx=cx+sine(ph+0x40000000u)*r/32768;rect(xx-1,yy-1,3,3,INK);}
  else {for(int k=0;k<5;k++){int h=limit((a*(k+1)/5+e/3)/4,1,36);int xx=x+3+k*9;rect(xx,125-h,5,h,gray(80+k*35));rect(xx,128,5,h/2,FAINT);}}
  if(v<0)line(cx-a*22/127,169,cx,169,INK);else line(cx,169,cx+a*22/127,169,INK);
 }
 return 1;
}
static void animate_scene(void){
 if(page==LFO&&lfo_page==2)return;
 if(graphics_paused){rect(0,76,240,100,BLACK);center(116,"GRAPHICS PAUSED",DIM,FONT_SMALL);return;}
 uint32_t t=millis()*1717987u;unsigned tl,tp,tc;audio_timing(&tl,&tp,&tc);int e=energy(),stride=diag_voices>=3?(tl>4800?4:2):1;static uint32_t last_spec;
 if((((page==SYNTH||page==LIVE)&&engine==ENGINE_TABLE)||(page==FX&&fx_page>=3))&&(stride==1||millis()-last_spec>=128)){spectrum_update();last_spec=millis();}
 rect(0,76,240,100,BLACK);
 if(page==SYNTH||page==LIVE){
  if(detail_visual(t,e))return;
  if(engine==ENGINE_FM&&fm_page==5){int j=op_selected,a=op_adsr[j][0],d=op_adsr[j][1],ss=127-op_adsr[j][2],r=op_adsr[j][3];char b[12];format_int(b,j+1);text(12,78,"OP",DIM,FONT_SMALL);text(36,78,b,INK,FONT_SMALL);int ax=25+a/3,dx=ax+15+d/3,rx=220-15-r/3,sy=166-ss*70/127;line(12,166,228,166,FAINT);line(12,166,ax,96,INK);line(ax,96,dx,sy,INK);line(dx,sy,rx,sy,INK);line(rx,sy,228,166,INK);for(int v=0;v<VOICES;v++){int q=voice[v].op_env[j]>>8;rect(12,170+v,limit(q*216/7620,0,216),1,DIM);}}
  else if(engine==ENGINE_FM){
   for(int j=0;j<6;j++){
    uint32_t angle=t/6+(uint32_t)j*0x2aaaaaabu+(t/64)*(uint32_t)drift;
    int cs=sine(angle+0x40000000u),sn=sine(angle),px=0,py=0;
    int base=algorithm==0?13+j*8:algorithm==1?23+(j%2)*12:algorithm==2?17+(j/2)*15:algorithm==4?18+(j%3)*12:algorithm==5?22+j*6:algorithm==6?42+(j%2)*9:algorithm==7?17+(j%2)*12:29+j*3;
    int ox=algorithm==1?sine((uint32_t)(j/2)*1431655765u+0x40000000u)*31/32768:algorithm==3?sine((uint32_t)j*715827882u+0x40000000u)*17/32768:0;
    if(algorithm==4)ox=j<3?-42:42;else if(algorithm==7)ox=(j/2-1)*48;else if(algorithm==5)ox=(j-2)*7;
    int oy=algorithm==1?sine((uint32_t)(j/2)*1431655765u)*13/32768:algorithm==3?sine((uint32_t)j*715827882u)*12/32768:0;
    uint16_t color=(fm_page==1?j==op_selected:j==5)?INK:RGB(95+op_level[j],95+op_level[j],95+op_level[j]);
    /* A dim offset orbit gives motion depth without retaining pixels. */
    if(j%2==0&&stride<4){int tx=120+ox+sine(angle-0x10000000u)*7/32768;orbit(tx,111+oy,base+e/5,limit(base/3,3,18),j%3,gray(42+j*9));}
    for(int k=0;k<=96;k+=stride){
      uint32_t p=(uint32_t)k*44739243u;
      int r=base+e/5+sine(p*(uint32_t)(fm_ratio+op_ratio[j])+t+(uint32_t)j*0x40000000u)*fm_index/110000+sine(p*13u-t)*feedback/240000;
      int x=sine(p+0x40000000u)*r/32768,y=sine(p)*r*(40+tone/2)/3276800;
      int xx=120+ox+(x*cs-y*sn)/32768,yy=111+oy+(x*sn+y*cs)/65536;
      xx=limit(xx,10,229);yy=limit(yy,77,145);if(k)line(px,py,xx,yy,color);px=xx;py=yy;
    }
    uint32_t p=t*(uint32_t)op_ratio[j]+(uint32_t)j*0x40000000u;int x=sine(p+0x40000000u)*base/32768,y=sine(p)*base/65536;
    rect(118+ox+(x*cs-y*sn)/32768,limit(109+oy+(x*sn+y*cs)/65536,77,143),3,3,INK);
   }
   orbit(120,111,3+e/5,3+e/5,0,INK); orbit(120,111,8+e/4,5+e/6,0,DIM);
   line(12,161,227,161,FAINT);for(int x=12;x<228;x+=18){pixel(x,151,DIM);pixel(x,171,DIM);}unsigned pos=scope_pos;int py=161;
   for(int k=0;k<128;k++){int y=161-limit(scope[(pos+k)&127]/650,-14,14);int x=12+k*215/127;if(k)line(12+(k-1)*215/127,py,x,y,INK);py=y;}
  }else if(engine==ENGINE_VA){
   /* Oscillator ribbon: transverse ties give the layered waveform depth. */
   int lastx[57],lasty[57];
   for(int j=0;j<7;j++){int py=0,px=0,w=112+j*17,cy=88+j*13;
    for(int k=0;k<=56;k++){uint32_t p=(uint32_t)k*76695845u+t+(uint32_t)j*(0x10000000u+t/512*detune);int q=j==6?sine(p/2):va_shape==2?(p<((uint32_t)(16+pwm*96/127)<<25)?22000:-22000):analog(p,va_shape);int x=120-w/2+k*w/56,y=limit(cy+q*(j==6?4+sub/12:7+e/5)/32768,77,175);if(k)line(px,py,x,y,gray(65+j*27));if(j&&k%7==0)line(lastx[k],lasty[k],x,y,gray(40+j*8));lastx[k]=px=x;lasty[k]=py=y;}
   }
  }else if(engine==ENGINE_FUSION&&fusion_page>=7&&fusion_page<9){
   int b=fusion_page==8,a=b?mod_b[0]:mod_attack,d=b?mod_b[1]:mod_decay,s=b?mod_b[2]:mod_sustain,r=b?mod_b[3]:mod_release;
   if(source[b]!=0)center(77,"FM ENV / INACTIVE",DIM,FONT_SMALL);
   int ax=24+a/3,dx=ax+14+d/3,rx=220-14-r/3,sy=166-s*75/127;
   line(12,166,228,166,FAINT);line(12,166,ax,89,INK);line(ax,89,dx,sy,INK);line(dx,sy,rx,sy,INK);line(rx,sy,228,166,INK);
   int m=0;for(int j=0;j<VOICES;j++){int q=b?voice[j].mod_env_b:voice[j].mod_env;if(q>m&&voice[j].amp)m=q;}rect(12,175,216*m/1950720,3,INK);
  }else if(engine==ENGINE_FUSION){
   if(fusion_page==16){int a=cross[0],b=cross[1];for(int j=0;j<7;j++){int y=83+j*12,px=0,py=0;for(int k=0;k<=60;k++){uint32_t q=(uint32_t)k*71582788u+t;int x=25+k*190/60,yy=y+sine(q+(uint32_t)sine(q*2u+t)*(a+b+1)*128u)*(3+cross[2]/16+e/8)/32768;if(k)line(px,py,x,yy,gray(65+j*26));px=x;py=yy;}}spectrum_strip(175);return;}
   if(fusion_page>=3&&fusion_page<7){int b=(fusion_page==4||fusion_page==6);center(77,source[b]!=0?"FM SETTINGS / INACTIVE":algorithms[b?algorithm_b:algorithm],INK,FONT_SMALL);}
   for(int j=0;j<2;j++){int cx=62+j*116;orbit(cx,108,30,30,0,DIM);for(int k=0;k<3;k++){int r=33+k*4;orbit(cx,108,r,limit(r/2+e/5,8,21),k%3,gray(55+k*30));}int py=0;for(int x=0;x<56;x+=2){uint32_t p=(uint32_t)x*150000000u+t;int y=108+(source[j]==4?wt_one(p,j,wt_position[j]):source_sample(source[j],p,0,j?ratio_b:fm_ratio,j?index_b:fm_index,j))*18/32768;if(x)line(cx-28+x-2,py,cx-28+x,y,INK);py=y;}line(cx,134,120,146,DIM);}
   for(int j=0;j<4;j++){uint32_t p=t+(uint32_t)j*0x40000000u;int x=92+j*18,y=145+sine(p)*(3+ring_amount/16)/32768;rect(x,y,2,2,gray(100+blend));}if(ring_amount)orbit(120,125,8+ring_amount/8,5+e/8,0,INK);
   unsigned pos=scope_pos;int py=161;line(15,161,225,161,FAINT);for(int k=0;k<128;k++){int y=161-limit(scope[(pos+k)&127]/650,-14,14);int x=15+k*210/127;if(k)line(15+(k-1)*210/127,py,x,y,INK);py=y;}
  }else if(engine==ENGINE_TABLE){
   /* Full-bank perspective; center highlight uses the actual modulated position. */
   int prevx[49],prevy[49],pos=limit(wt_position[0],0,127),active=(pos*11+63)/127;
   for(int j=0;j<12;j++){int py=0,px=0,w=96+j*11;for(int k=0;k<49;k+=stride){uint32_t p=(uint32_t)k*89478485u+t;int x=120-w/2+k*w/48;int wp=j==active?pos:j*127/11;int y=limit(83+j*6+wt_one(p,0,wp)*(7+j/3+e/5)/32768,77,157);int g=j==active?240:48+j*12;if(k)line(px,py,x,y,gray(g));if(j&&k%8==0)line(prevx[k],prevy[k],x,y,gray(35+j*4));prevx[k]=px=x;prevy[k]=py=y;}}
   spectrum_strip(174);
  }else if(engine==ENGINE_FOLD){
   /* Folded ribbon in polar coordinates: successive contours expose folding. */
   int lastx[65],lasty[65];for(int j=0;j<8;j++){int px=0,py=0;for(int k=0;k<=64;k++){uint32_t p=(uint32_t)k*67108864u,ph=p+t/3;int r=24+j*9+fold_sample(p*2u+t-(uint32_t)j*55000000u,limit(fold_amount[0]+j*3,0,127),fold_bias[0])*(5+e/5)/32768;int x=120+sine(ph+0x40000000u)*r/32768,y=limit(125+sine(ph)*r/2/32768,77,175);if(k)line(px,py,x,y,gray(62+j*24));if(j&&k%8==0)line(lastx[k],lasty[k],x,y,gray(40+j*7));lastx[k]=px=x;lasty[k]=py=y;}}
  }else if(engine==ENGINE_NOISE){
   /* Dust streams: deterministic particles trace four slowly rotating arms. */
   for(int j=0;j<192;j++){int arm=j&3,step=j/4;uint32_t a=t/5+(uint32_t)arm*0x40000000u+(uint32_t)step*44000000u;int r=8+step*88/47;int q=r+sine((uint32_t)j*1640531527u+t)*(4+noise_color[0]/12+e/4)/32768;int x=120+sine(a+0x40000000u)*q/32768,y=limit(125+sine(a)*q/2/32768,77,174);int g=75+(sine((uint32_t)j*1640531527u-t)+32768)*150/65536;if(step%4==0){uint32_t old=a-0x03000000u;line(120+sine(old+0x40000000u)*q/32768,limit(125+sine(old)*q/2/32768,77,174),x,y,gray(g/2));}rect(x,y,1+(step%11==0),1+(step%11==0),gray(g));}orbit(120,125,5+e/4,3+e/8,0,DIM);
  }
 }else if(page==FX){
  if(fx_page==0){for(int j=0;j<2;j++){int x=65+j*110;orbit(x,120,34,34,0,INK);orbit(x,120,26,26,0,DIM);orbit(x,120,12,12,0,FAINT);for(int k=0;k<6;k++){uint32_t p=t*(1+j)+(uint32_t)k*715827882u;int xx=x+sine(p+0x40000000u)*30/32768,yy=120+sine(p)*30/32768;line(x+sine(p+0x40000000u)*13/32768,120+sine(p)*13/32768,xx,yy,k%2?DIM:INK);}}line(65,154,175,154,DIM);int pos=65+(millis()/8)%110;rect(pos,152,5,4,INK);}
  else if(fx_page==1){for(int j=0;j<7;j++){int py=0;for(int x=0;x<=210;x+=3){int y=120+sine((uint32_t)x*40904450u+t+(uint32_t)j*90000000u)*(7+fx[1][2]/10+j*3+e/6)/32768;if(x)line(15+x-3,py,15+x,y,gray(60+j*28));py=y;}}}
  else if(fx_page==6){
   for(int j=0;j<10;j++){int px=0,py=0;int rad=9+j*9;uint32_t spin=t/5+(uint32_t)j*0x08000000u;
    for(int k=0;k<=48;k++){uint32_t a=(uint32_t)k*89478485u+spin;int q=rad+sine(a*3u+t/2)*(3+bh_diff/24+e/10)/32768;int x=limit(120+sine(a+0x40000000u)*q/32768,8,231),y=limit(121+sine(a)*q/3/32768+(j-5)*2,79,165);if(k)line(px,py,x,y,gray(55+j*18));px=x;py=y;}
   }spectrum_strip(175);}
  else if(fx_page==5){
   /* Four moving grain streams, with stereo spread and audio-dependent curvature. */
   for(int j=0;j<4;j++){int px=0,py=0;uint32_t a0=t/4+(uint32_t)j*0x40000000u;int spread=10+cloud_width/3;int cx=120+(j-1)*spread-spread/2;int level=limit((j&1?cloud_r:cloud_l)/128,-18,18);
    for(int k=0;k<=64;k++){uint32_t a=(uint32_t)k*67108864u+a0;int r=12+cloud_size/5+sine(a*3u+t/2)*(5+e/3)/32768;int x=limit(cx+sine(a+0x40000000u)*r/32768,8,231),y=limit(123+sine(a*2u+a0)*r/2/32768+level,79,165);if(k)line(px,py,x,y,gray(65+j*35));if(k%16==0)rect(x-1,y-1,3,3,INK);px=x;py=y;}
   }spectrum_strip(175);}
  else if(fx_page==4||fx_page==3){chamber(fx_page==4,t,e);spectrum_strip(175);}
  else {for(int j=0;j<7;j++){int r=8+j*9+(millis()/32)%9;int g=limit(210-j*23+e,35,240);orbit(120,118,r,r*(35+fx[2][3]/3)/100,0,gray(g));}for(int j=0;j<8;j++){int x=14+j*27,h=(20-j*2)*(35+fx[2][0])/162;rect(x,151-h,16,h+1,gray(55+(7-j)*19));if((millis()/80)%8==j)rect(x,150-h,16,2,INK);}}
  if(fx_page<3){unsigned p=scope_pos;int py=166;for(int k=0;k<128;k++){int y=166-limit(scope[(p+k)&127]/1100,-9,9);int x=12+k*215/127;if(k)line(12+(k-1)*215/127,py,x,y,INK);py=y;}}
 }else if(page==ENV){
  int a=15+(env_page==1?filter_att:attack)/3,d=a+16+(env_page==1?filter_dec:decay)/3,r=220-15-(env_page==1?filter_rel:release)/3,sy=163-(env_page==1?filter_sus:sustain)*77/127;
  if(env_page==2){line(15,124,225,124,FAINT);int py=124-pitch_amt*36/48;int span=20+pitch_dec*190/127;for(int x=15;x<=225;x++){int y=124-pitch_amt*36/48*limit(span-(x-15),0,span)/span;if(x>15)line(x-1,py,x,y,INK);py=y;}return;}
  if(env_page==3){ /* schematic response curve, not a measured frequency response */
    int prev=0,fc=18+tone*174/127;
    for(int y=85;y<=165;y+=20)line(15,y,225,y,FAINT);
    for(int x=0;x<=210;x++){int z=x-fc,az=z<0?-z:z;int low=limit(42-z*(filter_type==6?4:2),0,80),band=limit(80-az*3,0,80),h=low;
      if(filter_type==1)h=80-low;else if(filter_type==2||filter_type==7)h=band;else if(filter_type==3)h=80-band;else if(filter_type==5)h=65;else if(filter_type==4)h=limit(42-z,0,80);
      if(filter_type!=5)h=limit(h+limit(18-az,0,18)*resonance/100,0,80);
      int y=165-h;if(x)line(14+x,prev,15+x,y,INK);prev=y;
    }line(15+fc,85,15+fc,165,DIM);return;}
  line(15,163,225,163,FAINT);line(15,163,a+15,83,INK);line(a+15,83,d+15,sy,INK);line(d+15,sy,r,sy,INK);line(r,sy,225,163,INK);rect(115,163-e*2,9,e*2,DIM);
 }else if(page==LFO){
  if(lfo_page==2)return;
  line(15,121,225,121,FAINT);int py=0;for(int x=0;x<210;x+=2){uint32_t p=(uint32_t)x*40904450u+(lfo_page?lfo_phase2:lfo_phase);int y=121+mod_shape(p,lfo_page?lfo2[2]:lfo_wave)*(10+(lfo_page?lfo2[1]:lfo_amount)/4)/32768;if(x)line(15+x-2,py,15+x,y,INK);py=y;}rect(118,119+(lfo_page?lfo_value2:lfo_value)*(10+(lfo_page?lfo2[1]:lfo_amount)/4)/32768,4,4,INK);
 }
}
static void animate(void){screen_clip(0,76,240,176);animate_scene();screen_clip(0,0,240,240);}
static void gen_graph(void){
 rect(0,76,240,102,BLACK);int cx=120,cy=124; char oct[12];format_int(oct,saved.octave);text(8,78,"OCT",DIM,FONT_SMALL);text(40,78,oct,INK,FONT_SMALL);
 uint32_t t=gen_frozen&&!gen_active?0:millis()*1300000u;int en=energy();for(int j=0;j<3;j++){orbit(cx,cy,19+j*13,19+j*13,0,FAINT);uint32_t a=t*(j+1);int r=19+j*13;int x=cx+sine(a+0x40000000u)*r/32768,y=cy+sine(a)*r/32768;rect(x,y,2,2,DIM);}if(gen_active){int r=5+en/3;orbit(cx,cy,r,r,0,DIM);}
 int px=0,py=0,firstx=0,firsty=0,have=0;
 for(int i=0;i<gen_length;i++){uint32_t a=(uint32_t)i*(0xffffffffu/gen_length+1u)-0x40000000u;int r=18+(gen_degree[i]%14)*2;int x=cx+sine(a+0x40000000u)*r/32768,y=cy+sine(a)*r/32768;
 if(gen_hit[i]){if(have)line(px,py,x,y,DIM);else{firstx=x;firsty=y;}px=x;py=y;have=1;}
 }
 if(have)line(px,py,firstx,firsty,DIM);
 for(int i=0;i<gen_length;i++){uint32_t a=(uint32_t)i*(0xffffffffu/gen_length+1u)-0x40000000u;int r=18+(gen_degree[i]%14)*2;int x=cx+sine(a+0x40000000u)*r/32768,y=cy+sine(a)*r/32768;
 if(gen_hit[i])rect(x-1,y-1,3,3,INK);else rect(x,y,1,1,DIM);
 if(gen_active&&!flow_active&&i==gen_step){line(cx,cy,x,y,INK);frame(x-4,y-4,9,9,INK);int r=6+en/4;orbit(x,y,r,r,0,DIM);}
 int bx=8+i*224/gen_length;rect(bx,173,224/gen_length-2,3,gen_active&&!flow_active&&i==gen_step?INK:gen_hit[i]?DIM:FAINT);
 }
}
static void gen_draw(void){center(28,"CONSTELLATION",INK,FONT_BIG);center(59,gen_modes[gen_mode],DIM,FONT_SMALL);text(8,59,gen_page?"2/2":"1/2",DIM,FONT_SMALL);gen_graph();
 if(!gen_page){const char *l[]={"ROOT","SCALE","DENS","MUT"};int v[]={gen_root,gen_scale,gen_density,gen_variation};bar_params(l,v);rect(6,203,54,16,BLACK);text(8,203,gen_roots[gen_root],INK,FONT_SMALL);rect(63,203,54,16,BLACK);text(65,203,gen_scales[gen_scale],INK,FONT_SMALL);}
 else {const char *l[]={"BPM","STEPS","GATE","OCT"};int v[]={gen_bpm,gen_length,gen_gate,gen_octaves};bar_params(l,v);}
 text(8,222,gen_frozen?"FROZEN / SAVE: UNLOCK":"SEL: GEN REC: MUT",DIM,FONT_SMALL);
}
static void step_graph(void){
 flow_pattern *p=step_pattern();int n=p->length?p->length:1,view=step_cursor>=16?16:0;
 /* Keep the edit cursor visible during playback. */
 rect(0,76,240,102,BLACK);int lo=48,hi=72;
 for(int i=0;i<p->length;i++)if(p->hit[i]||i==step_cursor){int pitch=slot_play_pitch(p->pitch[i],STEP_SLOT);if(pitch<lo)lo=pitch;if(pitch>hi)hi=pitch;}
 if(lo>hi){lo=48;hi=72;}if(hi-lo<12)hi=lo+12;
 for(int j=0;j<16;j++){int i=view+j,x=8+j*14;
  if(i>=n&&!step_record){frame(x,82,12,76,FAINT);continue;}
  if(i%4==0)line(x,82,x,157,DIM);else line(x,82,x,157,FAINT);
  if(i<p->length&&!p->hit[i]){if(i==step_cursor){int y=146-(slot_play_pitch(p->pitch[i],STEP_SLOT)-lo)*58/(hi-lo);frame(x+1,y,10,5,DIM);}else line(x+3,145,x+9,145,DIM);}
  if(i<p->length&&p->hit[i]){int y=146-(slot_play_pitch(p->pitch[i],STEP_SLOT)-lo)*58/(hi-lo);rect(x+1,y,10,5,INK);rect(x+1,155,10,p->vel[i]*8/127+1,DIM);}
  if(i==step_cursor)frame(x,80,13,82,INK);
  if(flow_active&&flow_pos==flow_cursor&&gen_step==i)rect(x+1,169,10,3,INK);
 }
 char b[12];format_int(b,gen_bpm);text(8,166,b,DIM,FONT_SMALL);text(40,166,"BPM",DIM,FONT_SMALL);
 text(76,166,view?"17-32":"01-16",INK,FONT_SMALL);char o[8];format_int(o,slot_octave[STEP_SLOT]);text(112,166,o,INK,FONT_SMALL);if(step_record)text(136,166,"REC NOTES",INK,FONT_SMALL);else text(136,166,flow_active?"PLAYING":"REC: RECORD",DIM,FONT_SMALL);
}
static void flow_graph(void){
 if(step_view){step_graph();return;}
 rect(0,76,240,102,BLACK);
 for(int i=0;i<flow_length;i++){
  int x=8+(i%4)*57,y=77+(i/4)*44,active=flow_active&&flow_pos==i;
  int slot=flow_order[i];flow_pattern *p=&flow_slots[slot];
  if(active)rect(x,y,52,40,INK);else frame(x,y,52,40,i==flow_cursor?INK:DIM);
  uint16_t c=active?BLACK:INK;char label[4]={'A','0',(char)('1'+slot),0};text(x+4,y+2,label,c,FONT_SMALL);
  char rep[8];format_int(rep,flow_repeat[i]);text(x+33,y+2,rep,c,FONT_SMALL);
  if(p->length){for(int j=0;j<p->length;j++){int bx=x+3+j*46/p->length;if(p->hit[j])rect(bx,y+20+(83-p->pitch[j])/5,1+(p->length<=16),3,c);if(active&&j==gen_step)rect(bx,y+35,2,3,c);}}
  else text(x+4,y+19,"EMPTY",c,FONT_SMALL);
  if(i==flow_cursor)rect(x+3,y+42,46,2,INK);
 }
 char bpm[12];format_int(bpm,gen_bpm);text(8,166,bpm,DIM,FONT_SMALL);text(45,166,"BPM",DIM,FONT_SMALL);char oct[12];format_int(oct,saved.octave);text(78,166,oct,INK,FONT_SMALL);
 if(flow_active){char n[12];format_int(n,flow_pass+1);text(112,166,"PASS",DIM,FONT_SMALL);text(165,166,n,INK,FONT_SMALL);}
 else text(112,166,flow_ready()?"LOOP READY":"FILL SLOTS",DIM,FONT_SMALL);
}
static void flow_draw(void){
 if(step_view){flow_pattern *p=step_pattern();int i=limit(step_cursor,0,GEN_MAX-1);char slot[4]={'A','0',(char)('1'+flow_order[flow_cursor]),0};
  center(28,"STEP",INK,FONT_BIG);text(8,59,slot,INK,FONT_SMALL);center(59,step_lock?gen_scales[step_lock-1]:"CHROMATIC",DIM,FONT_SMALL);text(208,59,gen_roots[slot_root_value(STEP_SLOT)],INK,FONT_SMALL);
  flow_graph();const char *l[]={"STEP",p->hit[i]?"NOTE":"OFF","VEL","LEN"};int v[]={i+1,slot_play_pitch(p->pitch[i],STEP_SLOT),p->vel[i],p->length};bar_params(l,v);
  text(8,222,step_record?"SEL REST / REC END":user_status==1?"SAVE PENDING":user_status==2?"SESSION SAVED":user_status==3?"SAVE FAILED":"ALG SCALE / PRE ROOT",DIM,FONT_SMALL);return;
 }
 center(28,"FLOW",INK,FONT_BIG);center(59,flow_active?"CHAIN PLAYING":gen_active?"GEN PLAYING":"PATTERN CHAIN",DIM,FONT_SMALL);flow_graph();const char *l[]={"POS","SLOT","REPT","LEN"};int v[]={flow_cursor+1,flow_order[flow_cursor]+1,flow_repeat[flow_cursor],flow_length};bar_params(l,v);text(8,222,playing_ui?"STOP TO EDIT":user_status==1?"SAVE PENDING":user_status==2?"SESSION SAVED":user_status==3?"SAVE FAILED":"REC: ARP / SEQ: STEP",DIM,FONT_SMALL);
}
static void signal_draw(void){
 if(signal_page==5){center(28,"MUTATION",INK,FONT_BIG);center(59,"MELODIC / RHYTHMIC",DIM,FONT_SMALL);rect(0,76,240,102,BLACK);center(91,"STEP / FLOW",INK,FONT_SMALL);center(119,(mutation_amount||rhythm_chance)?"ACTIVE":"OFF",INK,FONT_BIG);const char *l[]={"PITCH%","SEMI","GATE%","DEPTH"};int v[]={mutation_amount,mutation_range,rhythm_chance,rhythm_range};bar_params(l,v);text(8,222,seq_shortcut==2?"GLO: GROOVE / SEQ: BACK":"GATE DEPTH: 1-50 / TEMPORARY",DIM,FONT_SMALL);return;}

 if(signal_page==4){center(28,"GROOVE",INK,FONT_BIG);center(59,"SEQUENCER SWING",DIM,FONT_SMALL);rect(0,76,240,102,BLACK);center(91,signal_sync?"EXT CLOCK: STRAIGHT":"INTERNAL CLOCK",INK,FONT_SMALL);char n[12];format_int(n,50+groove_swing);center(119,n,INK,FONT_BIG);const char *l[]={"SWING","STEP","PROB","SLOT"};int v[]={50+groove_swing,groove_step+1,100-step_skip[groove_slot][groove_step],groove_slot+1};bar_params(l,v);rect(0,222,240,18,BLACK);text(8,222,seq_shortcut==2?"GLO: MUTATION / SEQ: BACK":"PROB: 0-100 / SLOT: A01-A08",DIM,FONT_SMALL);return;}
 if(signal_page==3){
  center(28,"WIRELESS",INK,FONT_BIG);center(59,"BLE MIDI / BIG SCREEN",DIM,FONT_SMALL);rect(0,76,240,102,BLACK);
#if FOMA_BLUETOOTH
  bt_status_t b;bt_status(&b);center(88,wireless_rc?"START FAILED":!wireless_on?"RADIO OFF":b.ble_state==BLE_READY?"MIDI READY":b.ble_state==BLE_CONNECTED?"CONNECTED":"ADVERTISING",INK,FONT_SMALL);
#else
  center(88,"RADIO UNAVAILABLE",INK,FONT_SMALL);
#endif
  center(116,mirror_enabled()?"MIRROR ENABLED":"MIRROR OFF",DIM,FONT_SMALL);center(144,"K1 RADIO / K2 MIRROR",DIM,FONT_SMALL);const char *l[]={"RADIO","MIRROR","-","-"};int v[]={wireless_on,mirror_enabled(),0,0};bar_params(l,v);return;
 }

 if(signal_page==2){center(28,"EXPRESSION",INK,FONT_BIG);center(59,"LIVE MACRO / MIDI",DIM,FONT_SMALL);rect(0,76,240,102,BLACK);int ch=signal_in?signal_in-1:0;const char *names[]={"WHEEL","PRESSURE","BEND","PEDAL"};int vals[]={wheel[ch],pressure[ch],(bend[ch]+8192)*127/16383,pedal[ch]*127};for(int j=0;j<4;j++){int y=80+j*23;text(8,y,names[j],INK,FONT_SMALL);frame(86,y,145,12,DIM);rect(88,y+2,141*vals[j]/127,8,INK);}const char *l[]={"TARGET","DEPTH","BEND","MACRO"};int v[]={perf_target,perf_depth,perf_range,perf_amount};bar_params(l,v);rect(6,203,54,16,BLACK);text(8,203,((const char *[]){"CUT","FM","MIX","DRIVE","TABLE","COLOR","RING"})[perf_target],INK,FONT_SMALL);rect(0,222,240,18,BLACK);text(8,222,"CC1 / PRESS / CC64",DIM,FONT_SMALL);return;}
 center(28,"SIGNAL",INK,FONT_BIG);center(59,signal_page?"CLOCK / PERFORMANCE":"MIDI / ROUTING",DIM,FONT_SMALL);
 rect(0,76,240,102,BLACK);uint32_t now=millis();
 frame(8,96,55,45,INK);frame(91,96,58,45,INK);frame(177,96,55,45,INK);
 text(19,110,"IN",INK,FONT_SMALL);text(99,110,"GEN",INK,FONT_SMALL);text(184,110,"OUT",INK,FONT_SMALL);
 line(63,118,91,118,DIM);line(149,118,177,118,DIM);
 if(signal_in_at&&now-signal_in_at<250)rect(64+(now-signal_in_at)/10,115,4,6,INK);
 if(signal_out_at&&now-signal_out_at<250)rect(150+(now-signal_out_at)/10,115,4,6,INK);
 char bpm[12];int tempo=gen_bpm;
#if FOMA_MIDI_CLOCK
 if(signal_sync)tempo=clock_bpm()/100;
#endif
 format_int(bpm,tempo);text(8,157,signal_sync?"EXT":"INT",DIM,FONT_SMALL);text(64,157,bpm,INK,FONT_SMALL);text(113,157,sequence_choice?"FLOW":"GEN",INK,FONT_SMALL);
 const char *l0[]={"IN CH","OUT CH","ROUTE","TRANS"},*l1[]={"SYNC","CLK OUT","BPM","SEQ"};int v0[]={signal_in,signal_out+1,signal_route,signal_transpose},v1[]={signal_sync,signal_clockout,gen_bpm,sequence_choice};bar_params(signal_page?l1:l0,signal_page?v1:v0);
 if(!signal_page){rect(6,203,54,16,BLACK);if(!signal_in)text(8,203,"OMNI",INK,FONT_SMALL);else {char n[12];format_int(n,signal_in);text(8,203,n,INK,FONT_SMALL);}rect(120,203,54,16,BLACK);text(122,203,((const char *[]){"BOTH","LOCAL","MIDI"})[signal_route],INK,FONT_SMALL);}
 else {rect(6,203,54,16,BLACK);text(8,203,((const char *[]){"INT","USB","TRS","ANY"})[signal_sync],INK,FONT_SMALL);rect(63,203,54,16,BLACK);text(65,203,signal_sync?"OFF":signal_clockout?"ON":"OFF",INK,FONT_SMALL);rect(177,203,54,16,BLACK);text(179,203,sequence_choice?"FLOW":"GEN",INK,FONT_SMALL);}
 rect(0,222,240,18,BLACK);text(8,222,user_status==1?"SAVE PENDING":user_status==2?"SESSION SAVED":user_status==3?"SAVE FAILED":"SEL: PAGE / SAVE: STORE",DIM,FONT_SMALL);
}
static void dna_graph(void){
 rect(8,70,224,109,BLACK);uint32_t t=millis()*1800000u;
 int px[2]={0,0},py[2]={0,0};
 for(int j=0;j<50;j++){int x=12+j*4;uint32_t ph=t+(uint32_t)j*107374182u+dna_id*1234567u;
 int a=19+dna_complexity/5+sine(ph/2+t)*(dna_instability/9)/32768;int y=124+sine(ph)*a/32768;int z=124-sine(ph)*a/32768;
 if(j%3==0){line(x,y,x,z,DIM);rect(x-1,y-1,3,3,INK);rect(x-1,z-1,3,3,INK);}if(j){line(px[0],py[0],x,y,INK);line(px[1],py[1],x,z,INK);}px[0]=px[1]=x;py[0]=y;py[1]=z;
 }
 if(dna_active){char n[12];format_int(n,dna_id);text(12,164,n,INK,FONT_SMALL);text(140,164,engines[engine],INK,FONT_SMALL);}else center(164,"SEL TO GENERATE",DIM,FONT_SMALL);
}
static uint32_t transition_at;static int transition_page=-1;static uint32_t transition_frame;
static void transition_draw(void){unsigned dt=millis()-transition_at;if(dt>=160)return;int n=limit(28-(int)dt*28/160,0,28);line(8,26,8+n,26,INK);line(231-n,26,231,26,INK);int x=8+(int)dt*223/160;line(limit(x-12,8,231),26,x,26,DIM);pixel(x,26,INK);}
static void diag_number(int y,const char *label,unsigned v){char b[12];format_int(b,(int)(v>999999u?999999u:v));text(12,y,label,DIM,FONT_SMALL);text(176,y,b,INK,FONT_SMALL);}
static void diag_draw(void){
#if FOMA_BLUETOOTH
 bt_status_t bt;bt_status(&bt);wireless_on=bt.ble_state!=BLE_OFF;
#endif
 unsigned last,peak,late;int real=audio_timing(&last,&peak,&late);
 center(28,wireless_on?"PERFORMANCE / BT ON":"PERFORMANCE / BT OFF",INK,FONT_SMALL);center(48,real?"AUDIO BUDGET 5804 US":"SIMULATOR / CPU N/A",DIM,FONT_SMALL);
 diag_number(65,"LAST US",last);diag_number(80,"PEAK US",peak);diag_number(95,"LATE BLOCKS",late);diag_number(110,"VOICES",diag_voices);diag_number(125,"SYNTH US",diag_synth_us);diag_number(140,"FX US",diag_fx_us);diag_number(155,"FX OVER SAMPLES",diag_clip);diag_number(170,"OUTPUT PEAK",diag_peak);
 text(8,184,graphics_paused?"GFX OFF":"GFX AUTO",INK,FONT_SMALL);char fb[12];unsigned f=diag_fx,n=0;while(f){n+=f&1u;f>>=1;}format_int(fb,n);text(85,184,"FX",DIM,FONT_SMALL);text(109,184,fb,INK,FONT_SMALL);text(132,184,"MIN G",DIM,FONT_SMALL);format_int(fb,(int)(diag_min_gain*100u/1024u));text(184,184,fb,INK,FONT_SMALL);text(216,184,"%",DIM,FONT_SMALL);
 diag_number(202,"VOICE STEALS",diag_steals);center(220,engine==ENGINE_FUSION?(fusion_economy?(pitch_amt?"PITCH: FULL / SAVE RESET":"K1: ECO / SAVE: RESET"):"K1: FULL / SAVE: RESET"):"REC: GFX / SAVE: RESET",DIM,FONT_SMALL);
}
static void draw_page(void) {
  clear(BLACK); int show_preset=page==HOME||page==SYNTH||page==LIVE||page==ENV;const char *heading=show_preset?(dna_active?"DNA PATCH":patch_name(preset)):"DRIFT STATE"; char short_heading[40];int nh=0,x=8;if(show_preset&&!dna_active){char b[4];preset_number(b,preset);text(8,5,b,INK,FONT_SMALL);x=40;} while(heading[nh]&&nh<38){short_heading[nh]=heading[nh];short_heading[nh+1]=0;if(text_width(short_heading,FONT_SMALL)>172-x)break;nh++;}short_heading[nh]=0; text(x,5,short_heading,INK,FONT_SMALL); frame(180,2,52,21,DIM); if(playing_ui)rect(182,4,48,17,INK);text(186,5,playing_ui?"PLAY":"STOP",playing_ui?BLACK:DIM,FONT_SMALL); line(8,25,231,25,DIM);
  if(page==HOME){
    for(int i=0;i<6;i++){int x=8+(i%3)*76,y=30+(i/3)*65; int active=i==selected; if(active)rect(x,y,70,61,INK);else frame(x,y,70,61,FAINT); uint16_t c=active?BLACK:INK; icon_draw(i+1,x+15,y+2,c); const char *labels[]={"SYNTH","ARP","SEQ","FX","MIDI","LIVE"};text(x+(70-text_width(labels[i],FONT_SMALL))/2,y+43,labels[i],c,FONT_SMALL);}
    center(159,dna_active?"DNA PATCH":library_families[patch_family[preset]],DIM,FONT_SMALL);
    const char *l[]={"CUTOFF","RESO","ENVAMT","TYPE"};int v[]={tone,resonance,filter_amt,filter_type+1};bar_params(l,v);rect(177,203,54,16,BLACK);text(179,203,((const char*[]){"LP2","HP","BP","NOTCH","LP1","DRY","LADDER","ACIDBP"})[filter_type],INK,FONT_SMALL);
    text(8,222,"ENV FILTER / REC LIB",DIM,FONT_SMALL); return;
  }
  if(page==DIAG){diag_draw();return;}
  if(page==ABOUT){center(35,"DRIFT STATE",INK,FONT_BIG);center(75,"V1.0 RC38 / FINAL",DIM,FONT_SMALL);center(110,"SIGNAL STATE STUDIO",INK,FONT_SMALL);center(137,"A WAR AT TARAWA",INK,FONT_SMALL);center(158,"awarattarawa.com",INK,FONT_SMALL);center(188,"BASED ON FOMA / GPL-3.0",DIM,FONT_SMALL);center(218,"SEL: PERFORMANCE",DIM,FONT_SMALL);return;}
  if(page==USER){center(28,"MEMORY",INK,FONT_BIG);center(55,"USER PATCHES / SESSION",DIM,FONT_SMALL);for(int i=0;i<USER_COUNT;i++){int x=8+i%2*114,y=76+i/2*27;uint16_t c=i==user_cursor?BLACK:INK;if(i==user_cursor)rect(x,y,110,24,INK);else frame(x,y,110,24,FAINT);char b[12];format_int(b,i+1);text(x+5,y+4,b,c,FONT_SMALL);text(x+28,y+4,session.used[i]?"PATCH":"EMPTY",c,FONT_SMALL);}center(190,user_status==1?"SAVE PENDING":user_status==2?"SAVED":user_status==3?"SAVE FAILED":"SELECT: SLOT / SEL: LOAD",INK,FONT_SMALL);center(218,"SAVE: STORE / EDIT: BACK",DIM,FONT_SMALL);return;}
  if(page==LIBRARY){center(28,"LIBRARY",INK,FONT_BIG);center(56,library_families[lib_family],INK,FONT_SMALL);int count=lib_count(),start=limit(lib_cursor-2,0,count>5?count-5:0);
    for(int j=0;j<5&&start+j<count;j++){int n=start+j,id=lib_item(n),y=76+j*23,active=n==lib_cursor;uint16_t c=active?BLACK:INK;if(active)rect(8,y,224,21,INK);else line(8,y+21,232,y+21,FAINT);char b[4];preset_number(b,id);text(12,y+2,b,c,FONT_SMALL);text(44,y+2,patch_name(id),c,FONT_SMALL);}
    char pos[12],total[12];format_int(pos,lib_cursor+1);format_int(total,count);text(8,198,pos,INK,FONT_SMALL);text(32,198,"/",DIM,FONT_SMALL);text(44,198,total,DIM,FONT_SMALL);text(76,198,"ALG GROUP / K3 +/-10",DIM,FONT_SMALL);center(218,"SELECT BROWSE / SEL LOAD",DIM,FONT_SMALL);return;}
  if(page==DNA){center(28,"DRIFT DNA",INK,FONT_BIG);center(56,dna_names[dna_family],INK,FONT_SMALL);dna_graph();const char *l[]={"FAMILY","COMPL","DRIFT","ENGINE"};int v[]={dna_family+1,dna_complexity,dna_instability,dna_target};bar_params(l,v);rect(177,203,54,16,BLACK);text(179,203,dna_targets[dna_target],INK,FONT_SMALL);text(8,222,"SEL: GEN / REC: MUT",DIM,FONT_SMALL);return;}
  if(page==SYNTH||page==LIVE){
    center(28,engines[engine],INK,FONT_BIG);center(59,engine==ENGINE_FUSION?((const char *[]){"MIX / SELECT PAGE","EDIT SOURCE A","EDIT SOURCE B","FM A / ALGORITHM","FM B / ALGORITHM","FM A / OPERATOR","FM B / OPERATOR","FM A / MOD ENV","FM B / MOD ENV","RING MODULATION","TABLE A / MOTION","TABLE A / SHAPE","TABLE B / MOTION","TABLE B / SHAPE","TABLE A / HARMONICS","TABLE B / HARMONICS","CROSS MODULATION"})[fusion_page]:engine==ENGINE_FM?(fm_page==7?"OPERATOR SCULPT":fm_page==6?"OPERATOR TUNING":fm_page==5?"OPERATOR ADSR":fm_page==4?"HARMONICS":fm_page==3?"MOD ENVELOPE":fm_page==2?"FILTER":fm_page==1?"OPERATOR":algorithms[algorithm]):engine==ENGINE_TABLE?(terrain_page==1?"SPECTRAL MOTION":terrain_page==2?"SPECTRAL SHAPE":terrain_page==5?"SPECTRAL OUTPUT":terrain_page==4?"SPECTRAL SCULPT":terrain_page==3?"HARMONIC LAYER":wt_group(table_bank[0])):deep_count()>1?deep_title():patch_name(preset),DIM,FONT_SMALL);engine_params();animate();
    {int pn=engine==ENGINE_FM?fm_page:engine==ENGINE_FUSION?fusion_page:engine==ENGINE_TABLE?terrain_page:deep_page, total=engine==ENGINE_FM?8:engine==ENGINE_FUSION?17:engine==ENGINE_TABLE?6:deep_count();char n[12];format_int(n,pn+1);text(8,31,n,INK,FONT_SMALL);format_int(n,total);text(211,31,n,DIM,FONT_SMALL);for(int j=0;j<total;j++)rect(8+j*224/total,176,224/total-2,2,j==pn?INK:FAINT);}

    text(8,222,engine==ENGINE_FUSION?"SEL / SELECT: PAGE":engine==ENGINE_FM?(fm_page==0?"MAIN > SEL: OP":fm_page==1?"OP > SEL: FILTER":fm_page==2?"FILTER > SEL: MOD ENV":fm_page==3?"MOD ENV > SEL: HARM":fm_page==4?"HARM > SEL: OP ADSR":"SELECT: OP / SEL: NEXT") :engine==ENGINE_TABLE?"SEL / SELECT: PAGE":"SEL / SELECT: PAGE",DIM,FONT_SMALL);return;
  }else if(page==ENV){
    center(34,((const char*[]){"AMP ENVELOPE","FILTER ENVELOPE","PITCH ENVELOPE","FILTER"})[env_page],INK,FONT_SMALL);
    const char *labels[4][4]={{"ATT","DEC","SUS","REL"},{"ATT","DEC","SUS","AMT"},{"PITCH","DEC","F REL","DRIVE"},{"CUTOFF","RESO","ENVAMT","TYPE"}};
    int vals[4][4]={{attack,decay,sustain,release},{filter_att,filter_dec,filter_sus,filter_amt},{pitch_amt,pitch_dec,filter_rel,drive},{tone,resonance,filter_amt,filter_type+1}};
    bar_params(labels[env_page],vals[env_page]);if(env_page==3){rect(177,203,54,16,BLACK);text(179,203,((const char*[]){"LP2","HP","BP","NOTCH","LP1","DRY","LADDER","ACIDBP"})[filter_type],INK,FONT_SMALL);}if(env_page==1||env_page==2){int x=env_page==1?179:8,n=env_page==1?filter_amt*24/127:pitch_amt*24/48;rect(x,219,48,2,FAINT);rect(x+24+(n<0?n:0),219,n<0?-n:n,2,INK);rect(x+24,218,1,4,INK);}animate();text(8,222,"SEL: PAGE / EDIT: SYNTH",DIM,FONT_SMALL);return;
  }else if(page==LFO){
    if(lfo_page==2){center(34,"MODULATION MATRIX",INK,FONT_SMALL);for(int i=0;i<4;i++){int y=66+i*29;rect(9,y-3,222,25,i==matrix_slot?FAINT:BLACK);text(14,y,mxsrc[matrix[i][0]],INK,FONT_SMALL);text(90,y,mxdst[matrix[i][1]],INK,FONT_SMALL);char q[12];format_int(q,matrix[i][2]);text(190,y,q,INK,FONT_SMALL);}const char *l[]={"SLOT","SOURCE","DEST","DEPTH"};int v[]={matrix_slot+1,matrix[matrix_slot][0],matrix[matrix_slot][1],matrix[matrix_slot][2]};bar_params(l,v);text(8,222,"SEL: LFO 1 / 2 / MATRIX",DIM,FONT_SMALL);return;}
    center(34,lfo_page?"LFO 2 / FUSION":"LFO 1 / GLOBAL",INK,FONT_SMALL);const char *l[]={"RATE","AMT","WAVE","DEST"};int v[]={lfo_rate,lfo_amount,lfo_wave+1,lfo_dest+1};if(lfo_page)for(int j=0;j<4;j++)v[j]=lfo2[j]+(j>=2);bar_params(l,v);animate();rect(120,203,54,16,BLACK);text(122,203,v[2]==1?"SINE":v[2]==2?"TRI":"PULSE",INK,FONT_SMALL);rect(177,203,54,16,BLACK);const char *dest1[]={"FM A","TONE","MIX","TABLE"},*dest2[]={"FM B","TAB B","MIX","PIT B"};if(engine==ENGINE_VA)dest1[3]="SHAPE";text(179,203,(lfo_page?dest2:dest1)[v[3]-1],INK,FONT_SMALL);text(8,222,"SEL: LFO 1 / 2",DIM,FONT_SMALL);return;
  }
  if(page!=FX&&page!=GEN&&page!=CHAIN&&page!=MIDI)text(8,32,pages[page],INK,FONT_SMALL);
  if(0){
  } else if(page==GEN){
    gen_draw();return;
  } else if(page==CHAIN){
    flow_draw();return;
  } else if(page==FX){
    const char *names[]={"TAPE / 1 OF 7","CHORUS / 2 OF 7","SPACE / 3 OF 7","ABYSS / 4 OF 7","INFINITE / 5 OF 7","CLOUD / 6 OF 7","BLACKHOLE / 7 OF 7"};
    const char *labels[7][4]={{"AGE","WEAR","WOW","FLUT"},{"MIX","RATE","DEPTH","WIDTH"},{"DELAY","TIME","FDBK","ROOM"},{"WET","DECAY","DAMP","MOTION"},{"SHIM","SHIFT","FREEZE","REV"},{"MIX","SIZE","MOTION","WIDTH"},{"MIX","DIFF","MOTION","WIDTH"}};
    center(28,"DECAY",INK,FONT_BIG);center(59,fx_page==2&&delay_sync?"SPACE / TEMPO SYNC":names[fx_page],DIM,FONT_SMALL);
    int v[4];if(fx_page==6){v[0]=bh_mix;v[1]=bh_diff;v[2]=bh_motion;v[3]=bh_width;}else if(fx_page==5){v[0]=cloud_mix;v[1]=cloud_size;v[2]=cloud_motion;v[3]=cloud_width;}else if(fx_page==4){v[0]=shimmer;v[1]=shimmer_interval;v[2]=freeze?127:0;v[3]=reverse_mix;}else if(fx_page==3){v[0]=fx[2][3];v[1]=room_decay;v[2]=room_damp;v[3]=room_motion;}else for(int j=0;j<4;j++)v[j]=fx[fx_page][j];bar_params(labels[fx_page],v);if(fx_page==4){rect(63,184,54,34,BLACK);text(65,184,"SHIFT",DIM,FONT_SMALL);text(65,203,((const char *[]){"+7","+12","+19","+24"})[shimmer_interval/32],INK,FONT_SMALL);}if(fx_page==2&&delay_sync){rect(63,184,54,34,BLACK);text(65,184,"DIV",DIM,FONT_SMALL);text(65,203,((const char *[]){"1/32","1/16","1/16D"})[v[1]/43],INK,FONT_SMALL);}animate();text(8,222,fx_bypass?"BYPASS / SAVE: ON":fx_page==2?"REC: SYNC / SAVE: BYPASS":"SEL: PAGE / SAVE: BYPASS",DIM,FONT_SMALL);return;
  } else if(page==MIDI){
    signal_draw();return;
  } else {for(int i=0;i<4;i++){int x=20+(i%2)*112,y=65+(i/2)*65;const char *n[]={"RATIO","INDEX","MACRO3","MACRO4"};value(x,y,n[i],i==0?fm_ratio:i==1?fm_index:i==2?tone:drift);rect(x,y+35,95,3,FAINT);rect(x,y+35,95*tone/127,3,INK);}}
  line(8,211,231,211,FAINT);text(8,219,"HOME",DIM,FONT_SMALL);text(160,219,"V1.0 RC30",DIM,FONT_SMALL);
}
static uint32_t boot_at; static int boot_active,boot_static;
static void boot_draw(void){
 uint32_t dt=millis()-boot_at;
 if(!boot_static){clear(BLACK);frame(8,8,224,224,FAINT);center(16,"DRIFT STATE",INK,FONT_BIG);
 center(140,"SIGNAL STATE STUDIO",INK,FONT_SMALL);center(165,"A WAR AT",INK,FONT_BIG);center(198,"TARAWA",INK,FONT_BIG);boot_static=1;}
 screen_clip(9,51,231,136);rect(9,51,222,85,BLACK);
 for(int j=0;j<8;j++){int px=0,py=0;uint32_t a=dt*700000u+(uint32_t)j*268435456u;int cs=sine(a+0x40000000u),sn=sine(a);for(int k=0;k<=80;k++){uint32_t p=(uint32_t)k*53687091u;int r=14+j*3+sine(p*3u+dt*1500000u)*3/32768;int x=sine(p+0x40000000u)*r/32768,y=sine(p)*r/65536;int xx=120+(x*cs-y*sn)/32768,yy=88+(x*sn+y*cs)/32768;if(k)line(px,py,xx,yy,RGB(90+j*20,90+j*20,90+j*20));px=xx;py=yy;}}
 for(int j=0;j<12;j++){uint32_t a=dt*900000u+(uint32_t)j*357913941u;int x=120+sine(a+0x40000000u)*72/32768,y=88+sine(a)*33/32768;pixel(x,y,gray(100+j*10));}line(20,127,45,127,FAINT);line(195,127,220,127,FAINT);
 screen_clip(0,0,240,240);
}
void setup(void) {
  init_sine_pairs();init_tables();wt_hd_init();for(int k=0;k<64;k++)spec_basis[k]=sine((uint32_t)k*67108864u)/256;gen_make(0);flow_capture();settings_load(&saved, sizeof saved);
  if (saved.octave < -2 || saved.octave > 2) {
    saved.octave = 0;
  }
  load_patch(saved.wave<PATCH_COUNT?saved.wave:0);
  restore_session();
  page=SYNTH;
  boot_at=millis();boot_active=1;boot_static=0;boot_draw();
#if FOMA_MIDI_CLOCK
  clock_tempo(gen_bpm*100);
  clock_follow(((const int[]){0,MIDI_USB,MIDI_TRS,MIDI_ANY})[signal_sync]);
  clock_send(signal_clockout&&!signal_sync);
#endif
  print("DRIFT STATE 1.0 RC30");
}

void loop(void) {
  static uint8_t held[KEY_COUNT],held_channel[KEY_COUNT],held_local[KEY_COUNT],held_sent[KEY_COUNT];
  static uint32_t changed_at;
  static uint32_t last_draw;
  static int redraw = 0;
  static int dirty;
  int base = KEY_FIRST_NOTE + 12 * saved.octave;
  uint8_t st, d1, d2;

  arp_keys=keys();if(!arp_keys)arp_phase=0;
  for (int k = 0; k < KEY_COUNT; k++) {
    if (key_pressed(k)) {
      held[k] = (uint8_t)(base + k); /* a key stops the note it started, whatever the octave is now */
      if(page==CHAIN&&step_view&&step_record){step_put(held[k],100,1,saved.octave);redraw=1;}
      int arp_only=gen_active&&!flow_active&&gen_mode==1;held_local[k]=!arp_only&&signal_route!=2;held_sent[k]=!arp_only&&signal_route!=1;held_channel[k]=signal_out;if(held_local[k])note_on(held[k],100);if(held_sent[k]){midi_send(0x90|held_channel[k],held[k],100);signal_out_at=millis();}
    }
    if (key_released(k)) {
      if(held_local[k])note_off(held[k]);if(held_sent[k])midi_send(0x80|held_channel[k],held[k],0);held_local[k]=held_sent[k]=0;
    }
  }

  while (midi_read(&st, &d1, &d2)) {
    if(st>=0xF0)continue;
    int ch=st&15,type=st&240;
    if(type==0xB0||type==0xE0||type==0xD0){
      int accepted=!signal_in||ch==signal_in-1;
      if(type==0xB0&&(d1==64||d1==120||d1==121||d1==123)){
        if(d1==64&&d2>=64){if(accepted)pedal[ch]=1;}
        else {pedal[ch]=0;for(int v=0;v<VOICES;v++)if(voice[v].generated==2+ch&&(voice[v].sustained||d1==120||d1==123)){voice[v].gate=0;voice[v].sustained=0;if(d1==120){voice[v].amp_q=0;voice[v].amp=0;voice[v].steal_left=0;voice[v].last_sample=0;}}}
        if(d1==121){bend[ch]=wheel[ch]=pressure[ch]=0;}
      }else if(accepted){if(type==0xE0)bend[ch]=(d1|(d2<<7))-8192;else if(type==0xD0)pressure[ch]=d1;else if(d1==1)wheel[ch]=d2;}
      if(accepted)signal_in_at=millis();continue;
    }
    if ((st & 0xF0) == 0x90 && d2) {
      if(signal_in && (st&15)!=signal_in-1)continue;
      signal_in_at=millis();if(page==CHAIN&&step_view&&step_record){step_put(d1,d2,1,saved.octave);redraw=1;}note_on_kind(d1,d2,2+(st&15));
    } else if ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90) {
      note_off_kind(d1,2+(st&15));signal_in_at=millis();
    }
  }

  int oct_delta=button_pressed(BTN_OCT_UP)-button_pressed(BTN_OCT_DOWN);
  if(oct_delta&&page==CHAIN&&step_view){slot_octave[STEP_SLOT]=limit(slot_octave[STEP_SLOT]+oct_delta,-2,2);redraw=dirty=1;changed_at=millis();oct_delta=0;}
  int oct = saved.octave + oct_delta;
  int pd=encoder(ENC_PRESETS), ad=encoder(ENC_ALGORITHM);
  if(limit(oct,-2,2)!=saved.octave){gen_release();saved.octave=limit(oct,-2,2);redraw=dirty=1;changed_at=millis();}
  if(pd&&page==CHAIN&&step_view){slot_root[STEP_SLOT]=(slot_root_value(STEP_SLOT)+pd%12+12)%12;slot_root_set[STEP_SLOT]=1;redraw=dirty=1;changed_at=millis();}else if(pd&&page==LIBRARY){lib_move(pd);redraw=1;}else if(pd){step_record=0;dna_active=0;load_patch((preset+pd%PATCH_COUNT+PATCH_COUNT)%PATCH_COUNT);saved.wave=preset;page=SYNTH;redraw=dirty=1;changed_at=millis();}
  if(ad&&page==LIBRARY){lib_group(ad);redraw=1;}else if(ad&&page==GEN){if(!gen_frozen){gen_mode=(gen_mode+ad%5+5)%5;gen_make(0);}redraw=1;}
  else if(ad&&page==CHAIN&&step_view){slot_root[STEP_SLOT]=slot_root_value(STEP_SLOT);slot_root_set[STEP_SLOT]=1;step_lock=(step_lock+ad%9+9)%9;redraw=dirty=1;changed_at=millis();}
  else if(ad&&page==DNA){dna_target=(dna_target+ad%7+7)%7;redraw=1;}
  else if(ad){step_record=0;deep_page=0;fm_page=0;fusion_page=0;terrain_page=0;engine=(engine+ad%ENGINE_COUNT+ENGINE_COUNT)%ENGINE_COUNT;page=SYNTH;redraw=1;}
  int oldpage=page,oldsel=selected;
  int delta=encoder(ENC_SELECT);
  if(page==USER&&delta){user_cursor=(user_cursor+delta%USER_COUNT+USER_COUNT)%USER_COUNT;user_status=0;redraw=1;}
  if(page==LIBRARY&&delta){lib_move(delta);redraw=1;}
  if(page==MIDI&&delta){signal_page=seq_shortcut==2?(signal_page==4?5:4):(signal_page+1)%6;redraw=1;}
  if(page==CHAIN&&delta&&!step_record&&(!playing_ui||(step_view&&flow_active==2&&flow_cursor==flow_pos))){if(step_view)step_edit(0,delta);else flow_cursor=(flow_cursor+delta%flow_length+flow_length)%flow_length;redraw=1;}
  if(page==GEN&&delta){gen_page=(gen_page+delta%2+2)%2;redraw=1;}
  if(page==USER&&button_pressed(BTN_SAVE)){pack_patch(&session.users[user_cursor]);env_copy(persistent.env[user_cursor+1],op_adsr);art_pack(user_cursor+1);motion_pack(user_cursor+1);cloud_pack(user_cursor+1);bh_pack(user_cursor+1);deep_pack(user_cursor+1);matrix_pack(user_cursor+1);spectral_pack(user_cursor+1);fm_pack(user_cursor+1);cross_pack(user_cursor+1);pulse_pack(user_cursor+1);fold_pack(user_cursor+1);dust_pack(user_cursor+1);terrain_pack(user_cursor+1);session.used[user_cursor]=1;dirty=1;changed_at=millis();user_status=1;redraw=1;}
  if((page==SYNTH||page==DNA||page==CHAIN||page==MIDI||page==ENV||page==LFO)&&button_pressed(BTN_SAVE)){if(page==CHAIN||page==MIDI){dirty=1;changed_at=millis();user_status=1;}else {page=USER;user_status=0;}redraw=1;}
  if(page==DIAG&&button_pressed(BTN_SAVE)){audio_timing_reset();diag_reset=1;redraw=1;}
  if(page==GEN&&button_pressed(BTN_SAVE)){gen_frozen=!gen_frozen;redraw=1;}
  if(page==FX&&delta){fx_page=(fx_page+delta%7+7)%7;redraw=1;}
  if(page==FX&&button_pressed(BTN_SAVE)){fx_bypass=!fx_bypass;redraw=1;}
  if(page==ENV&&delta){env_page=(env_page+delta%4+4)%4;redraw=1;}
  if(page==LFO&&delta){lfo_page=(lfo_page+delta%3+3)%3;redraw=1;}
  if(page==HOME&&button_pressed(BTN_SAVE)){page=DNA;redraw=1;}
  if(page==DNA&&delta){dna_family=(dna_family+delta%8+8)%8;redraw=1;}
  if(page==HOME&&delta)selected=(selected+delta%6+6)%6;
  if((page==SYNTH||page==LIVE)&&engine==ENGINE_FM&&delta){if(fm_page>=5)op_selected=(op_selected+delta%6+6)%6;else algorithm=(algorithm+delta%ALG_COUNT+ALG_COUNT)%ALG_COUNT;redraw=1;}
  if((page==SYNTH||page==LIVE)&&engine==ENGINE_FUSION&&delta){fusion_page=(fusion_page+delta%17+17)%17;redraw=1;}
  if((page==SYNTH||page==LIVE)&&engine==ENGINE_TABLE&&delta){terrain_page=(terrain_page+delta%6+6)%6;redraw=1;}
  if((page==SYNTH||page==LIVE)&&deep_count()>1&&delta){int n=deep_count();deep_page=(deep_page+delta%n+n)%n;redraw=1;}
  if(button_pressed(BTN_SEL)){if(page==ABOUT)page=DIAG;else if(page==USER){if(session.used[user_cursor]){unpack_patch(&session.users[user_cursor]);env_copy(op_adsr,persistent.env[user_cursor+1]);art_load(user_cursor+1);motion_load(user_cursor+1);cloud_load(user_cursor+1);bh_load(user_cursor+1);deep_load(user_cursor+1);matrix_load(user_cursor+1);spectral_load(user_cursor+1);fm_load(user_cursor+1);cross_load(user_cursor+1);pulse_load(user_cursor+1);fold_load(user_cursor+1);dust_load(user_cursor+1);terrain_load(user_cursor+1);page=SYNTH;} }else if(page==LIBRARY){dna_active=0;load_patch(lib_item(lib_cursor));saved.wave=preset;page=SYNTH;dirty=1;changed_at=millis();}else if(page==DNA){dna_generate(0);}else if(page==GEN){if(!gen_frozen)gen_make(0);}else if(page==MIDI)signal_page=seq_shortcut==2?(signal_page==4?5:4):(signal_page+1)%6;else if(page==CHAIN){if(!playing_ui||(step_view&&!step_record&&flow_active==2&&flow_cursor==flow_pos)){if(step_view){if(step_record)step_put(60+12*saved.octave+signal_transpose,100,0,saved.octave);else {flow_pattern *p=step_pattern();if(!p->length){step_init(p);p->length=16;}step_cursor=limit(step_cursor,0,p->length-1);p->hit[step_cursor]=!p->hit[step_cursor];}}else flow_cursor=(flow_cursor+1)%flow_length;}}else if(page==FX)fx_page=(fx_page+1)%7;else if(page==ENV)env_page=(env_page+1)%4;else if(page==LFO)lfo_page=(lfo_page+1)%3;else if(page==HOME){page=selected+1;if(page==CHAIN){step_view=1;step_cursor=0;sequence_choice=1;}}else if((page==SYNTH||page==LIVE)&&engine==ENGINE_FUSION)fusion_page=(fusion_page+1)%17;else if((page==SYNTH||page==LIVE)&&engine==ENGINE_FM)fm_page=(fm_page+1)%8;else if((page==SYNTH||page==LIVE)&&engine==ENGINE_TABLE)terrain_page=(terrain_page+1)%6;else if((page==SYNTH||page==LIVE)&&deep_count()>1)deep_page=(deep_page+1)%deep_count();else if(page==SYNTH||page==LIVE)engine=(engine+1)%ENGINE_COUNT;redraw=1;}
  if(button_pressed(BTN_EDIT))page=SYNTH;
  if(button_pressed(BTN_ENV)){if(page==HOME)env_page=3;else if(page==ENV)env_page=env_page==3?0:3;else env_page=0;page=ENV;}
  if(button_pressed(BTN_LFO))page=page==HOME?ABOUT:LFO;
  if(button_pressed(BTN_ARP)){page=GEN;sequence_choice=0;}
  if(button_pressed(BTN_SEQ)){step_record=0;if(!(page==MIDI&&seq_shortcut==2)){step_view=page==CHAIN?!step_view:page!=GEN&&flow_length==1;step_cursor=0;}page=CHAIN;sequence_choice=1;redraw=1;}
  if(button_pressed(BTN_FX))page=FX;
  if(button_pressed(BTN_GLO)){
    if(page==CHAIN){seq_shortcut=1;}
    else if(page==MIDI&&seq_shortcut){if(seq_shortcut==1){groove_slot=STEP_SLOT;groove_step=limit(step_cursor,0,GEN_MAX-1);signal_page=4;seq_shortcut=2;}else signal_page=signal_page==4?5:4;redraw=1;}
    else seq_shortcut=0;
    page=MIDI;
  }
  if(button_pressed(BTN_REC)){if(page==DIAG){graphics_paused=!graphics_paused;redraw=1;}else if(page==HOME){lib_open();redraw=1;}else if(page==FX&&fx_page==4){freeze=!freeze;redraw=1;}else if(page==FX&&fx_page==2){delay_sync=!delay_sync;redraw=1;}else if(page==DNA){dna_generate(1);redraw=1;}else if(page==GEN){if(!gen_frozen)gen_make(1);redraw=1;}else if(page==CHAIN){if(!playing_ui){if(step_view){step_record=!step_record;if(step_record){step_started=0;step_cursor=0;}else step_cursor=limit(step_cursor,0,step_pattern()->length?step_pattern()->length-1:0);}else flow_capture();}redraw=1;}else page=LIVE;}
  if(button_pressed(BTN_HOME))page=HOME;
  if(page!=MIDI)seq_shortcut=0;
  if(oldpage!=page||oldsel!=selected){if(page!=CHAIN)step_record=0;if(oldpage!=page){transition_at=millis();transition_page=page;transition_frame=0xffffffffu;}if(page!=USER)user_status=0;redraw=1;}
  for(int k=0;k<4;k++){
    int d=encoder(ENC_KNOB1+k);if(!d)continue;
    if(page==HOME){if(k==0)tone=limit(tone+d,0,127);if(k==1)resonance=limit(resonance+d,0,100);if(k==2)filter_amt=limit(filter_amt+d,-127,127);if(k==3)filter_type=limit(filter_type+d,0,7);}
    else if(page==USER){if(k==0){user_cursor=limit(user_cursor+d,0,USER_COUNT-1);user_status=0;}}else if(page==LIBRARY){if(k==0)lib_group(d);if(k==1)lib_move(d);if(k==2)lib_jump((d%PATCH_COUNT)*10);}
    else if(page==DIAG){if(k==0&&engine==ENGINE_FUSION)fusion_economy=d>0;}
    else if(page==DNA){if(k==0)dna_family=limit(dna_family+d,0,7);if(k==1)dna_complexity=limit(dna_complexity+d,0,100);if(k==2)dna_instability=limit(dna_instability+d,0,100);if(k==3)dna_target=limit(dna_target+d,0,6);}
    else if(page==GEN){if(!gen_page){if(k==0)gen_root=(gen_root+d%12+12)%12;if(k==1)gen_scale=(gen_scale+d%9+9)%9;if(k==2){gen_density=limit(gen_density+d,5,100);if(!gen_frozen)gen_make(0);}if(k==3)gen_variation=limit(gen_variation+d,0,100);}
      else{if(k==0){gen_bpm=limit(gen_bpm+d,40,220);
#if FOMA_MIDI_CLOCK
 clock_tempo(gen_bpm*100);
#endif
 }if(k==1&&!gen_frozen){int n=gen_length==8?0:gen_length==16?1:2;n=limit(n+d,0,2);gen_length=8<<n;if(!flow_active)gen_step=-1;gen_make(0);}if(k==2)gen_gate=limit(gen_gate+d,5,95);if(k==3)gen_octaves=limit(gen_octaves+d,1,3);}}
    else if(page==MIDI){if(signal_page==5){if(k==0)mutation_amount=limit(mutation_amount+d,0,100);if(k==1)mutation_range=limit(mutation_range+d,1,12);if(k==2)rhythm_chance=limit(rhythm_chance+d,0,100);if(k==3)rhythm_range=limit(rhythm_range+d,1,50);}else if(signal_page==4){if(k==0)groove_swing=limit(groove_swing+d,0,25);if(k==1)groove_step=limit(groove_step+d,0,GEN_MAX-1);if(k==2)step_skip[groove_slot][groove_step]=limit((int)step_skip[groove_slot][groove_step]-d,0,100);if(k==3)groove_slot=limit(groove_slot+d,0,FLOW_SLOTS-1);}else if(signal_page==3){if(k==0){
#if FOMA_BLUETOOTH
 int want=d>0,quiet=1;for(int v=0;v<VOICES;v++)quiet&=!voice[v].gate&&!voice[v].amp_q;if(quiet&&!playing_ui&&!gen_active){wireless_rc=bt_enable(want?BT_MIDI:0);if(!wireless_rc)wireless_on=want;}
#endif
 }if(k==1)mirror_enable(d>0);}else if(signal_page==2){if(k==0)perf_target=limit(perf_target+d,0,6);if(k==1)perf_depth=limit(perf_depth+d,0,127);if(k==2)perf_range=limit(perf_range+d,1,12);if(k==3)perf_amount=limit(perf_amount+d,0,127);}else if(!signal_page){if(k==0)signal_in=limit(signal_in+d,0,16);if(k==1)signal_out=limit(signal_out+d,0,15);if(k==2)signal_route=limit(signal_route+d,0,2);if(k==3)signal_transpose=limit(signal_transpose+d,-24,24);}else{
#if FOMA_MIDI_CLOCK
 if(k==0){signal_stop();playing_ui=0;signal_sync=limit(signal_sync+d,0,3);clock_follow(((const int[]){0,MIDI_USB,MIDI_TRS,MIDI_ANY})[signal_sync]);signal_seen_transport=signal_transport_seq;signal_seen_ticks=signal_ticks;clock_send(signal_clockout&&!signal_sync);}
 if(k==1){signal_clockout=limit(signal_clockout+d,0,1);clock_send(signal_clockout&&!signal_sync);}
 if(k==2){gen_bpm=limit(gen_bpm+d,40,220);clock_tempo(gen_bpm*100);}
#endif
 if(k==3)sequence_choice=limit(sequence_choice+d,0,1);}}
    else if(page==CHAIN){if(step_view&&!step_record&&flow_active==2&&flow_cursor==flow_pos)step_edit(k,d);else if(!playing_ui&&!step_record){if(step_view)step_edit(k,d);else{if(k==0)flow_cursor=limit(flow_cursor+d,0,flow_length-1);if(k==1)flow_order[flow_cursor]=limit(flow_order[flow_cursor]+d,0,FLOW_SLOTS-1);if(k==2)flow_repeat[flow_cursor]=limit(flow_repeat[flow_cursor]+d,1,16);if(k==3){flow_length=limit(flow_length+d,1,FLOW_MAX);flow_cursor=limit(flow_cursor,0,flow_length-1);}}}}
    else if(page==FX){if(fx_page==6){volatile int *v=k==0?&bh_mix:k==1?&bh_diff:k==2?&bh_motion:&bh_width;*v=limit(*v+d,0,127);}else if(fx_page==5){volatile int *v=k==0?&cloud_mix:k==1?&cloud_size:k==2?&cloud_motion:&cloud_width;*v=limit(*v+d,0,127);}else if(fx_page==4){if(k==2)freeze=d>0;else{volatile int *v=k==0?&shimmer:k==1?&shimmer_interval:&reverse_mix;*v=limit(*v+d,0,127);}}else if(fx_page==3){volatile int *v=k==0?&fx[2][3]:k==1?&room_decay:k==2?&room_damp:&room_motion;*v=limit(*v+d,0,127);}else fx[fx_page][k]=limit(fx[fx_page][k]+d,0,127);}
    else if(page==ENV){volatile int *v=0;int lo=0,hi=127;
      if(env_page==0)v=k==0?&attack:k==1?&decay:k==2?&sustain:&release;
      else if(env_page==1){v=k==0?&filter_att:k==1?&filter_dec:k==2?&filter_sus:&filter_amt;if(k==3)lo=-127;}
      else if(env_page==2){v=k==0?&pitch_amt:k==1?&pitch_dec:k==2?&filter_rel:&drive;if(k==0){lo=-48;hi=48;}}
      else {v=k==0?&tone:k==1?&resonance:k==2?&filter_amt:&filter_type;if(k==1)hi=100;if(k==2)lo=-127;if(k==3)hi=7;}
      *v=limit(*v+d,lo,hi);}
    else if(page==LFO&&lfo_page==2){if(k==0)matrix_slot=limit(matrix_slot+d,0,3);else if(k==1)matrix[matrix_slot][0]=limit(matrix[matrix_slot][0]+d,0,8);else if(k==2)matrix[matrix_slot][1]=limit(matrix[matrix_slot][1]+d,0,7);else matrix[matrix_slot][2]=limit(matrix[matrix_slot][2]+d,-127,127);}
    else if(page==LFO&&lfo_page){lfo2[k]=k<2?limit(lfo2[k]+d,0,127):k==2?(lfo2[k]+d%3+3)%3:(lfo2[k]+d%4+4)%4;}
    else if(page==LFO){if(k==0)lfo_rate=limit(lfo_rate+d,0,127);if(k==1)lfo_amount=limit(lfo_amount+d,0,127);if(k==2)lfo_wave=(lfo_wave+d%3+3)%3;if(k==3)lfo_dest=(lfo_dest+d%4+4)%4;}
    else if(page==SYNTH||page==LIVE){
      if(deep_page&&deep_count()>1){deep_edit(k,d);}
      else if(engine==ENGINE_FUSION&&fusion_page==16){cross[k]=limit(cross[k]+d,0,127);}
      else if(engine==ENGINE_TABLE&&terrain_page>=4){int j=(terrain_page-4)*4+k;terrain_detail[j]=limit(terrain_detail[j]+d,0,127);}
      else if((engine==ENGINE_TABLE&&terrain_page==3)||(engine==ENGINE_FUSION&&fusion_page>=14)){int b=engine==ENGINE_FUSION&&fusion_page==15;spectral[b][k]=limit(spectral[b][k]+d,0,k==1?3:k==3?6:127);}
      else if((engine==ENGINE_TABLE&&terrain_page)||(engine==ENGINE_FUSION&&fusion_page>=10)){int b=engine==ENGINE_FUSION&&fusion_page>=12,p=engine==ENGINE_TABLE?terrain_page:1+(fusion_page&1);volatile int *v=p==1?(k==0?&wt_warp[b]:k==1?&wt_unison[b]:k==2?&wt_scan[b]:&wt_rate[b]):(k==0?&wt_random[b]:k==1?&wt_sync[b]:k==2?&wt_tilt[b]:&table_pos[b]);*v=limit(*v+d,0,127);}
      else if(engine==ENGINE_FUSION){
        if(fusion_page==9){volatile int *v=k==0?&ring_amount:k==1?&blend:k==2?&mix_mod:&tone;*v=limit(*v+d,0,127);}
        else if(fusion_page==0){if(k<2)source[k]=(source[k]+d%SRC_COUNT+SRC_COUNT)%SRC_COUNT;else if(k==2)blend=limit(blend+d,0,127);else mix_mod=limit(mix_mod+d,0,127);}
        else if(fusion_page>=7&&fusion_page<9){volatile int *v=fusion_page==8?&mod_b[k]:k==0?&mod_attack:k==1?&mod_decay:k==2?&mod_sustain:&mod_release;*v=limit(*v+d,0,127);}
        else if(fusion_page>=3){int b=(fusion_page==4||fusion_page==6);if(fusion_page<=4){volatile int *v=k==0?(b?&algorithm_b:&algorithm):k==1?(b?&feedback_b:&feedback):k==2?(b?&harmonic_b:&harmonic):(b?&carrier_mix_b:&carrier_mix);*v=k==0?(*v+d%ALG_COUNT+ALG_COUNT)%ALG_COUNT:limit(*v+d,0,127);}else{if(k==0)op_selected=(op_selected+d%6+6)%6;else{volatile int *v=k==1?(b?&op_ratio_b[op_selected]:&op_ratio[op_selected]):k==2?(b?&op_level_b[op_selected]:&op_level[op_selected]):(b?&op_wave_b[op_selected]:&op_wave[op_selected]);*v=k==1?limit(*v+d,1,16):k==2?limit(*v+d,0,127):(*v+d%8+8)%8;}}}
        else {int b=fusion_page==2,src=source[b];
          if(k==0){if(src==0){if(b)ratio_b=limit(ratio_b+d,1,8);else fm_ratio=limit(fm_ratio+d,1,8);}else if(src<=3)source[b]=1+(src-1+d%3+3)%3;else if(src==4)table_bank[b]=(table_bank[b]+d%WT_BANKS+WT_BANKS)%WT_BANKS;else if(src==5)fold_amount[b]=limit(fold_amount[b]+d,0,127);else noise_type[b]=(noise_type[b]+d%6+6)%6;}
          if(k==1){if(src==0){if(b)index_b=limit(index_b+d,0,127);else fm_index=limit(fm_index+d,0,127);}else if(src<=3){if(b)detune_b=limit(detune_b+d,0,127);else detune_a=limit(detune_a+d,0,127);}else if(src==4)table_pos[b]=limit(table_pos[b]+d,0,127);else if(src==5)fold_bias[b]=limit(fold_bias[b]+d,0,127);else noise_color[b]=limit(noise_color[b]+d,0,127);}
          if(k==2)source_tone[b]=limit(source_tone[b]+d,0,127);if(k==3)source_drift[b]=limit(source_drift[b]+d,0,127);}
      }else if(engine==ENGINE_FM){
        if(fm_page==0){if(k==0)fm_ratio=limit(fm_ratio+d,1,8);if(k==1)fm_index=limit(fm_index+d,0,127);if(k==2)feedback=limit(feedback+d,0,127);if(k==3)drift=limit(drift+d,0,127);}
        else if(fm_page==1){if(k==0)op_selected=(op_selected+d%6+6)%6;if(k==1)op_ratio[op_selected]=limit(op_ratio[op_selected]+d,1,16);if(k==2)op_level[op_selected]=limit(op_level[op_selected]+d,0,127);if(k==3)op_wave[op_selected]=(op_wave[op_selected]+d%8+8)%8;}
        else if(fm_page==2){if(k==0)tone=limit(tone+d,0,127);if(k==1)resonance=limit(resonance+d,0,100);if(k==2)drive=limit(drive+d,0,127);if(k==3)filter_type=(filter_type+d%8+8)%8;}
        else if(fm_page==3){if(k==0)mod_attack=limit(mod_attack+d,0,127);if(k==1)mod_decay=limit(mod_decay+d,0,127);if(k==2)mod_sustain=limit(mod_sustain+d,0,127);if(k==3)mod_release=limit(mod_release+d,0,127);}
        else if(fm_page==6){if(k==0)op_selected=(op_selected+d%6+6)%6;else if(k==1)op_ratio[op_selected]=limit(op_ratio[op_selected]+d,1,16);else if(k==2)fm_detail[op_selected][0]=limit(fm_detail[op_selected][0]+d,0,127);else op_wave[op_selected]=(op_wave[op_selected]+d%8+8)%8;}
        else if(fm_page==7){if(k==0)op_selected=(op_selected+d%6+6)%6;else if(k==3)op_level[op_selected]=limit(op_level[op_selected]+d,0,127);else fm_detail[op_selected][k]=limit(fm_detail[op_selected][k]+d,0,127);}
        else if(fm_page==5){op_adsr[op_selected][k]=limit(op_adsr[op_selected][k]+(k==2?-d:d),0,127);}
        else {if(k==0)harmonic=limit(harmonic+d,0,127);if(k==1)carrier_mix=limit(carrier_mix+d,0,127);if(k==2)fm_index=limit(fm_index+d,0,127);if(k==3)feedback=limit(feedback+d,0,127);}
      }else if(engine==ENGINE_VA){if(k==0)va_shape=(va_shape+d%9+9)%9;if(k==1)detune=limit(detune+d,0,127);if(k==2)pwm=limit(pwm+d,0,127);if(k==3)sub=limit(sub+d,0,127);}
      else {if(k==0){if(engine==ENGINE_TABLE)table_bank[0]=(table_bank[0]+d%WT_BANKS+WT_BANKS)%WT_BANKS;else if(engine==ENGINE_FOLD)fold_amount[0]=limit(fold_amount[0]+d,0,127);else noise_type[0]=(noise_type[0]+d%6+6)%6;}if(k==1){if(engine==ENGINE_TABLE)table_pos[0]=limit(table_pos[0]+d,0,127);else if(engine==ENGINE_FOLD)fold_bias[0]=limit(fold_bias[0]+d,0,127);else noise_color[0]=limit(noise_color[0]+d,0,127);}if(k==2)tone=limit(tone+d,0,127);if(k==3)drift=limit(drift+d,0,127);}
    }redraw=1;
  }
#if FOMA_MIDI_CLOCK
  if(signal_sync&&signal_seen_transport!=signal_transport_seq){signal_seen_transport=signal_transport_seq;if(signal_transport==CLOCK_STOP){signal_stop();playing_ui=0;}else if(signal_transport==CLOCK_START||signal_transport==CLOCK_CONTINUE){signal_stop();signal_start((page==CHAIN||(page==MIDI&&seq_shortcut==2))&&step_view?2:sequence_choice,millis());playing_ui=gen_active;}redraw=1;}
  if(signal_sync&&gen_active&&!clock_bpm()&&gen_note>=0)gen_release();
  if(button_pressed(BTN_PLAY)){
    step_record=0;if(step_view&&page==CHAIN)step_cursor=limit(step_cursor,0,step_pattern()->length?step_pattern()->length-1:0);
    int chain=(page==CHAIN||(page==MIDI&&seq_shortcut==2))?(step_view?2:1):(page==MIDI&&sequence_choice?1:0);
    if(!playing_ui&&!sequence_ready(chain))redraw=1;
    else{playing_ui=!playing_ui;if(!playing_ui)signal_stop();else if(page==GEN||page==CHAIN||page==MIDI)signal_start(chain,millis());
      if(!signal_sync){if(playing_ui)clock_start();else clock_stop();}redraw=1;}
  }
  led_button(BTN_PLAY, beat);
#endif
  delay_bpm=gen_bpm;
#if FOMA_MIDI_CLOCK
 if(signal_sync&&clock_bpm())delay_bpm=limit(clock_bpm()/100,20,300);
#endif
 gen_tick(millis());
  led_button(BTN_HOME,page==HOME);led_button(BTN_EDIT,page==SYNTH);led_button(BTN_ENV,page==ENV);led_button(BTN_LFO,page==LFO);led_button(BTN_ARP,page==GEN);led_button(BTN_SEQ,page==CHAIN);led_button(BTN_FX,page==FX);led_button(BTN_GLO,page==MIDI);
  led_button(BTN_OCT_DOWN, saved.octave < 0);
  led_button(BTN_OCT_UP, saved.octave > 0);

  uint32_t lit = 0;
  base = KEY_FIRST_NOTE + 12 * saved.octave;
  for (int v = 0; v < VOICES; v++) {
    if (voice[v].gate && voice[v].note >= base && voice[v].note < base + KEY_COUNT) {
      lit |= 1u << (voice[v].note - base);
    }
  }
  for (int k = 0; k < KEY_COUNT; k++) {
    led_key(k, lit >> k & 1);
  }
  unsigned tl,tp,tc;audio_timing(&tl,&tp,&tc);unsigned draw_ms=tl>5200?125:tl>4200?64:32;
  if(boot_active&&(redraw||keys()||buttons()||millis()-boot_at>=3200)){boot_active=0;redraw=1;draw_page();last_draw=millis();redraw=0;}
  if(boot_active){if(millis()-last_draw>=32){boot_draw();last_draw=millis();}}
  else if(redraw && millis()-last_draw>=32){draw_page();last_draw=millis();redraw=0;}
  else if(page==DIAG&&millis()-last_draw>=250){draw_page();last_draw=millis();}
  else if(!graphics_paused&&page==DNA&&millis()-last_draw>=draw_ms){dna_graph();last_draw=millis();}
  else if(!graphics_paused&&page==MIDI&&millis()-last_draw>=draw_ms){signal_draw();last_draw=millis();}
  else if(!graphics_paused&&page==CHAIN&&millis()-last_draw>=draw_ms){flow_graph();last_draw=millis();}
  else if(!graphics_paused&&page==GEN&&millis()-last_draw>=draw_ms){gen_graph();last_draw=millis();}
  else if(!graphics_paused&&(page==SYNTH||page==LIVE||page==ENV||page==LFO||page==FX)&&!(page==LFO&&lfo_page==2)&&millis()-last_draw>=draw_ms){animate();last_draw=millis();}

  if(!boot_active&&transition_page==page&&(transition_frame!=last_draw||millis()-transition_at>=160)){transition_frame=last_draw;unsigned dt=millis()-transition_at;line(8,26,231,26,BLACK);if(dt<160)transition_draw();else transition_page=-1;}
  int quiet = 1;
  for (int v = 0; v < VOICES; v++) {
    quiet &= !voice[v].gate && !voice[v].amp;
  }
  if (dirty && quiet && !playing_ui && !gen_active && millis() - changed_at > 2000) { /* saving stalls the sound: wait for silence */
    int rc=save_session();user_status=rc?3:2;redraw=1;dirty=0;
  }
}
