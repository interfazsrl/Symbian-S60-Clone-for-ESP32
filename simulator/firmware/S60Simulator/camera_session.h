#pragma once
#include <esp_camera.h>
#include "hardware/display_board.h"
#include "generated/assets.h"

struct CameraSession {
 bool active=false;uint16_t sensorId=0;char error[72]={};
 bool start(framesize_t frameSize=FRAMESIZE_QVGA,int quality=14,int buffers=2){
  if(active)return true;error[0]=0;camera_config_t c{};
  c.ledc_channel=LEDC_CHANNEL_0;c.ledc_timer=LEDC_TIMER_0;
  c.pin_d0=11;c.pin_d1=9;c.pin_d2=8;c.pin_d3=10;c.pin_d4=12;c.pin_d5=18;c.pin_d6=17;c.pin_d7=16;
  c.pin_xclk=15;c.pin_pclk=13;c.pin_vsync=6;c.pin_href=7;c.pin_sccb_sda=4;c.pin_sccb_scl=5;c.pin_pwdn=-1;c.pin_reset=-1;
  c.xclk_freq_hz=20000000;c.pixel_format=PIXFORMAT_JPEG;c.frame_size=frameSize;c.jpeg_quality=quality;
  c.fb_count=buffers;c.fb_location=CAMERA_FB_IN_PSRAM;c.grab_mode=CAMERA_GRAB_LATEST;
  auto result=esp_camera_init(&c);
  if(result!=ESP_OK){snprintf(error,sizeof(error),"Camera: %s",esp_err_to_name(result));return false;}
  active=true;auto* sensor=esp_camera_sensor_get();if(sensor)sensorId=sensor->id.PID;return true;
 }
 // Reinitialize for a still frame so DMA/frame buffers match its resolution.
 // The steady preview always returns to QVGA with two buffers.
 bool still(int quality){stop();framesize_t size=quality==0?FRAMESIZE_UXGA:quality==1?FRAMESIZE_XGA:FRAMESIZE_VGA;
  if(!start(size,quality==0?8:quality==1?12:18,1))return false;
  for(int i=0;i<2;i++){camera_fb_t* f=esp_camera_fb_get();if(!f){strcpy(error,"Still frame unavailable");return false;}esp_camera_fb_return(f);}return true;
 }
 bool resumePreview(){stop();return start();}
 void stop(){if(active)esp_camera_deinit();active=false;}
};

class FullscreenCamera {
 TestDisplay& lcd;lgfx::LGFX_Sprite decoded,oriented;
 Renderer& chrome;
 public:
 uint32_t frames=0,decodeUs=0,rotateUs=0,displayUs=0,lastReport=0,reportedFrames=0;
 bool icons=false;
 int remaining=0,quality=0;
 void n70Overlay(int id,int x,int y){
#if INTERFAZ_PROFILE_N70
  const auto& a=n70art::cameraIcons[id];auto* colors=reinterpret_cast<const uint16_t*>(a.pixels);
  for(int yy=0;yy<a.h;yy++)for(int xx=0;xx<a.w;xx++){
   int i=yy*a.w+xx;unsigned alpha=a.alpha[i];if(!alpha)continue;uint16_t color=colors[i];
   if(alpha<255){uint16_t old=oriented.readPixel(x+xx,y+yy);int r=((color>>11)*alpha+(old>>11)*(255-alpha)+127)/255,g=(((color>>5)&63)*alpha+((old>>5)&63)*(255-alpha)+127)/255,b=((color&31)*alpha+(old&31)*(255-alpha)+127)/255;color=(r<<11)|(g<<5)|b;}
   oriented.drawPixel(x+xx,y+yy,color);
  }
#endif
 }
 explicit FullscreenCamera(TestDisplay& d,Renderer& u):lcd(d),decoded(&d),oriented(&d),chrome(u){}
 bool begin(){decoded.setPsram(true);oriented.setPsram(true);decoded.setColorDepth(16);oriented.setColorDepth(16);frames=0;lastReport=millis();reportedFrames=0;return decoded.createSprite(320,240)&&oriented.createSprite(240,320);}
 void end(){lcd.waitDMA();decoded.deleteSprite();oriented.deleteSprite();}
 bool render(const camera_fb_t* fb){
  if(!fb||!decoded.getBuffer()||!oriented.getBuffer())return false;
  uint32_t t=micros();if(!decoded.drawJpg(fb->buf,fb->len,0,0,320,240,0,0,320.0f/fb->width))return false;decodeUs=micros()-t;t=micros();
  auto* src=static_cast<const uint16_t*>(decoded.getBuffer());auto* dst=static_cast<uint16_t*>(oriented.getBuffer());
  if(deviceprofile::n70){
   // N70 has a 4:3 viewfinder inside its portrait application, with the
   // original status/softkey panes visible. N95 retains its landscape view.
   if(!frames){
    chrome.setLandscape(false);chrome.beginFrame();chrome.chrome("Camera",art::camera,"Options","Exit");
    chrome.statusEnabled=true;chrome.statusHome=false;chrome.paintStatus();
    char count[8];snprintf(count,sizeof(count),"%04d",constrain(remaining,0,9999));chrome.text(count,185,45,12);
    chrome.rect(0,68,240,180,0);
    oriented.setRotation(0);oriented.setSwapBytes(true);oriented.pushImage(0,0,240,320,chrome.pixels);
    n70Overlay(2,224,45);n70Overlay(3+quality,204,252);
   }
   // Preserve the established physical sensor rotation. The N70's 4:3
   // window crops the centre of the oriented portrait image, without
   // stretching it or changing the user's camera mounting.
   for(int y=0;y<180;y++)for(int x=0;x<240;x++)dst[(y+68)*240+x]=src[(239-x)*320+249-y];
   n70Overlay(0,221,69);n70Overlay(1,221,94);
   rotateUs=micros()-t;t=micros();
   oriented.pushSprite(0,0);lcd.waitDMA();displayUs=micros()-t;++frames;
   if(millis()-lastReport>=2000){uint32_t elapsed=millis()-lastReport;Serial.printf("CAMERA_PERF fps_x100=%lu decode_us=%lu rotate_us=%lu display_us=%lu frames=%lu\n",(unsigned long)((frames-reportedFrames)*100000/elapsed),(unsigned long)decodeUs,(unsigned long)rotateUs,(unsigned long)displayUs,(unsigned long)frames);lastReport=millis();reportedFrames=frames;}
   return true;
  }
  // Tile the transpose to keep PSRAM reads/writes local. CCW90 then mirror X.
  for(int by=0;by<240;by+=16)for(int bx=0;bx<320;bx+=16)
   for(int x=bx;x<bx+16;x++)for(int y=by;y<by+16;y++)dst[(319-x)*240+(239-y)]=src[y*320+x];
  rotateUs=micros()-t;t=micros();
  // Landscape chrome rotates clockwise into the unchanged physical portrait buffer.
  oriented.setRotation(1);oriented.setSwapBytes(true);
  oriented.pushImage(5,3,22,18,reinterpret_cast<const uint16_t*>(art::cam_symbol));
  oriented.pushImage(216,0,104,21,reinterpret_cast<const uint16_t*>(art::cam_exit));
  oriented.pushImage(216,219,104,21,reinterpret_cast<const uint16_t*>(art::cam_options));
  oriented.pushImage(0,219,109,21,reinterpret_cast<const uint16_t*>(art::cam_status));
  if(icons)oriented.pushImage(281,31,32,180,reinterpret_cast<const uint16_t*>(art::cam_tools));
  oriented.setRotation(0);
  oriented.pushSprite(0,0);lcd.waitDMA();displayUs=micros()-t;++frames;
  if(millis()-lastReport>=2000){uint32_t elapsed=millis()-lastReport;Serial.printf("CAMERA_PERF fps_x100=%lu decode_us=%lu rotate_us=%lu display_us=%lu frames=%lu\n",(unsigned long)((frames-reportedFrames)*100000/elapsed),(unsigned long)decodeUs,(unsigned long)rotateUs,(unsigned long)displayUs,(unsigned long)frames);lastReport=millis();reportedFrames=frames;}
  return true;
 }
 // Freeze the real full-screen view under camera menus without another decode.
 void copyTo(uint16_t* output){if(oriented.getBuffer())for(int y=0;y<320;y++)for(int x=0;x<240;x++)output[y*240+x]=oriented.readPixel(x,y);}
};
