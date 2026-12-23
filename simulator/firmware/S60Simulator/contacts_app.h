#pragma once
#include <SD_MMC.h>
#include "card_preferences.h"
#include "contact_store.h"
#include "renderer.h"
#include "navigation.h"
#include "generated/phone_ui_art.h"

class ContactsApp {
public:
 enum View {List,Settings,Card,Form,Members,ChooseMembers};
 static constexpr int Capacity=24,GroupCapacity=16;
 ContactRecord records[Capacity]{},draft{};ContactGroup groups[GroupCapacity]{};
 uint8_t slots[Capacity]{},groupSlots[GroupCapacity]{};
 int view=List,tab=0,focus=0,top=0,menu=0,choice=0,menuTop=0,ids[Capacity]{},count=0;
 int editing=-1,opened=-1,groupId=-1,returnFocus=0,formReturn=List,cardReturn=List,cardFocus=0,cardCount=0,editKind=0,editField=0;
 uint32_t memberDraft=0;bool card=false,storageValid=true,lastNameFirst=false,question=false;
 String edit,title,info,filter;CardPreferences* prefs=nullptr;
 static const char* fieldName(int n){static const char* names[]={"First name","Last name","Mobile","Telephone","E-mail","Company","Job title","Synchronisation"};return names[constrain(n,0,7)];}
 static String path(bool group,int id,int slot){return String("/Interfaz/Contacts/")+(group?"group":"contact")+id+(slot?"-b.dat":"-a.dat");}
 template<class T> bool read(bool group,int id,int slot,T& value){File f=SD_MMC.open(path(group,id,slot));bool ok=f&&f.size()==sizeof(T)&&f.read((uint8_t*)&value,sizeof(T))==sizeof(T);f.close();return ok&&value.valid();}
 template<class T> bool save(bool group,int id,T& value,uint8_t& slot){
  if(!card||!storageValid){info="Insert a readable microSD card";return false;}SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir("/Interfaz/Contacts");
  T next=value;next.revision++;next.checksum=next.hash();int target=next.revision==1?0:1-slot;File f=SD_MMC.open(path(group,id,target),FILE_WRITE);bool ok=f&&f.write((uint8_t*)&next,sizeof(T))==sizeof(T);f.flush();f.close();T verify{};
  if(!ok||!read(group,id,target,verify)||memcmp(&next,&verify,sizeof(T))){info="Could not save to microSD";return false;}value=next;slot=target;return true;
 }
 String name(const ContactRecord& c)const{String first=c.fields[lastNameFirst?1:0],last=c.fields[lastNameFirst?0:1];String n=first+(first.length()&&last.length()?" ":"")+last;return n.length()?n:c.fields[2][0]?String(c.fields[2]):String("(unnamed)");}
 bool matches(const ContactRecord& r)const{if(view!=List||tab||!filter.length())return true;String n=name(r),q=filter;n.toLowerCase();q.toLowerCase();return n.indexOf(q)>=0;}
 void refresh(){
  count=0;if(view==Form){const int n70Order[]={0,1,5,6,2,3,4,7};for(int i=0;i<8;i++)ids[count++]=deviceprofile::n70?n70Order[i]:i;}
  else if(view==Card&&opened>=0){for(int i=deviceprofile::n70?2:0;i<7;i++)if(records[opened].fields[i][0])ids[count++]=i;if(!deviceprofile::n70)ids[count++]=7;}
  else if(view==Settings){ids[count++]=0;}
  else if(view==List&&tab){for(int i=0;i<GroupCapacity;i++)if(groups[i].used)ids[count++]=i;}
  else for(int i=0;i<Capacity;i++)if(records[i].used&&matches(records[i])&&(view!=Members||(groupId>=0&&(groups[groupId].members&(1u<<i)))))ids[count++]=i;
  if(view==List||view==Members||view==ChooseMembers)for(int i=1;i<count;i++){int id=ids[i],j=i;String a=view==List&&tab?String(groups[id].name):name(records[id]);while(j>0){int prev=ids[j-1];String b=view==List&&tab?String(groups[prev].name):name(records[prev]);if(a.compareTo(b)>=0)break;ids[j]=prev;j--;}ids[j]=id;}
  focus=constrain(focus,0,max(0,count-1));
 }
 void begin(bool mounted,CardPreferences& preferences){
  card=mounted;prefs=&preferences;view=List;tab=focus=top=menu=editKind=0;question=false;info="";storageValid=card;lastNameFirst=prefs->getBool("cnOrder",false);
  for(int i=0;i<Capacity;i++){ContactRecord a{},b{};bool av=card&&read(false,i,0,a),bv=card&&read(false,i,1,b);slots[i]=bv&&(!av||b.revision>a.revision);records[i]=bv||av?(slots[i]?b:a):ContactRecord{};if(!av&&!bv&&card&&(SD_MMC.exists(path(false,i,0))||SD_MMC.exists(path(false,i,1))))storageValid=false;}
  for(int i=0;i<GroupCapacity;i++){ContactGroup a{},b{};bool av=card&&read(true,i,0,a),bv=card&&read(true,i,1,b);groupSlots[i]=bv&&(!av||b.revision>a.revision);groups[i]=bv||av?(groupSlots[i]?b:a):ContactGroup{};if(!av&&!bv&&card&&(SD_MMC.exists(path(true,i,0))||SD_MMC.exists(path(true,i,1))))storageValid=false;}
  // One-time additive import. Keep every original NVS value as a fallback.
  if(!prefs->getBool("contactsSd2",false)&&storageValid){bool ok=true;int old=min(Capacity,int(prefs->getUInt("contacts",0)));for(int i=0;i<old;i++)if(!records[i].revision){String n=prefs->getString(("cn"+String(i)).c_str(),""),number=prefs->getString(("cp"+String(i)).c_str(),"");if(n.length()||number.length()){records[i].used=1;n.toCharArray(records[i].fields[0],64);number.toCharArray(records[i].fields[2],64);ok=save(false,i,records[i],slots[i])&&ok;}}if(ok)prefs->putBool("contactsSd2",true);}
  refresh();
 }
 int listTop()const{return deviceprofile::n70?(view==List||view==ChooseMembers||view==Members?82:77):61;}
 int rowHeight()const{return view==Form||view==Card||view==Settings?(deviceprofile::n70?68:53):deviceprofile::n70?33:28;}
 int visible()const{return view==Form||view==Card||view==Settings?(deviceprofile::n70?3:4):deviceprofile::n70?5:7;}
 void switchTab(int value){tab=value;focus=top=0;refresh();}
 void fieldEditor(int kind,const char* caption,const String& value){editKind=kind;title=caption;edit=value;menu=0;}
 void newContact(){editing=-1;draft=ContactRecord{};formReturn=List;returnFocus=focus;view=Form;focus=top=0;refresh();}
 void editContact(){if(opened<0)return;editing=opened;draft=records[opened];formReturn=Card;view=Form;focus=top=0;refresh();}
 bool saveContact(){
  bool any=false;for(auto& f:draft.fields)any|=f[0]!=0;if(!any){view=formReturn;focus=returnFocus;top=0;refresh();return true;}
  int id=editing;if(id<0)for(int i=0;i<Capacity;i++)if(!records[i].used){id=i;break;}if(id<0){info="Contacts full";return false;}
  draft.used=1;draft.revision=records[id].revision;if(!save(false,id,draft,slots[id]))return false;records[id]=draft;opened=id;view=formReturn;tab=0;focus=top=0;refresh();if(view==List)for(int i=0;i<count;i++)if(ids[i]==id)focus=i;return true;
 }
 void finishEdit(bool accept){
  int kind=editKind;editKind=0;if(!accept)return;edit.replace("\n"," ");edit.trim();
  if(kind==4){filter=edit;focus=top=0;refresh();return;}
  if(kind==1){edit.toCharArray(draft.fields[editField],64);return;}
  int id=kind==3?groupId:-1;if(id<0)for(int i=0;i<GroupCapacity;i++)if(!groups[i].used){id=i;break;}
  if(!edit.length()){info="Enter a group name";return;}if(id<0){info="Groups full";return;}
  for(int i=0;i<GroupCapacity;i++)if(i!=id&&groups[i].used&&edit.equalsIgnoreCase(groups[i].name)){info="Group already exists";return;}
  ContactGroup value=groups[id];value.used=1;edit.toCharArray(value.name,64);if(save(true,id,value,groupSlots[id])){groups[id]=value;view=List;tab=1;focus=top=0;refresh();for(int i=0;i<count;i++)if(ids[i]==id)focus=i;}
 }
 void select(){
  if(view==Settings){lastNameFirst=!lastNameFirst;prefs->putBool("cnOrder",lastNameFirst);return;}
  if(view==Form){if(ids[focus]<7){editField=ids[focus];fieldEditor(1,fieldName(editField),draft.fields[editField]);}return;}
  if(!count)return;
  if(view==ChooseMembers){memberDraft^=1u<<ids[focus];return;}
  if(view==List&&tab){groupId=ids[focus];returnFocus=focus;view=Members;focus=top=0;refresh();return;}
  if(view==List||view==Members){opened=ids[focus];cardReturn=view;cardFocus=focus;cardCount=count;view=Card;focus=top=0;refresh();for(int i=0;i<count;i++)if(ids[i]==2){focus=i;break;}return;}
  if(view==Card)info="not implemented";
 }
 const char* const* labels(int& n)const{
  static const char* list[]={"New contact","Edit","Delete","Copy","SIM contacts","Settings","Help","Exit"};
  static const char* group[]={"New group","Open","Rename","Delete","Settings","Help","Exit"};
  static const char* emptyGroup[]={"New group","Settings","Help","Exit"};
  static const char* form[]={"Add thumbnail","Add detail","Edit label","Writing language","Help","Exit"};
  static const char* details[]={"Voice call","Video call","PTT options","Create message","Edit","Delete","Defaults","Help","Exit"};
  static const char* members[]={"Add members","Remove from group","Rename","Help","Exit"};
  static const char* setting[]={"Change","Help","Exit"};
  static const char* n70List[]={"Open","Voice call","Video call","Create message","New contact","Open conversation","Edit","Delete","Duplicate","Mark/Unmark","Copy","SIM contacts","Send","Memory details","Synchr. Contacts","Settings","Help","Exit"};
  static const char* n70Form[]={"Add detail","Edit label"};
  if(deviceprofile::n70&&view==List&&!tab&&count){n=18;return n70List;}
  if(deviceprofile::n70&&view==Form){n=2;return n70Form;}
  if(view==Form){n=6;return form;}if(view==Card){n=9;return details;}if(view==Members){n=5;return members;}if(view==Settings){n=3;return setting;}
  if(tab){n=count?7:4;return count?group:emptyGroup;}n=8;return list;
 }
 void action(nav::State& state){
  int picked=choice;menu=0;
  if(deviceprofile::n70&&view==List&&!tab&&count){
   if(picked==0){select();return;}
   if(picked==13){info=String(count)+" contacts\nStored on memory card";return;}
   if(picked==4)picked=0;else if(picked==6)picked=1;else if(picked==7)picked=2;else if(picked==15)picked=5;else if(picked==16)picked=6;else if(picked==17)picked=7;
   else{info="not implemented";return;}
  }

  if(view==Form){if(picked==5)saveContact();else info=picked==3?"English":"not implemented";return;}
  if(view==Card){if(picked==4)editContact();else if(picked==5)question=true;else if(picked==8)state.exitApp();else info="not implemented";return;}
  if(view==Settings){if(!picked)select();else if(picked==2)state.exitApp();else info="Choose the contact name order.";return;}
  if(view==Members){if(!picked){memberDraft=groups[groupId].members;view=ChooseMembers;focus=top=0;refresh();}else if(picked==1&&count){ContactGroup g=groups[groupId];g.members&=~(1u<<ids[focus]);if(save(true,groupId,g,groupSlots[groupId]))groups[groupId]=g;refresh();}else if(picked==2)fieldEditor(3,"Group name:",groups[groupId].name);else if(picked==4)state.exitApp();else info="not implemented";return;}
  if(tab){if(!count&&picked)picked+=3;if(!picked)fieldEditor(2,"Group name:","");else if(picked==1)select();else if(picked==2){groupId=ids[focus];fieldEditor(3,"Group name:",groups[groupId].name);}else if(picked==3&&count)question=true;else if(picked==4){view=Settings;focus=top=0;refresh();}else if(picked==6)state.exitApp();else info="not implemented";return;}
  if(!picked)newContact();else if(picked==1&&count){opened=ids[focus];returnFocus=focus;formReturn=List;editContact();formReturn=List;}else if(picked==2&&count)question=true;else if(picked==5){view=Settings;focus=top=0;refresh();}else if(picked==7)state.exitApp();else info="not implemented";
 }
 bool key(nav::State& state,int key){
  if(info.length()){if(key==0||key==1||key==6)info="";return true;}
  if(question){if(key==0||key==6){if(view==List&&tab){int id=ids[focus];ContactGroup value=groups[id];value.used=0;if(save(true,id,value,groupSlots[id]))groups[id]=value;}else{int id=view==Card?opened:ids[focus];ContactRecord value=records[id];value.used=0;if(save(false,id,value,slots[id])){records[id]=value;for(int g=0;g<GroupCapacity;g++)if(groups[g].used&&(groups[g].members&(1u<<id))){ContactGroup group=groups[g];group.members&=~(1u<<id);if(save(true,g,group,groupSlots[g]))groups[g]=group;}view=List;tab=0;}}question=false;refresh();}else if(key==1||key==9)question=false;return true;}
  if(menu){int n;labels(n);if(key==2||key==3)choice=(choice+(key==2?-1:1)+n)%n;else if(key==0||key==6)action(state);else if(key==1)menu=0;return true;}
  if(view==ChooseMembers){if(key==1){ContactGroup g=groups[groupId];g.members=memberDraft;if(save(true,groupId,g,groupSlots[groupId])){groups[groupId]=g;view=Members;focus=top=0;refresh();}}else if(key==0||key==6)select();else if((key==2||key==3)&&count)focus=(focus+(key==2?-1:1)+count)%count;return true;}
  if(key==0){menu=1;choice=menuTop=0;return true;}if(key==6){select();return true;}
  if(key==1){if(view==Form)saveContact();else if(view==List)state.goBack();else if(view==Card){view=cardReturn;focus=cardFocus;top=0;refresh();}else{view=List;focus=returnFocus;top=0;refresh();}return true;}
  if(key==11&&count&&(view==List||view==Card)){question=true;return true;}
  if(deviceprofile::n70&&view==Card&&(key==4||key==5)){
   view=cardReturn;refresh();if(count){int index=0;for(int i=0;i<count;i++)if(ids[i]==opened)index=i;focus=(index+(key==4?-1:1)+count)%count;select();}else{view=Card;refresh();}return true;
  }
  if(view==List&&(key==4||key==5)){switchTab(1-tab);return true;}
  if((key==2||key==3)&&count)focus=(focus+(key==2?-1:1)+count)%count;return true;
 }
 void draw(Renderer& u){
  String heading=view==Form?name(draft):view==Card&&opened>=0?name(records[opened]):view==Members||view==ChooseMembers?String(groups[groupId].name):view==Settings?"Settings":"Contacts";
  if(view==Form&&!draft.fields[0][0]&&!draft.fields[1][0])heading=deviceprofile::n70?"New contact":"Contacts";
  u.chrome(heading.c_str(),art::contacts,view==ChooseMembers?"Mark":"Options",view==Form||view==ChooseMembers?"Done":view==List?"Exit":"Back");
  if(view==List){if(deviceprofile::n70){const int ids[]={2206,2207};u.profileTabs(ids,2,tab);}else u.themedTabs(themewidgets::contacts,2,tab);}
  if(view==Card){
   if(deviceprofile::n70){u.iconScaled(2207,109,44,22);u.centered(String(cardFocus+1)+"/"+String(cardCount),186,46,13);for(int i=0;i<4;i++){u.rect(79+i,53-i,1,1+2*i,0xffff);u.rect(232-i,53-i,1,1+2*i,0xffff);}}
   else{
    if(deviceprofile::n95_1&&u.skin)u.tabGlyph(themewidgets::contact_card,117,37,28,15,u.skin->scrollArrow);
    else u.bitmap(phoneui::contact_card,117,37,28,15,phoneui::contact_card_alpha);
    u.text("1/1",173,34,13);
   }
  }
  if(deviceprofile::n70){u.rect(26,view==List?67:76,1,view==List?180:207,0);if(view!=List)u.rect(26,282,214,1,0);}
  int row=rowHeight(),shown=visible();auto layout=u.rows(top,focus,count,shown,0,listTop(),232,row);
  for(int i=layout.first;i<layout.end;i++){int y=layout.y(i),id=ids[i];if(i==focus)u.selection(0,y,231,row-1);
   if(view==Form||view==Card){
    String value=id==7?"Private":String((view==Form?draft:records[opened]).fields[id]);u.text(String(fieldName(id))+(deviceprofile::n70&&view==Form&&i==focus?":":""),32,y+5,13,0xffff,192);u.text(value,deviceprofile::n70?34:38,y+(deviceprofile::n70?32:26),deviceprofile::n70?13:16,0xffff,187);
    if(deviceprofile::n70&&id>=2&&id<7&&(view==Card||id<5))u.iconScaled(id==2?2460:id==3?2461:id==4?2462:2463,5,y+9,17);
    else if(!deviceprofile::n70&&(id==2||id==3)){
     if(deviceprofile::n95_1&&u.skin)u.tabGlyph({phoneui::contact_phone_alpha,15,20},7,y+5,15,20,i==focus?u.skin->selectedText:u.skin->text);
     else u.bitmap(phoneui::contact_phone,7,y+5,15,20,phoneui::contact_phone_alpha);
    }
   }
   else if(view==Settings){u.text("Name display",16,y+5,16);u.text(lastNameFirst?"Last name First name":"First name Last name",32,y+29,13);}
   else{
    u.text(view==List&&tab?String(groups[id].name):name(records[id]),32,y+4,16,0xffff,194);
    if(view==ChooseMembers){
     bool marked=(memberDraft&(1u<<id))!=0;
     if(deviceprofile::n95_1&&u.skin){
      uint16_t ink=i==focus?u.skin->selectedText:u.skin->text;
      u.rect(7,y+8,12,1,ink);u.rect(7,y+19,12,1,ink);
      u.rect(7,y+9,1,10,ink);u.rect(18,y+9,1,10,ink);
      if(marked)u.nativeMono(nativeart::marked,8,y+9,10,10,ink);
     }else{
      u.rect(7,y+8,12,12,0xffff);u.rect(8,y+9,10,10,0);
      if(marked)u.rect(10,y+11,6,6,Renderer::rgb(0,174,218));
     }
    }
   }
  }u.endRows();u.scrollbar(234,listTop(),shown*row,count,shown,top);
  if(!count)u.centered(view==List&&tab?"(no groups)":view==Card?"(no details)":"(no contacts)",120,deviceprofile::n70?158:136);
  if(view==List&&!tab)u.searchField(filter);
  if(question)u.note("Delete\n"+(view==List&&tab?String(groups[ids[focus]].name):name(records[view==Card?opened:ids[focus]]))+"?",true);
  else if(menu){u.dimForDialog();int n;auto names=labels(n);u.nativeMenu(names,n,choice,menuTop);u.restore(0,297,240,23);u.softkeyText("Select",0);u.softkeyText("Cancel",180);}
  if(info.length())u.note(info);
 }
};
