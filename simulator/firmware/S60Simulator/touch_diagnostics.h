#pragma once
#include <algorithm>
#include "card_preferences.h"
#include <lgfx/v1/platforms/common.hpp>
#include "renderer.h"
#include "touch_calibration.h"
#include "touch_spi_probe.h"

class TouchDiagnostics {
 public:
  bool active=false,changed=true,down=false,calibrating=false,painting=false;
  uint32_t presses=0,releases=0,moves=0,samples=0;
  touchinput::Point raw,position;
  uint16_t pressure=0;
  touchinput::Calibration calibration;
  void begin(CardPreferences& prefs) {
    if(prefs.getBytesLength("touchCal")==sizeof(calibration))
      prefs.getBytes("touchCal",&calibration,sizeof(calibration));
    if(!calibration.valid())calibration={};
  }
  void start(bool forceCalibration=false) {
    painting=false;
    active=true;calibrating=forceCalibration||!calibration.valid();
    stage=0;count=0;ignoreUntilUp=down;changed=true;
    hint="Hold the cross, then release";
    Serial.printf("TOUCH_TEST calibration=%d CS2=2 MISO=3 SPI_HZ=1000000\n",calibrating);
  }
  void startPaint() {
    active=true;painting=true;calibrating=false;changed=true;paintContactSamples=0;clearPaint();
    Serial.println("TOUCH_PAINT uncalibrated=1 software_spi=1 contact_gated=1 green=contact_estimate");
  }
  void clearPaint(){inkCount=0;inkHead=0;paintSamples=0;minX=minY=4095;maxX=maxY=0;changed=true;}
  void close(){active=false;changed=true;}
  void status() const {
    Serial.printf("TOUCH_STATUS active=%d calibrated=%d stage=%u down=%d presses=%lu moves=%lu releases=%lu raw=%d,%d xy=%d,%d pressure=%u\n",
      active,calibration.valid(),stage,down,(unsigned long)presses,(unsigned long)moves,
      (unsigned long)releases,raw.x,raw.y,position.x,position.y,pressure);
    if(painting)Serial.printf("TOUCH_ADC x=%u y=%u z1=%u z2=%u pressure=%d reads=%lu changes=%lu ink=%u\n",
      adc[0],adc[1],adc[2],adc[3],adcPressure,(unsigned long)adcReads,(unsigned long)adcChanges,inkCount);
    if(painting)Serial.printf("TOUCH_CONTACT samples=%lu x_range=%u..%u y_range=%u..%u\n",
      (unsigned long)paintSamples,minX,maxX,minY,maxY);
  }
  void poll(TestDisplay& lcd,CardPreferences& prefs,uint32_t now) {
    if(!active)return;
    if(uint32_t(now-lastPoll)<16)return;
    lastPoll=now;lgfx::touch_point_t p;
    if(painting) {
      if(uint32_t(now-lastAdc)>=40){lastAdc=now;lcd.prepareTouchRead();readAdc(now);}
      return;
    }
    lcd.prepareTouchRead();
    auto sample=touchspi::read(true,false);
    bool pressed=sample.values[2]>40&&sample.values[3]<4050;
    p.x=sample.values[0];p.y=sample.values[1];p.size=sample.values[2];
    if(pressed) {
      lastSeen=now;raw={p.x,p.y};pressure=p.size;samples++;
      position=calibration.valid()?calibration.map(raw):touchinput::Point{-1,-1};
      if(!down) {
        if(++consecutive<2)return;
        down=true;presses++;pressedAt=now;count=0;next=0;
        log("DOWN");changed=true;
      }
      if(active&&calibrating&&!ignoreUntilUp) {
        xs[next]=raw.x;ys[next]=raw.y;next=(next+1)%32;if(count<32)count++;
      }
      if(active&&uint32_t(now-lastMove)>=50) {
        lastMove=now;moves++;changed=true;log("MOVE");
      }
    } else {
      consecutive=0;
      if(down&&uint32_t(now-lastSeen)>=60) {
        down=false;releases++;changed=true;log("UP");
        if(active&&calibrating&&!ignoreUntilUp) {
          if(count>=5&&uint32_t(lastSeen-pressedAt)>=80)accept(prefs);
          else hint="Hold a little longer, then release";
        }
        ignoreUntilUp=false;count=0;
      }
    }
  }
  void draw(Renderer& ui) {
    if(!active||!changed)return;
    changed=false;ui.setLandscape(false);ui.rect(0,0,240,320,Renderer::rgb(18,22,30));
    if(painting) {
      for(int x=0;x<240;x+=20)ui.rect(x,0,1,320,Renderer::rgb(35,42,52));
      for(int y=0;y<320;y+=20)ui.rect(0,y,240,1,Renderer::rgb(35,42,52));
      ui.centered("TOUCH DRAW TEST",120,6,17);
      ui.text("X "+String(adc[0])+"  Y "+String(adc[1]),5,31,13);
      ui.text("Z1 "+String(adc[2])+"  Z2 "+String(adc[3]),5,49,13);
      ui.text("Software SPI / no calibration",5,67,12);
      ui.text(adcPressure?"CONTACT ESTIMATE":"NO CONTACT",5,85,12,adcPressure?0x07e0:0xffff);
      if(adcPressure&&(adc[1]<=8||adc[1]>=4087))ui.text("Y at ADC limit",5,103,12,0xfd20);
      ui.text("Green: contact estimate",5,250,12);
      ui.text("Approximate coordinates",5,267,12);
      ui.text("Left key: clear",5,285,12);
      ui.text("Right key: return",5,302,12);
      for(unsigned i=0;i<inkCount;i++) {
        uint32_t point=ink[i]&0x7fffffff;
        ui.rect(int(point%240)-1,int(point/240)-1,3,3,(ink[i]&0x80000000)?0x07e0:0xfd20);
      }
    } else if(calibrating) {
      ui.centered("TOUCH CALIBRATION",120,55,16,228);
      ui.centered(String(stage<3?"Target ":"Check ")+String(stage+1)+" / 4",120,84,16);
      ui.centered(hint,120,110,12,230);
      ui.centered("Use a stylus or fingernail",120,130,12,230);
      const auto p=target(stage);cross(ui,p.x,p.y,down?0x07e0:0xf81f);
      ui.text("Right key: cancel",8,278,12);
    } else {
      for(int x=0;x<240;x+=40)ui.rect(x,40,1,240,Renderer::rgb(45,52,66));
      for(int y=40;y<=280;y+=40)ui.rect(0,y,240,1,Renderer::rgb(45,52,66));
      ui.centered("TOUCH TEST",120,8,20);
      ui.text(down?"PRESSED":"RELEASED",8,45,16,down?0x07e0:0xffff);
      ui.text("X "+String(position.x)+"   Y "+String(position.y),8,72,16);
      ui.text("Raw "+String(raw.x)+", "+String(raw.y),8,98,12);
      ui.text("Presses "+String(presses)+"  Releases "+String(releases),8,120,12);
      ui.text("Move across the whole screen",8,252,12);
      ui.text("Left key: recalibrate",8,276,12);
      ui.text("Right key: return",8,296,12);
      if(presses&&position.x>=0&&position.x<240&&position.y>=0&&position.y<320)
        cross(ui,position.x,position.y,down?0x07e0:0xffe0);
    }
    ui.present();
  }
 private:
  uint32_t lastPoll=0,lastSeen=0,lastMove=0,pressedAt=0;
  uint8_t consecutive=0,stage=0,count=0,next=0;
  bool ignoreUntilUp=false;
  int16_t xs[32]{},ys[32]{};
  touchinput::Point points[3];
  touchinput::Calibration candidate;
  String hint;
  uint16_t adc[4]{};
  bool adcPressure=false;
  uint32_t lastAdc=0,lastAdcLog=0,adcReads=0,adcChanges=0;
  uint32_t ink[512]{};
  uint16_t inkCount=0,inkHead=0;
  uint8_t paintContactSamples=0;
  uint32_t paintSamples=0;
  uint16_t minX=4095,minY=4095,maxX=0,maxY=0;
  void readAdc(uint32_t now) {
    bool report=uint32_t(now-lastAdcLog)>=1000;
    auto sample=touchspi::read(true,report);
    auto* nextAdc=sample.values;
    if(report) {
      auto hw=touchspi::read(false,true);
      Serial.printf("TOUCH_COMPARE sw=%u,%u,%u,%u temp=%u,%u idle=%d high_bits=%u hw=%u,%u,%u,%u temp=%u,%u matrix_miso=0x%lx\n",
        sample.values[0],sample.values[1],sample.values[2],sample.values[3],sample.temp0,sample.temp1,sample.idle,sample.highBits,
        hw.values[0],hw.values[1],hw.values[2],hw.values[3],hw.temp0,hw.temp1,
        (unsigned long)REG_READ(GPIO_FUNC0_IN_SEL_CFG_REG+4*SPI3_Q_IN_IDX));
    }
    adcReads++;
    if(memcmp(adc,nextAdc,sizeof(adc)))adcChanges++;
    memcpy(adc,nextAdc,sizeof(adc));
    adcPressure=adc[2]>40&&adc[3]<4050&&(int(adc[2])+4095-int(adc[3]))>100;
    // X/Y float without contact. Require two pressure samples before drawing.
    // Keep a saturated axis visible at the border instead of hiding a partial
    // response from the damaged panel. This remains an uncalibrated estimate.
    if(adcPressure){if(paintContactSamples<2)paintContactSamples++;}else paintContactSamples=0;
    if(paintContactSamples>=2) {
      paintSamples++;minX=std::min(minX,adc[0]);maxX=std::max(maxX,adc[0]);
      minY=std::min(minY,adc[1]);maxY=std::max(maxY,adc[1]);
      touchinput::Point p=calibration.valid()?calibration.map({adc[0],adc[1]}):
        touchinput::Point{239-int(uint32_t(adc[0])*239/4095),319-int(uint32_t(adc[1])*319/4095)};
      p.x=constrain(p.x,1,238);p.y=constrain(p.y,1,318);
      ink[inkHead++]=uint32_t(p.y*240+p.x)|0x80000000U;
      inkHead%=512;if(inkCount<512)inkCount++;
    }
    changed=true;
    if(uint32_t(now-lastAdcLog)>=1000){lastAdcLog=now;status();}
  }
  static touchinput::Point target(unsigned i) {
    const touchinput::Point targets[]={{20,20},{219,20},{20,299},{120,160}};
    return targets[i<4?i:0];
  }
  static void cross(Renderer& ui,int x,int y,uint16_t color) {
    ui.rect(x-10,y-1,21,3,color);ui.rect(x-1,y-10,3,21,color);
    ui.rect(x-2,y-2,5,5,0xffff);
  }
  void log(const char* event) const {
    Serial.printf("TOUCH %s raw=%d,%d xy=%d,%d z=%u\n",event,raw.x,raw.y,position.x,position.y,pressure);
  }
  void accept(CardPreferences& prefs) {
    std::sort(xs,xs+count);std::sort(ys,ys+count);
    touchinput::Point p{xs[count/2],ys[count/2]};
    Serial.printf("TOUCH_CAL_POINT index=%u raw=%d,%d samples=%u\n",stage,p.x,p.y,count);
    if(stage<3) {
      points[stage++]=p;
      if(stage==3) {
        const touchinput::Point targets[]={target(0),target(1),target(2)};
        if(!candidate.fit(points,targets)) {stage=0;hint="Points too close. Try again";return;}
        hint="Touch the centre cross to verify";
      }
    } else {
      auto check=candidate.map(p);
      if(abs(check.x-120)>18||abs(check.y-160)>18) {
        Serial.printf("TOUCH_CAL_REJECT centre=%d,%d\n",check.x,check.y);
        stage=0;hint="Centre check failed. Try again";return;
      }
      calibration=candidate;calibrating=false;position=calibration.map(raw);
      bool saved=prefs.putBytes("touchCal",&calibration,sizeof(calibration))==sizeof(calibration);
      Serial.printf("TOUCH_CALIBRATED saved=%d affine=%.7f,%.7f,%.7f,%.7f,%.7f,%.7f\n",saved,
        calibration.a,calibration.b,calibration.c,calibration.d,calibration.e,calibration.f);
    }
  }
};
