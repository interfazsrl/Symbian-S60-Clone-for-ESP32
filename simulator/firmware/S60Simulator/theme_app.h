#pragma once
#include "theme_store.h"
#include "card_preferences.h"

// N95 FP1: Themes > General, Menu view, Wallpaper, Power saver.
class ThemeApp {
public:
 enum View {Root,General,Preview,MenuView,Wallpaper,PowerSaver};
 int view=Root,menu=0,choice=0,menuTop=0;bool exitRequested=false;
 String original,info;int rootSelection=0;
 const char* labels[4]{};
 int menuCount(ThemeStore& store,int selected){
   bool other=view==General&&selected>0&&store.choices[selected-1].id!=store.current;
   if(other){labels[0]="Set";labels[1]="Preview";labels[2]="Help";labels[3]="Exit";return 4;}
   if(view==Root){labels[0]="Open";labels[1]="Help";labels[2]="Exit";return 3;}
   if(view==MenuView&&selected>0){labels[0]="Set";labels[1]="Help";labels[2]="Exit";return 3;}labels[0]="Help";labels[1]="Exit";return 2;
 }
 int count(const ThemeStore& s)const{return view==Root?4:view==General?s.count+1:view==MenuView?3:view==Wallpaper?2:view==PowerSaver?3:0;}
 void tab(int next,ThemeStore& s,int& selected,int& top,bool listView){view=next;selected=top=0;rootSelection=view==General?0:view==MenuView?1:view==Wallpaper?2:3;if(view==General)for(int i=0;i<s.count;i++)if(s.choices[i].id==s.current)selected=i+1;if(view==MenuView)selected=listView?2:1;}
 int rowHeight()const{return deviceprofile::n70?32:view==Root?37:28;}
 int listTop()const{return deviceprofile::n70?76:61;}
 int visible()const{return deviceprofile::n70?6:view==Root?6:8;}
 void begin(){view=deviceprofile::n70?General:Root;menu=choice=menuTop=0;exitRequested=false;original="";info="";rootSelection=0;}
 bool restore(ThemeStore& s,Renderer& u){if(!original.length())return true;bool ok=s.apply(original,u);if(ok)original="";else info=s.error;return ok;}
 void commit(ThemeStore& s,Renderer& u,CardPreferences& p,int selected){
   String id=view==Preview?s.current:s.choices[selected-1].id,old=original.length()?original:s.current;
   if(id!=s.current&&!s.apply(id,u)){info=s.error;return;}
   if(!p.putString("theme",id)){s.apply(old,u);info="Could not save theme to microSD";return;}
   original="";view=General;menu=0;
 }
 void select(ThemeStore& s,Renderer& u,CardPreferences& p,int& selected,int& top,bool& listView){
   if(view==Root){tab(selected==0?General:selected==1?MenuView:selected==2?Wallpaper:PowerSaver,s,selected,top,listView);return;}
   if(view==General){if(!selected){info="not implemented";return;}commit(s,u,p,selected);return;}
   if(view==Preview){commit(s,u,p,selected);return;}
   if(view==MenuView){if(!selected){info="not implemented";return;}bool old=listView;listView=selected==2;if(!p.putBool("listView",listView)){listView=old;info="Could not save menu view";}return;}
   if(view==Wallpaper&&!selected)return;
   info="not implemented";
 }
 void menuAction(ThemeStore& s,Renderer& u,CardPreferences& p,int& selected,int& top,bool& listView){
   int n=menuCount(s,selected),action=choice;menu=0;
   if((view==Root||view==MenuView)&&action==0){select(s,u,p,selected,top,listView);return;}
   if(n==4&&action<2){if(!action)commit(s,u,p,selected);else{String id=s.choices[selected-1].id;original=s.current;if(s.apply(id,u))view=Preview;else{original="";info=s.error;}}return;}
   if(action==n-1)exitRequested=true;else info="Select a theme to change the appearance. Use Preview to view it before setting it.";
 }
 void key(int k,ThemeStore& s,Renderer& u,CardPreferences& p,int& selected,int& top,bool& listView){
   if(info.length()){if(k==0||k==1||k==6)info="";return;}
   if(menu){int n=menuCount(s,selected);if(k==2||k==3)choice=(choice+(k==2?n-1:1))%n;else if(k==0||k==6)menuAction(s,u,p,selected,top,listView);else if(k==1)menu=0;return;}
   if(k==1){if(view==Preview){if(restore(s,u))view=General;}else if(deviceprofile::n70)exitRequested=true;else if(view!=Root){view=Root;selected=rootSelection;top=0;}else exitRequested=true;return;}
   if(k==0){if(view==Preview)select(s,u,p,selected,top,listView);else{menu=1;choice=menuTop=0;}return;}
   if(k==6){select(s,u,p,selected,top,listView);return;}
   if(!deviceprofile::n70&&(k==4||k==5)&&view!=Root&&view!=Preview){int pages[]={General,MenuView,Wallpaper,PowerSaver};int i=0;while(i<3&&pages[i]!=view)i++;i=constrain(i+(k==4?-1:1),0,3);tab(pages[i],s,selected,top,listView);return;}
   if(k==2||k==3){int n=count(s);if(n)selected=(selected+(k==2?n-1:1))%n;}
 }
 void draw(Renderer& u,ThemeStore& s,int selected,int& top,bool listView){
   const char* title="Themes";if(view==Preview&&selected>0)title=s.choices[selected-1].name.c_str();
   u.chrome(title,deviceprofile::n70?art::themes:art::settings,view==Preview?"Set":"Options",deviceprofile::n70?"Exit":"Back");
   if(deviceprofile::n95_1&&view!=Root&&view!=Preview){
     const char* names[]={"General","Menu view","Wallpaper","Power saver"};
     int index=view==General?0:view==MenuView?1:view==Wallpaper?2:3;
     u.titleTabs(names[index],index,4);
   }else if(!deviceprofile::n70&&view!=Root&&view!=Preview){if(!u.skinBitmap(ThemeResources::Tab,87,34,124,20))u.rect(87,34,124,20,Renderer::rgb(40,38,42));String caption=view==General?"General":view==MenuView?"Menu view":view==Wallpaper?"Wallpaper":"Power saver";u.text(caption,149-u.textWidth(caption,13)/2,36,13,u.skin?u.skin->tabText:0xffff,122,false);u.selectedRegion={};if(view!=General)for(int k=0;k<4;k++)u.rect(76+k,42-k,1,1+2*k,u.skin?u.skin->title:0xffff);if(view!=PowerSaver)for(int k=0;k<4;k++)u.rect(222-k,42-k,1,1+2*k,u.skin?u.skin->title:0xffff);}
   if(view!=Preview){int n=count(s),row=rowHeight(),shown=visible();if(deviceprofile::n70){u.rect(27,76,1,207,0);u.rect(27,282,213,1,0);}auto layout=u.rows(top,selected,n,shown,0,listTop(),232,row);
    const char* root[]={"General","Menu view","Wallpaper","Power saver"};const char* views[]={"Download themes","Grid","List"};const char* wall[]={"Default","Image"};const char* saver[]={"Date and time","Text","Animation"};
    for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==selected)u.selection(0,y,231,row-1);
      String label=view==Root?root[i]:view==General?(i?s.choices[i-1].name:String(deviceprofile::n70?"Theme downloads":"Download themes")):view==MenuView?views[i]:view==Wallpaper?wall[i]:saver[i];
      if(view==Root)u.iconScaled(art::themes,26,y+1,32);else if((view==General||view==MenuView)&&!i)u.iconScaled(art::web,3,y+4,20);
      bool checked=(view==General&&i>0&&s.choices[i-1].id==s.current)||(view==MenuView&&i==(listView?2:1))||((view==Wallpaper||view==PowerSaver)&&!i);
      if(checked){for(int k=0;k<4;k++)u.rect(8+k,y+13+k,2,2,0xf800);for(int k=0;k<7;k++)u.rect(11+k,y+16-k,2,2,0xf800);}
      u.text(label,view==Root?75:31,y+5,16,0xffff,view==Root?154:195);
    }u.endRows();u.scrollbar(234,listTop(),294-listTop(),n,shown,top);
   }
   if(menu){u.dimForDialog();u.nativeMenu(labels,menuCount(s,selected),choice,menuTop);u.restore(0,297,240,23);u.softkeyText("Select",0);u.softkeyText("Cancel",185);}
   if(info.length())u.note(info);
 }
};
