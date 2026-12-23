#pragma once
// Explicit USB-only QA fixture; never overwrite a pre-existing file.
// Files are removable only when their private JUNK chunk matches our signature.
inline void mediaQa(bool create){
 const char* paths[]={"/Interfaz-media-QA-A.wav","/Interfaz-media-QA-B.wav"};
 const char signature[]="Interfaz media QA 044";
 for(int i=0;i<2;i++){
  uint32_t bytes=(i?90:60)*8000;uint8_t header[76]{};auto put=[&](int p,uint32_t v){for(int j=0;j<4;j++)header[p+j]=(v>>(8*j))&255;};
  memcpy(header,"RIFF",4);put(4,bytes+68);memcpy(header+8,"WAVEJUNK",8);put(16,24);memcpy(header+20,signature,sizeof(signature));memcpy(header+44,"fmt ",4);put(48,16);header[52]=1;header[54]=1;put(56,8000);put(60,8000);header[64]=1;header[66]=8;memcpy(header+68,"data",4);put(72,bytes);
  if(create){if(SD_MMC.exists(paths[i])){Serial.println("MEDIA_QA exists; preserved");continue;}File f=SD_MMC.open(paths[i],FILE_WRITE);bool ok=f&&f.write(header,sizeof(header))==sizeof(header);uint8_t silence[256];memset(silence,128,sizeof(silence));for(uint32_t n=0;ok&&n<bytes;n+=sizeof(silence)){size_t count=min(uint32_t(sizeof(silence)),bytes-n);ok=f.write(silence,count)==count;}f.close();Serial.printf("MEDIA_QA created=%d %s\n",ok,paths[i]);}
  else{File f=SD_MMC.open(paths[i]);uint8_t actual[76];bool owned=f&&f.size()==bytes+sizeof(header)&&f.read(actual,sizeof(actual))==sizeof(actual)&&!memcmp(actual,header,sizeof(header));f.close();Serial.printf("MEDIA_QA removed=%d %s\n",owned&&SD_MMC.remove(paths[i]),paths[i]);}
 }
}
