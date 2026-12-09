/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise Big Screen messages through the actual FOMA BLE MIDI codec, with 20-byte ATT payloads. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define BIGSCREEN_IMPLEMENTATION
#define BS_MSG 96
#include "../bigscreen/bigscreen.h"
#include "../platform/ble/ble_midi.h"
static uint8_t received[256];static unsigned length;
static void sink(void *ctx,uint32_t pk,uint16_t ts){(void)ctx;(void)ts;unsigned cin=pk&15,n=cin==4||cin==7?3:cin==6?2:cin==5?1:0;for(unsigned i=0;i<n;i++){assert(length<sizeof received);received[length++]=(uint8_t)(pk>>(8*(i+1)));}}
static void roundtrip(const uint8_t *p,unsigned n){struct ble_midi_enc e={0};struct ble_midi_dec d={0};uint8_t buf[20];length=0;ble_midi_enc_begin(&e,buf,sizeof buf);for(unsigned i=0;i<n;){unsigned k=n-i>=3?3:n-i,cin=k==3&&i+3<n?4:4+k;uint32_t pk=cin|((uint32_t)p[i]<<8)|(k>1?(uint32_t)p[i+1]<<16:0)|(k>2?(uint32_t)p[i+2]<<24:0);int r=ble_midi_enc_add(&e,pk,1234);if(!r){assert(ble_midi_dec(&d,buf,ble_midi_enc_len(&e),sink,0));ble_midi_enc_begin(&e,buf,sizeof buf);r=ble_midi_enc_add(&e,pk,1234);}assert(r==1);i+=k;}if(ble_midi_enc_len(&e))assert(ble_midi_dec(&d,buf,ble_midi_enc_len(&e),sink,0));assert(length==n&&!memcmp(received,p,n));}
static uint16_t screen[240*240],seen[240*240];static bs_dev dev;
int main(void){for(int i=0;i<240*240;i++){unsigned g=(unsigned)((i^(i>>3))&31);uint16_t c=(uint16_t)((g<<11)|(g<<6)|g);screen[i]=(uint16_t)(c<<8|c>>8);}for(int version=1;version<=2;version++){bs_dev_init(&dev,screen,240,240,240,1);const uint8_t v1[]={0xf0,0x7d,'F','S',1,0xf7},v2[]={0xf0,0x7d,'B','S',0,2,1,0xf7};const uint8_t *h=version==1?v1:v2;unsigned hn=version==1?sizeof v1:sizeof v2;roundtrip(h,hn);assert(bs_dev_sysex(&dev,received,hn,100));bs_view v;bs_view_init(&v,seen,240,240);memset(seen,0,sizeof seen);const uint8_t *p;unsigned n,count=0;while((n=bs_dev_next(&dev,101,&p))){assert(n<=BS_MSG);roundtrip(p,n);bs_rect rect;bs_view_sysex(&v,received,n,&rect);assert(++count<100000);}for(unsigned i=0;i<240*240;i++)assert(seen[i]==(uint16_t)(screen[i]<<8|screen[i]>>8));assert(bs_dev_next(&dev,3200,&p)==0);printf("PASS Big Screen v%d BLE MIDI roundtrip, %u messages, exact pixels, timeout\n",version,count);}return 0;}
