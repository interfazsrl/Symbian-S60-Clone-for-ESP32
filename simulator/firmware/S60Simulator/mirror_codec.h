#pragma once
#include <stdint.h>
#include <stddef.h>
namespace mirrorcodec {
inline uint32_t hash(const uint8_t* p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
// PackBits-like lossless RGB565: high bit repeats one word, low 7 bits + 1
// are the number of pixels. Literal runs carry that many little-endian words.
inline size_t encode(const uint16_t* pixels,size_t count,uint8_t* out){
 size_t i=0,n=0;
 auto writeWord=[&](uint16_t v){out[n++]=uint8_t(v);out[n++]=uint8_t(v>>8);};
 while(i<count){
  size_t run=1;while(i+run<count&&run<128&&pixels[i+run]==pixels[i])run++;
  if(run>=3){out[n++]=0x80|uint8_t(run-1);writeWord(pixels[i]);i+=run;continue;}
  size_t start=i;i+=run;
  while(i<count&&i-start<128){size_t next=1;while(i+next<count&&next<3&&pixels[i+next]==pixels[i])next++;if(next>=3)break;i++;}
  out[n++]=uint8_t(i-start-1);for(size_t j=start;j<i;j++)writeWord(pixels[j]);
 }
 return n;
}
}
