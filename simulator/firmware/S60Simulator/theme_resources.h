#pragma once
#include <Arduino.h>

// Theme files are decoded once on activation. Drawing never reads the card.
struct ThemeBitmap {
 uint16_t* pixels=nullptr;uint8_t* alpha=nullptr;int w=0,h=0;
 void release(){free(pixels);free(alpha);pixels=nullptr;alpha=nullptr;}
};
struct ThemeResources {
 enum Surface {Screen,Idle,List,Grid,Popup,Note,Info,Query,Battery,Signal,Field,Clock,Tab,PassiveTab,FieldFocus,AnalogFace,AnalogBorder,AnalogGlass,AnalogHour,AnalogMinute,ScrollTrack,ScrollThumb,ProgressTrack,ProgressFill,MusicProgressTrack,MusicProgressFill,Count};
 ThemeBitmap surface[Count];
 uint16_t text=0xffff,title=0xffff,softkey=0xffff,selectedText=0xffff,accent=0x057b,clock=0x055b,field=0x49c9;
 uint16_t edge=0x6b2d,panel=0x41e8,popupText=0xffff,tabText=0xffff,fieldSelectedText=0,gridText=0xffff;
 uint16_t scrollArrow=0x0070; // Native Nokia arrow ink; opacity comes from list position.
 uint16_t headingSeparator=0xffff,editorRule=0xffff;
 uint16_t tabIcon=0xffff,passiveIcon=0xffff,statusIcon=0xffff,fieldText=0;
 uint16_t clockDay=0xffff;
 uint16_t homeSeparator=0xffff;
 ~ThemeResources(){for(auto& s:surface)s.release();}
};
