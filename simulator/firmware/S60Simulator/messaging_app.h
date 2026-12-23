#pragma once
#include <SD_MMC.h>
#include "message_store.h"
#include "mark_selection.h"
#include "message_tabs.h"
#include "generated/message_tabs_art.h"
#include "settings_app.h"
#include "renderer.h"
#include "generated/message_art.h"
#include "generated/bt_message_art.h"

class MessagingApp {
public:
 enum View {Main,Folder,Compose,Read,Settings,Service,CellBroadcast};
 enum Menu {None,MainOptions,Create,EditorOptions,CloseEditor,FolderOptions,ReadOptions,DeleteConfirm,MarkOptions};
 MarkSelection<MessageStore::Capacity> marked;MarkStroke marking;
 MessageStore store;SettingsApp settings{true};
 // File operations have deep FAT/VFS call stacks. Keep record workspaces off
 // loopTask's 8 KB stack, and pass them by reference rather than by value.
 MessageRecord pending{},verified{};
 void clearPending(){memset(&pending,0,sizeof(pending));pending.magic=0x4d534731;}
 View view=Main;Menu menu=None;
 View composeReturnView=Main;int composeReturnFolder=1,composeReturnFocus=0;
 int markParentChoice=0;
 int tabFirst=0,focus=0,top=0,choice=0,menuTop=0,folder=1,type=0,editing=-1,editField=0,field=0,ids[MessageStore::Capacity]{},count=0,readScroll=0;
 bool mounted=false,storageValid=true,exitRequested=false;
 String recipient,subject,body,info,attachmentText;
 static const char* title(int i){static const char* names[]={"Text message","Multimedia message","Audio message","E-mail"};return names[constrain(i,0,3)];}
 static const char* folderName(int i){static const char* names[]={"New message","Inbox","My folders","Mailbox","Drafts","Sent","Outbox","Reports"};return names[constrain(i,0,7)];}
 static String path(int id,int slot){return String("/Interfaz/Messages/message")+id+(slot?"-b.dat":"-a.dat");}
 bool readRecord(int id,int slot,MessageRecord& r){File f=SD_MMC.open(path(id,slot));if(!f)return false;bool ok=f.size()==sizeof(r)&&f.read(reinterpret_cast<uint8_t*>(&r),sizeof(r))==sizeof(r);f.close();return ok&&r.valid();}
 void load(){
  for(int i=0;i<MessageStore::Capacity;i++){memset(&store.records[i],0,sizeof(MessageRecord));store.records[i].magic=0x4d534731;store.slots[i]=0;}storageValid=mounted;if(!mounted)return;
  for(int i=0;i<MessageStore::Capacity;i++){auto& a=pending;auto& b=verified;bool av=readRecord(i,0,a),bv=readRecord(i,1,b);if(av||bv){int slot=bv&&(!av||b.revision>a.revision)?1:0;store.records[i]=slot?b:a;store.slots[i]=slot;}else if(SD_MMC.exists(path(i,0))||SD_MMC.exists(path(i,1)))storageValid=false;}
 }
 void begin(bool card){mounted=card;if(view==Compose){exitRequested=false;return;}load();view=Main;menu=None;focus=top=choice=menuTop=0;info="";exitRequested=false;editField=0;}
 bool writeRecord(int id,const MessageRecord& record){
  if(&record!=&pending)pending=record;auto& r=pending;
  if(!mounted){info="Insert a microSD card";return false;}if(!storageValid){info="Message storage could not be read";return false;}
  SD_MMC.mkdir("/Interfaz");if(!SD_MMC.exists("/Interfaz/Messages")&&!SD_MMC.mkdir("/Interfaz/Messages")){info="Cannot create message folder";return false;}
  r.revision=store.records[id].revision+1;r.checksum=r.hash();int slot=store.records[id].revision?1-store.slots[id]:0;
  File f=SD_MMC.open(path(id,slot),FILE_WRITE);if(!f){info="Could not save message";return false;}bool ok=f.write(reinterpret_cast<const uint8_t*>(&r),sizeof(r))==sizeof(r);f.flush();f.close();
  if(!ok||!readRecord(id,slot,verified)||memcmp(&verified,&r,sizeof(r))){info="Could not verify saved message";return false;}
  store.records[id]=r;store.slots[id]=slot;return true;
 }
 void openFolder(int which){marked.clear();marking.reset();folder=which;count=store.list(folder,ids);view=Folder;focus=top=0;menu=None;}
 int markedCount()const{return marked.count();}
 void markMove(int direction){if(!count)return;bool value=marking.begin(marked.has(ids[focus]));marked.set(ids[focus],value);focus=constrain(focus+direction,0,count-1);marked.set(ids[focus],value);}
 void markAll(bool value){for(int i=0;i<count;i++)marked.set(ids[i],value);}
 bool deleteSelection(){
  int selected=count?ids[focus]:-1;bool multiple=markedCount()>0;bool ok=true;
  for(int i=0;i<count;i++){int id=ids[i];if(multiple?!marked.has(id):id!=selected)continue;clearPending();if(!writeRecord(id,pending)){ok=false;break;}marked.set(id,false);}
  count=store.list(folder,ids);focus=min(focus,max(0,count-1));view=Folder;menu=None;if(!ok)info="Could not delete all messages";return ok;
 }
 int folderRowHeight()const{return deviceprofile::n70?68:folder==1?58:45;}
 int folderVisible()const{return deviceprofile::n70?3:folder==1?4:5;}
 int receiveBluetooth(const String& filePath,const String& filename,const String& sender){
  for(int i=0;i<MessageStore::Capacity;i++)if(store.records[i].folder&&store.records[i].bluetooth()&&filePath==store.records[i].body)return -2;
  int id=store.freeSlot();if(id<0){info="File saved; Inbox is full";return -1;}
  clearPending();pending.folder=1;pending.type=4;pending.reserved[0]=1;pending.timestamp=uint32_t(time(nullptr));
  sender.toCharArray(pending.recipient,sizeof(pending.recipient));filename.toCharArray(pending.subject,sizeof(pending.subject));filePath.toCharArray(pending.body,sizeof(pending.body));
  if(!writeRecord(id,pending))return -1;
  if(view==Folder&&folder==1){int selected=count?ids[focus]:-1;count=store.list(folder,ids);for(int i=0;i<count;i++)if(ids[i]==selected)focus=i;}
  return id;
 }
 bool bluetoothRead()const{return view==Read&&count&&store.records[ids[focus]].bluetooth();}
 void openAttachment(int id){
  auto& r=store.records[id];attachmentText="";File f=SD_MMC.open(r.body,FILE_READ);
  if(!f){info="Received file is unavailable";return;}
  String extension=r.subject;extension.toLowerCase();
  if(extension.endsWith(".txt")||extension.endsWith(".csv")||extension.endsWith(".log")||extension.endsWith(".json")){
   int a=f.read(),b=f.read();bool utf16=a==255&&b==254;f.seek(utf16?2:a==239&&b==187?3:0);
   while(f.available()&&attachmentText.length()<8192){unsigned c=f.read();if(utf16){int hi=f.read();if(hi<0)break;c|=unsigned(hi)<<8;}if(c=='\r')continue;if(c<128)attachmentText+=char(c);else if(utf16&&c<2048){attachmentText+=char(192|(c>>6));attachmentText+=char(128|(c&63));}else if(utf16){attachmentText+=char(224|(c>>12));attachmentText+=char(128|((c>>6)&63));attachmentText+=char(128|(c&63));}else attachmentText+=char(c);}
  }else attachmentText=String(r.subject)+"\n"+String(f.size())+" bytes\n\nSaved on memory card:\n"+r.body;
  f.close();if(r.unread()){pending=r;pending.reserved[0]=0;writeRecord(id,pending);}view=Read;readScroll=0;
 }
 void compose(int kind,int id=-1){composeReturnView=view==Main?Main:Folder;composeReturnFolder=folder;composeReturnFocus=focus;type=kind;editing=id;recipient=id<0?"":store.records[id].recipient;subject=id<0?"":store.records[id].subject;body=id<0?"":store.records[id].body;view=Compose;field=0;menu=None;editField=0;}
 void closeComposer(){menu=None;editField=0;info="";if(composeReturnView==Main){view=Main;focus=composeReturnFocus;top=0;}else{openFolder(composeReturnFolder);focus=min(composeReturnFocus,max(0,count-1));}}
 bool save(int destination){
  if(destination==6&&(!recipient.length()||!body.length())){info=!recipient.length()?"Enter a recipient":"Enter message text";return false;}
  int id=editing<0?store.freeSlot():editing;if(id<0){info="Message storage full";return false;}
  clearPending();auto& r=pending;r.folder=destination;r.type=type;r.timestamp=uint32_t(time(nullptr));recipient.toCharArray(r.recipient,sizeof(r.recipient));subject.toCharArray(r.subject,sizeof(r.subject));body.toCharArray(r.body,sizeof(r.body));
  if(!writeRecord(id,r))return false;if(destination==4){closeComposer();return true;}openFolder(destination);for(int i=0;i<count;i++)if(ids[i]==id)focus=i;info="Saved to Outbox";return true;
 }
 int rowCount()const{return view==Main?8:view==Folder?count:view==Settings?6:0;}
 const char* const* menuLabels(int& n){
  static const char* main[]={"Open","Create message","SIM messages","Cell broadcast","Service command","Settings","Help","Exit"};
  static const char* create[]={"Text message","Multimedia message","Audio message","E-mail"};
  static const char* createN70[]={"Text message","Multimedia message","E-mail"};
  static const char* editor[]={"Send","Add recipient","Insert","Check contacts","Sending options","Message details","Writing language","Help","Exit"};
  static const char* emptyEditor[]={"Add recipient","Insert","Sending options","Message details","Writing language","Help","Exit"};
  static const char* close[]={"Save to Drafts","Delete"};
  static const char* list[]={"Open","Create message","Delete","Message details","Mark/Unmark","Help","Exit"};
  static const char* markedList[]={"Create message","Delete","Mark/Unmark","Help","Exit"};
  static const char* marks[]={"Mark","Mark all","Unmark all"};static const char* unmarks[]={"Unmark","Mark all","Unmark all"};
  static const char* read[]={"Edit","Move to Drafts","Delete","Message details","Help","Exit"};
  static const char* confirm[]={"Delete","Cancel"};
  switch(menu){case Create:n=deviceprofile::n70?3:4;return deviceprofile::n70?createN70:create;case EditorOptions:n=body.length()?9:7;return body.length()?editor:emptyEditor;case CloseEditor:n=2;return close;case FolderOptions:if(markedCount()){n=5;return markedList;}n=7;return list;case MarkOptions:n=3;return count&&marked.has(ids[focus])?unmarks:marks;case ReadOptions:n=6;return read;case DeleteConfirm:n=2;return confirm;default:n=focus==0&&view==Main?7:8;return main+(n==7?1:0);}
 }
 void openMenu(Menu m){menu=m;choice=menuTop=0;}
 void select(){
  if(view==Main){if(focus==0)openMenu(Create);else if(focus==3)info="No mailbox defined";else openFolder(focus);}
  else if(view==Folder&&count){int id=ids[focus];if(store.records[id].bluetooth())openAttachment(id);else if(folder==4)compose(store.records[id].type,id);else{view=Read;readScroll=0;}}
  else if(view==Compose)editField=field+1;
 }
 void menuAction(){
  int selected=choice;Menu previous=menu;menu=None;if(previous==MainOptions&&focus==0&&view==Main)selected++;if(previous==EditorOptions&&!body.length()){const int map[]={1,2,4,5,6,7,8};selected=map[constrain(selected,0,6)];}
  if(previous==MarkOptions){if(selected==0&&count)marked.toggle(ids[focus]);else if(selected==1)markAll(true);else if(selected==2)marked.clear();return;}
  if(previous==FolderOptions){if(markedCount()){const int actions[]={1,2,4,5,6};selected=actions[constrain(selected,0,4)];}if(selected==4){markParentChoice=choice;openMenu(MarkOptions);return;}if(selected>=5)--selected;}
  if(previous==Create){compose(deviceprofile::n70&&selected==2?3:selected);return;}
  if(previous==CloseEditor){if(selected==0)save(4);else if(editing>=0){clearPending();if(writeRecord(editing,pending))closeComposer();}else closeComposer();return;}
  if(previous==DeleteConfirm){if(selected==0&&count)deleteSelection();return;}
  if((previous==FolderOptions||previous==ReadOptions)&&count&&store.records[ids[focus]].bluetooth()){
   if(selected==0)openAttachment(ids[focus]);else if(selected==1&&previous==FolderOptions)openMenu(Create);else if(selected==2)openMenu(DeleteConfirm);else if(selected==3){auto& r=store.records[ids[focus]];info=String("Bluetooth\n")+r.subject+"\nFrom: "+r.recipient;}else if(selected==5)exitRequested=true;else info="The file is saved in E:\\Received\\Bluetooth";return;
  }
  if(previous==MainOptions){if(selected==0)select();else if(selected==1)openMenu(Create);else if(selected==2)info="SIM not available";else if(selected==3){view=CellBroadcast;focus=top=0;}else if(selected==4){view=Service;body="";}else if(selected==5){view=Settings;focus=top=0;settings.begin(mounted);}else if(selected==7)exitRequested=true;else info="Create a message, or open a message folder.";return;}
  if(previous==EditorOptions){if(selected==0)save(6);else if(selected==1){field=0;editField=1;}else if(selected==2){info="Attachment support is not implemented";}else if(selected==3)info=recipient.length()?"Recipient: "+recipient:"Enter a recipient";else if(selected==4)info="Saved messages remain in Outbox until a transport is connected.";else if(selected==5)info=String(title(type))+"\n"+body.length()+" characters";else if(selected==6)info="English";else if(selected==8)openMenu(CloseEditor);else info="Tap To or the message body to edit.";return;}
  if(previous==FolderOptions||previous==ReadOptions){if(selected==0){if(previous==ReadOptions&&count)compose(store.records[ids[focus]].type,ids[focus]);else select();}else if(selected==1){if(previous==ReadOptions&&count){pending=store.records[ids[focus]];pending.folder=4;if(writeRecord(ids[focus],pending))openFolder(4);}else openMenu(Create);}else if(selected==2&&count)openMenu(DeleteConfirm);else if(selected==3&&count)info=String(title(store.records[ids[focus]].type))+"\n"+strlen(store.records[ids[focus]].body)+" characters";else if(selected==5)exitRequested=true;else info="Messages are stored on the memory card.";}
 }
 void key(int key){
  if(view==Settings){settings.key(key);if(settings.exitRequested){view=Main;focus=top=0;}return;}
  if(info.length()){if(key==0||key==1||key==6||key==9)info="";return;}
  if(menu==DeleteConfirm){if(key==0||key==6){choice=0;menuAction();}else if(key==1||key==9)menu=None;return;}
  if(menu){int n;menuLabels(n);if(key==2||key==3)choice=(choice+(key==2?-1:1)+n)%n;else if(key==6||key==0||key==5)menuAction();else if(key==1||key==9||key==4){if(menu==MarkOptions){menu=FolderOptions;choice=markParentChoice;}else menu=None;}return;}
  if(key==1){if(view==Compose){if(recipient.length()||body.length()||subject.length())openMenu(CloseEditor);else{view=Main;focus=top=0;}}else if(view==Read)view=Folder;else if(view!=Main){view=Main;focus=top=0;}else exitRequested=true;return;}
  if(key==0){openMenu(view==Compose?EditorOptions:view==Folder?FolderOptions:view==Read?ReadOptions:MainOptions);return;}
  if(key==6){select();return;}
  if(key==8&&view==Compose){save(6);return;}
  if(key==11&&view==Folder&&count){openMenu(DeleteConfirm);return;}
  if(view==Folder&&(key==4||key==5)){openFolder(MessageTabs::move(folder,key==4?-1:1));return;}
  if(view==Compose){if(key==2||key==3)field=(field+(key==2?-1:1)+(type==1||type==3?3:2))%(type==1||type==3?3:2);return;}
  if(view==Read&&(key==2||key==3)){readScroll=max(0,readScroll+(key==2?-1:1));return;}
  int n=rowCount();if(n&&(key>=2&&key<=5))focus=(focus+(key==2||key==4?-1:1)+n)%n;
 }
 void text(Renderer& u,const String& value,int x,int y,int width,int rows,int skip=0,int fontSize=13){String line;int row=0;for(size_t i=0;i<=value.length();i++){char c=i<value.length()?value[i]:'\n';if(c=='\n'||u.textWidth(line+String(c),fontSize)>width){if(row>=skip&&row<skip+rows)u.text(line,x,y+(row-skip)*23,fontSize,0xffff,width);line="";row++;if(row>=skip+rows)break;if(c=='\n')continue;}line+=c;}}
 void softkeys(Renderer& u,const char* left,const char* right){u.restore(0,297,240,23);u.softkeyText(left,0);u.softkeyText(right,240-u.textWidth(right,17));}
 void icon(Renderer& u,int id,int x,int y){if(deviceprofile::n70){u.iconScaled(2230+constrain(id,0,7),x,y,28);return;}u.bitmap(msgart::icons[constrain(id,0,7)],x,y,28,28,msgart::masks[constrain(id,0,7)]);}
 void draw(Renderer& u){
  if(view==Settings){settings.draw(u);return;}
  const auto* skin=deviceprofile::n95_1?u.skin:nullptr;
  const char* name=view==Main?"Messaging":view==Compose?title(type):bluetoothRead()?store.records[ids[focus]].subject:view==Read&&count?title(store.records[ids[focus]].type):view==Settings?"Settings":view==Service?"Service commands":view==CellBroadcast?"Cell broadcast":folderName(folder);
  u.chrome(name,art::messaging,"Options",view==Main?"Exit":view==Compose?"Close":"Back");
  if(view==Main){int origin=deviceprofile::n70?76:62,row=deviceprofile::n70?51:37,visible=deviceprofile::n70?4:6;if(deviceprofile::n70){constexpr int bottom=282;u.rect(68,origin,1,bottom-origin+1,0);u.rect(68,bottom,240-68,1,0);}auto layout=u.rows(top,focus,8,visible,0,origin,232,row);for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==focus)u.selection(0,y,231,row-1);icon(u,i,28,y+(deviceprofile::n70?10:3));u.text(folderName(i),deviceprofile::n70?76:78,y+(deviceprofile::n70?12:7),16,0xffff,deviceprofile::n70?156:150);}u.endRows();u.scrollbar(234,origin,visible*row,8,visible,top);}
  else if(view==Folder){u.nativeTabs(messagetabsart::tabs,MessageTabs::index(folder),tabFirst);if(!count)u.centered(folder==7?"(no reports)":"(no messages)",120,deviceprofile::n70?158:136);int row=folderRowHeight(),visible=folderVisible(),origin=deviceprofile::messageListTop;if(deviceprofile::n70){u.rect(26,76,1,207,0);u.rect(26,282,214,1,0);}auto layout=u.rows(top,focus,count,visible,0,origin,232,row);for(int i=layout.first;i<layout.end;i++){auto& m=store.records[ids[i]];int y=layout.y(i);if(i==focus)u.selection(0,y,231,row-4);if(m.bluetooth()){u.bitmap(m.unread()?btmsgart::bt_unread:btmsgart::bt_read,6,y+3,20,24,m.unread()?btmsgart::bt_unread_alpha:btmsgart::bt_read_alpha);u.text("Bluetooth",31,y+7,16,0xffff,197);u.text(m.subject,39,y+30,13,0xffff,189);}else{u.iconScaled(art::messaging,6,y+5,28);u.text(m.recipient[0]?m.recipient:"(no recipient)",42,y+2,16,0xffff,186);u.text(folder==6?String("Waiting: ")+m.body:String(m.body),42,y+25,13,0xffff,186);}if(marked.has(ids[i]))u.nativeIcon(nativeart::marked,200,y+10,11,11);}u.endRows();u.scrollbar(234,origin,visible*row,count,visible,top);}
  else if(bluetoothRead()){
   u.restore(76,0,149,54);u.text(store.records[ids[focus]].subject,76,13,11,0xffff,133);
   if(!skin)u.rect(0,55,232,239,Renderer::rgb(165,161,170));
   u.rect(0,55,232,1,skin?skin->headingSeparator:Renderer::rgb(232,229,235));
   text(u,attachmentText,9,69,215,10,readScroll,16);
  }
  else if(view==Compose||view==Read){String to=recipient,content=body,sub=subject;int kind=type;if(view==Read&&count){auto& m=store.records[ids[focus]];to=m.recipient;content=m.body;sub=m.subject;kind=m.type;}
   u.text(String(160-int(content.length()%160))+" ("+String(max(1,(int(content.length())+159)/160))+")",85,34,13);u.text("To",53,64,13);u.text(to,80,64,13,0xffff,148);u.rect(0,85,229,1,skin?skin->headingSeparator:Renderer::rgb(140,136,141));
   int y=103;if(kind==1||kind==3){u.text("Subject: "+sub,4,94,13,0xffff,225);y=123;}
   for(int line=y+20;line<294;line+=23)u.rect(4,line,221,1,skin?skin->editorRule:Renderer::rgb(107,104,110));text(u,content,4,y,221,(294-y)/23,view==Read?readScroll:0);
   if(view==Compose){int fy=field==0?84:field==1&&kind!=0&&kind!=2?118:y+20;u.rect(4,fy,221,1,skin?skin->accent:Renderer::rgb(0,174,218));}
  }else if(view==Settings){const char* rows[]={"Text message","Multimedia message","E-mail","Service message","Cell broadcast","Other"};if(focus<top)top=focus;if(focus>=top+4)top=focus-3;for(int i=top;i<min(6,top+4);i++){int y=61+(i-top)*56;if(i==focus)u.selection(0,y,231,55);u.text(rows[i],16,y+5,16);}u.scrollbar(234,61,224,6,4,top,focus);}
  else if(view==Service){text(u,body,4,100,220,7);}else if(view==CellBroadcast)u.centered("(no topics)",120,136);
  if(menu==DeleteConfirm)u.note(markedCount()>1?"Delete "+String(markedCount())+" messages?":"Delete message?",true);
  else if(menu==CloseEditor||menu==Create){int n;auto labels=menuLabels(n);u.titledChoice(menu==Create?"Create:":"Close message:",labels,n,choice);}
  else if(menu){u.dimForDialog();int n;auto labels=menuLabels(n);if(menu==MarkOptions){menu=FolderOptions;int pn;auto parent=menuLabels(pn);menu=MarkOptions;int pt=0;u.nativeMenu(parent,pn,markParentChoice,pt);u.rowViewCount=0;u.nativeSubmenu(labels,n,choice,pn,markParentChoice);}else u.nativeMenu(labels,n,choice,menuTop);softkeys(u,"Select","Cancel");}
  if(info.length())u.note(info);

 }
};
