#pragma once
// Included after the application's key dispatcher. Touch uses the same actions
// and modal priority as the physical keyboard, so Back/Exit share one history.
using touchui::Action;
bool saveMenu(){bool ok=preferences.putBytes("menuLayout",&menuLayout.data,sizeof(menuLayout.data))==sizeof(menuLayout.data);if(!ok)message("Could not save menu layout");return ok;}
void beginEditor(int owner,String& value,const String& title,unsigned limit,bool number=false){editorOwner=owner;editOriginal=value;keyboard.open(value,title,limit,number);dirty=true;}
void startFolderEditor(){newFolderName="";beginEditor(3,newFolderName,"Folder name:",47);}
int moveOrigin=0,pickerPage=nav::Menu;
void listDestinations(int page){
 pickerPage=page;folderCount=0;folderPages[folderCount++]=page;
 auto& source=menuLayout.data.nodes[folderPicker];int ids[MenuLayout::Capacity],n=menuLayout.list(page,ids);
 for(int i=0;i<n;i++){auto& node=menuLayout.data.nodes[ids[i]];if(!node.app&&(source.app||!menuLayout.descendant(node.page,source.page)))folderPages[folderCount++]=node.page;}
 folderChoice=folderTop=0;
}
int parentFolder(int page){for(int i=0;i<menuLayout.data.count;i++)if(!menuLayout.data.nodes[i].app&&menuLayout.data.nodes[i].page==page)return menuLayout.data.nodes[i].parent;return nav::Menu;}
void openDestination(){if(folderChoice>0)listDestinations(folderPages[folderChoice]);dirty=true;}
void startMove(bool toFolder){
 int n;grid(n);if(!n)return;moveOrigin=state.selected;moveNode=menuIds[state.selected];
 if(toFolder){folderPicker=moveNode;moveNode=-1;listDestinations(nav::Menu);}dirty=true;
}
void endEditor(bool accept){
 int owner=editorOwner;String* target=keyboard.target;if(!accept&&target)*target=editOriginal;keyboard.close();editorOwner=editorKind=0;
 if(owner==10)webApp.finish(accept);
 else if(owner==1)notesApp.finish(accept);
 else if(owner==9){wlanLink.finish(accept);if(wlanLink.info.length()){message(wlanLink.info);wlanLink.info="";}}
 else if(owner==2)phoneApps.key(state,accept?0:1);
 else if(owner==3&&accept){newFolderName.trim();int id=menuLayout.create(newFolderName.c_str(),int(state.page),art::applications);if(id<0)message("Folder name exists, is empty, or menu is full");else{saveMenu();int n;grid(n);for(int i=0;i<n;i++)if(menuIds[i]==id)state.selected=i;}}
 else if(owner==4)xplore.key(accept?0:1);
 else if(owner==5)messaging.editField=0;
 else if(owner==6){if(accept){String error=manualClock.apply(settings.clockText,settings.clockEdit==2);if(error.length())settings.info=error;else updateClockDate();}settings.clockEdit=0;}
 else if(owner==7)phoneApps.contacts.finishEdit(accept);
 else if(owner==8)bluetooth.finishEdit(accept);
 dirty=true;
}
void syncEditor(){
 if(keyboard.active||state.switcher||popup)return;
 if(state.page==nav::Web&&webApp.edit&&!webApp.info.length()){beginEditor(10,webApp.editText,webApp.editorTitle(),webApp.editorLimit(),false);return;}
 if(state.page==nav::Notes&&notesApp.editing&&!notesApp.info.length()){beginEditor(1,notesApp.body,"Note",8192,false);return;}
 if(state.page==nav::WifiDetails&&wlanLink.edit){beginEditor(9,wlanLink.edit==1?wlanLink.selected.name:wlanLink.password,wlanLink.edit==1?"Network name":"WLAN password",wlanLink.edit==1?32:64,false);return;}
 if(bluetooth.editKind){beginEditor(8,bluetooth.edit,bluetooth.editorTitle,(bluetooth.editKind==2||bluetooth.editKind==3)?16:31,bluetooth.editKind==2||bluetooth.editKind==3);return;}
 if(state.page==nav::Contacts){auto& c=phoneApps.contacts;if(c.editKind&&!c.info.length()){beginEditor(7,c.edit,c.title,63,c.editKind==1&&(c.editField==2||c.editField==3));return;}}
 if(state.page==nav::Settings&&settings.clockEdit&&!settings.info.length()){beginEditor(6,settings.clockText,settings.clockEdit==1?"Time (HHMM)":"Date (DDMMYYYY)",settings.clockEdit==1?4:8,true);return;}
 if(state.page==nav::Messaging&&messaging.editField&&!messaging.info.length()){
  int f=messaging.editField;bool subject=(messaging.type==1||messaging.type==3)&&f==2;
  beginEditor(5,f==1?messaging.recipient:subject?messaging.subject:messaging.body,f==1?"To":subject?"Subject":MessagingApp::title(messaging.type),f==1||subject?95:1024,f==1&&messaging.type!=3);return;
 }
 if(!state.switcher&&!popup&&PhoneApps::handles(state.page)&&phoneApps.editKind&&!phoneApps.info.length()){editorKind=phoneApps.editKind;beginEditor(2,phoneApps.edit,phoneApps.editorTitle,180,phoneApps.editKind==2);}
 else if(!state.switcher&&!popup&&state.page==nav::Files&&xplore.inputAction&&!xplore.info.length()&&!xplore.question.length()){editorKind=xplore.inputAction;beginEditor(4,xplore.input,xplore.title,xplore.inputAction==5?2048:128);}
}
void keyboardAction(int code){if(code==touchui::Keyboard::Done)endEditor(true);else if(code==touchui::Keyboard::Cancel)endEditor(false);else{keyboard.insert(code);dirty=true;}}
bool interactionKey(int key){
 if(keyboard.active){
  if(key==0)endEditor(true);else if(key==1||key==9)endEditor(false);else if(key==11)keyboardAction(touchui::Keyboard::Backspace);
  else if(key==10)keyboardAction(touchui::Keyboard::Space);
  else if(key>=2&&key<=5){keyboard.navigate(touchTargets,key);dirty=true;}
  else if(key==6&&touchTargets.count)keyboardAction(touchTargets.hits[keyboard.selected%touchTargets.count].value);
  return true;
 }
 if(bluetooth.question){if(key==0||key==6)bluetooth.answerQuestion(true);else if(key==1||key==9)bluetooth.answerQuestion(false);return true;}
 if(bluetooth.removingAddress.length())return true;
 if(bluetooth.confirmPair){if(key==0||key==6)bluetooth.confirm(true);else if(key==1||key==9)bluetooth.confirm(false);return true;}
 if(bluetooth.files.state==BluetoothFiles::Offer){if(key==0||key==6)bluetooth.files.accept(true);else if(key==1||key==9)bluetooth.files.accept(false);return true;}
 if(bluetooth.files.state==BluetoothFiles::Sending||bluetooth.files.state==BluetoothFiles::Pairing){if(key==1||key==9)bluetooth.files.cancel();return true;}
 if(newMessageNotice){if(key==0||key==6){if(messaging.view==MessagingApp::Compose&&(messaging.body.length()||messaging.recipient.length()||messaging.subject.length())&&!messaging.save(4))return true;newMessageNotice=false;openPage(nav::Messaging,true);messaging.openFolder(1);}else if(key==1||key==9)newMessageNotice=false;return true;}
 if(folderPicker>=0){if(key==1){if(pickerPage!=nav::Menu)listDestinations(parentFolder(pickerPage));else{folderPicker=-1;state.selected=moveOrigin;}}else if(key==9){folderPicker=-1;state.selected=moveOrigin;}else if(key==2||key==3)folderChoice=(folderChoice+(key==2?-1:1)+folderCount)%folderCount;else if(key==6)openDestination();else if(key==0){if(menuLayout.move(folderPicker,folderPages[folderChoice]))saveMenu();folderPicker=-1;state.selected=0;}return true;}
 if(moveNode>=0){if(key==1||key==9){moveNode=-1;state.selected=moveOrigin;return true;}if(key==0||key==6){menuLayout.move(moveNode,int(state.page),state.selected);saveMenu();moveNode=-1;return true;}if(key>=2&&key<=5){int n;grid(n);if(listView)state.move(key==2||key==4?-1:1,n);else state.moveGrid(key,n);return true;}return true;}
 if(state.page==nav::Dialer&&!state.switcher&&!popup){
  if(key==11){if(dialNumber.length())dialNumber.remove(dialNumber.length()-1);}
  else if(key==0||key==8)message("Calling is not implemented");
  else if(key==6){if(dialNumber.length()<40)dialNumber+="123456789*0#"[state.selected%12];}
  else if(key==1||key==9)leavePage();else if(key>=2&&key<=5)state.moveGrid(key,12);return true;
 }return false;
}
void softTargets(){
 if(ui.landscape){touchTargets.add(216,0,104,26,Action::Key,1);touchTargets.add(216,214,104,26,Action::Key,0);}
 else {int y=deviceprofile::n70?294:296,w=deviceprofile::n70?110:80;touchTargets.add(0,y,w,320-y,Action::Key,0);touchTargets.add(240-w,y,w,320-y,Action::Key,1);}
}
void rowTargets(Action action,int count,int first,int y,int height,int visible,int x=0,int width=232){
 const touchui::RowViewport* view=nullptr;for(int i=ui.rowViewCount-1;i>=0;i--){auto& v=ui.rowViews[i];if(v.y==y&&v.row==height&&v.count==count&&v.columns==1){view=&v;break;}}
 int offset=view?view->offset:first*height;int begin=max(0,offset)/height;
 for(int i=begin;i<min(count,begin+visible+1);i++){int yy=y+i*height-offset,top=max(y,yy),bottom=min(y+visible*height,yy+height);if(bottom>top)touchTargets.add(x,top,width,bottom-top,action,i);}
}
void menuTargets(Action action){for(int i=0;i<ui.menuHitCount;i++){auto& h=ui.menuHits[i];touchTargets.add(h.x,h.y,h.w,h.h,action,h.index);}}
void phoneTargets(){
 auto& a=phoneApps;auto p=state.page;
 if(p==nav::MusicPlayer&&a.mediaScanning&&a.refreshDialog){touchTargets.clear();touchTargets.add(160,296,80,24,Action::Key,1);return;}
 if(p==nav::Contacts){auto& c=a.contacts;if(c.info.length()||c.question){touchTargets.clear();softTargets();return;}if(c.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);return;}if(c.view==ContactsApp::List){touchTargets.add(deviceprofile::n70?86:73,deviceprofile::n70?44:32,deviceprofile::n70?70:75,26,Action::AppTab,0);touchTargets.add(deviceprofile::n70?156:148,deviceprofile::n70?44:32,deviceprofile::n70?70:78,26,Action::AppTab,1);}if(deviceprofile::n70&&c.view==ContactsApp::Card){touchTargets.add(72,44,18,23,Action::Key,4);touchTargets.add(225,44,15,23,Action::Key,5);}rowTargets(Action::AppFocus,c.count,c.top,c.listTop(),c.rowHeight(),c.visible());if(c.view==ContactsApp::List&&!c.tab)touchTargets.add(2,deviceprofile::n70?250:268,236,deviceprofile::n70?33:26,Action::AppFocus,-1);return;}
 if(a.info.length()||a.deletePhoto||a.calendarDelete){touchTargets.clear();softTargets();if(!a.deletePhoto&&!a.calendarDelete)touchTargets.add(0,60,240,235,Action::Key,0);return;}
 if(a.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);return;}
 if(p==nav::MusicPlayer&&deviceprofile::n70&&a.view==3){touchTargets.clear();softTargets();touchTargets.add(170,38,36,23,Action::MusicControl,4);touchTargets.add(170,97,36,23,Action::MusicControl,5);touchTargets.add(147,61,24,36,Action::MusicControl,7);touchTargets.add(205,61,24,36,Action::MusicControl,8);touchTargets.add(171,61,34,36,Action::MusicControl,6);return;}
 if(p==nav::MusicPlayer){if(a.view==0)rowTargets(Action::AppFocus,2,0,61,60,2);else if(a.view==1)rowTargets(Action::AppFocus,6,a.top,deviceprofile::n70?76:61,deviceprofile::n70?32:28,deviceprofile::n70?6:8);else if(a.view==2)rowTargets(Action::AppFocus,a.songCount,a.top,61,28,8);else{touchTargets.add(57,242,43,35,Action::MusicControl,4);touchTargets.add(100,242,40,35,Action::MusicControl,6);touchTargets.add(140,242,43,35,Action::MusicControl,5);touchTargets.add(100,277,40,19,Action::MusicControl,3);touchTargets.add(15,195,210,31,Action::MusicSeek);}}
 else if(p==nav::Gallery){if(!a.view)rowTargets(Action::AppFocus,a.galleryRootCount(),a.top,deviceprofile::n70?76:61,deviceprofile::n70?51:36,deviceprofile::n70?4:6);else if(a.view==2)rowTargets(Action::AppFocus,a.songCount,a.top,62,36,6);else if(a.view==4)rowTargets(Action::AppFocus,a.galleryCount,a.top,62,36,6);else if(a.view==1){touchTargets.clear();touchTargets.add(0,0,240,320,Action::AppPhoto);if(deviceprofile::n70){touchTargets.add(0,72,61,35,Action::AppPhoto,1);touchTargets.add(185,72,55,35,Action::AppPhoto,2);}softTargets();}else if(a.view==3){if(a.photoFullscreen)touchTargets.clear();touchTargets.add(0,a.photoFullscreen?0:55,240,a.photoFullscreen?320:220,Action::PhotoPan);}}
 else if(p==nav::Web&&!a.view)rowTargets(Action::AppFocus,7,a.top,60,29,8);
 else if(p==nav::RomPatcher){rowTargets(Action::AppFocus,a.patchCount,0,61,28,2);touchTargets.add(2,268,236,26,Action::AppFocus,-1);}
 else if(p==nav::Calendar){if(!a.view){tm t{};t.tm_year=a.calendarYear-1900;t.tm_mon=a.calendarMonth-1;t.tm_mday=1;t.tm_isdst=-1;mktime(&t);int offset=(t.tm_wday+6)%7;for(int d=1;d<=a.days();d++){int cell=d-1+offset;touchTargets.add((deviceprofile::n70?28:30)+cell%7*(deviceprofile::n70?30:29),(deviceprofile::n70?95:88)+cell/7*(deviceprofile::n70?31:32),deviceprofile::n70?30:29,deviceprofile::n70?31:32,Action::CalendarDay,d);}}else rowTargets(Action::AppFocus,a.calendarCount,a.top,65,45,5);}
}
void xploreTargets(){
 auto& a=xplore;
 if(a.info.length()||a.question.length()||a.copyIn){touchTargets.clear();softTargets();if(a.info.length())touchTargets.add(0,60,240,235,Action::Key,0);return;}
 if(a.menu!=Xplore::None){touchTargets.clear();softTargets();int n;a.labels(n);
  if(a.menu==Xplore::Config)rowTargets(Action::XpMenu,n,a.configTop,33,32,6,2,234);
  else if(a.menu==Xplore::Root){for(int i=0;i<n;i++)touchTargets.add(9,141+i*15+(i==9?4:0),110,15,Action::XpMenu,i);}
  else {int y=min(139+a.rootChoice*15,285-(min(11,n-a.menuTop)*15+7));rowTargets(Action::XpMenu,n,a.menuTop,y+2,15,11,111,110);}return;
 }
 if(a.viewing){touchTargets.add(0,40,240,120,Action::Key,2);touchTargets.add(0,160,240,130,Action::Key,3);return;}
 rowTargets(Action::XpRow,a.count,a.top,20,15,18,0,237);
}
bool settingsActive(){return state.page==nav::Settings||(state.page==nav::Messaging&&messaging.view==MessagingApp::Settings);}
SettingsApp& settingsController(){return state.page==nav::Settings?settings:messaging.settings;}
void settingsTargets(){auto& a=settingsController();if(a.info.length()){touchTargets.clear();softTargets();touchTargets.add(0,60,240,235,Action::Key,0);}else if(a.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);}else{rowTargets(Action::SettingsFocus,a.count,a.top,a.listTop(),a.rowHeight(),a.visible());if(deviceprofile::n70&&!a.messagingMode&&a.page>=1&&a.page<=9)for(int i=0;i<4;i++)touchTargets.add(86+i*35,44,35,24,Action::SettingsTab,a.tabFirst()+i+1);if(!deviceprofile::n70&&!a.messagingMode&&a.page>=1&&a.page<=4)for(int i=0;i<4;i++)touchTargets.add(86+i*31,32,31,25,Action::SettingsTab,i+1);}}
void messagingTargets(){
 auto& a=messaging;
 if(a.menu==MessagingApp::DeleteConfirm){touchTargets.clear();softTargets();return;}
 if(a.info.length()){touchTargets.clear();softTargets();touchTargets.add(0,60,240,235,Action::Key,0);return;}
 if(a.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);return;}
 if(a.view==MessagingApp::Main)rowTargets(Action::MessageFocus,8,a.top,deviceprofile::n70?76:62,deviceprofile::n70?51:37,deviceprofile::n70?4:6);
 else if(a.view==MessagingApp::Folder){
  constexpr int x=deviceprofile::messageTabX,y=deviceprofile::messageTabY,w=deviceprofile::messageTabWidth,h=deviceprofile::messageTabHeight;
  int active=MessageTabs::index(a.folder),offset=ui.scrollOwner==&a.tabFirst?ui.dragScroll.position:a.tabFirst*w;
  for(int i=0;i<6;i++){int left=x+i*w-offset,l=max(x,left),r=min(x+4*w,left+w);if(r>l)touchTargets.add(l,y,r-l,h,Action::MessageTab,MessageTabs::folders[i]);}
  if(active>0)touchTargets.add(x-14,y,14,h,Action::MessageTab,MessageTabs::move(a.folder,-1));
  if(active<5)touchTargets.add(x+4*w,y,14,h,Action::MessageTab,MessageTabs::move(a.folder,1));
  rowTargets(Action::MessageFocus,a.count,a.top,deviceprofile::messageListTop,a.folderRowHeight(),a.folderVisible());
 }
 else if(a.view==MessagingApp::Compose){touchTargets.add(0,58,240,29,Action::MessageField,0);bool subject=a.type==1||a.type==3;if(subject)touchTargets.add(0,88,240,34,Action::MessageField,1);touchTargets.add(0,subject?123:90,240,subject?171:204,Action::MessageField,subject?2:1);}
 else if(a.view==MessagingApp::Settings)rowTargets(Action::MessageFocus,6,a.top,61,56,4);
}
void drawInteraction(){
 touchTargets.clear();syncEditor();softTargets();
 if(keyboard.active){ui.rowViewCount=0;keyboard.draw(ui,touchTargets,editorOwner);return;}
 if(bluetooth.question||bluetooth.removingAddress.length()){
  ui.rowViewCount=0;touchTargets.clear();softTargets();
  String prompt=bluetooth.question==1?"Delete pairing with\n"+bluetooth.questionName+"?":bluetooth.question==2?String("Delete all pairings?"):bluetooth.question==3?String("Connections will take place automatically without confirmation.\nContinue?"):String("Deleting pairing...");
  ui.note(prompt,bluetooth.question!=0,false);return;
 }
 if(bluetooth.files.state==BluetoothFiles::Offer){
  ui.rowViewCount=0;touchTargets.clear();softTargets();auto& f=bluetooth.files;
  String sender=preferences.getString(("btP"+f.address).c_str(),f.address);bool paired=false;for(int i=0;i<bluetooth.bondCount;i++)if(bluetooth.bonded[i].address==f.address)paired=true;
  ui.note(String("Receive message via\nBluetooth from ")+(paired?"paired\ndevice ":"\ndevice ")+sender+"?",true);return;
 }
 if(bluetooth.confirmPair||bluetooth.files.state==BluetoothFiles::Sending||bluetooth.files.state==BluetoothFiles::Pairing){
  ui.setLandscape(false);ui.chrome("Bluetooth",nativeart::bluetooth_app,"","Cancel");ui.rowViewCount=0;touchTargets.clear();softTargets();auto& f=bluetooth.files;
  if(bluetooth.confirmPair)ui.note("Confirm passkey\n"+bluetooth.pairNumber+"?",true);
  else if(f.state==BluetoothFiles::Offer)ui.note("Receive file?\n"+f.name+"\n"+String(f.size)+" bytes",true);
  else{
   ui.text(f.state==BluetoothFiles::Pairing?"Pairing...":f.state==BluetoothFiles::Verifying?"Verifying file...":f.state==BluetoothFiles::Sending?"Sending file...":"Receiving file...",12,75,16);
   ui.text(f.name,12,108,16,0xffff,216);ui.text(String(f.done)+" / "+String(f.size)+" bytes",12,142,13);
   const auto* skin=deviceprofile::n95_1?ui.skin:nullptr;
   if(!skin||!ui.skinBitmap(ThemeResources::ProgressTrack,12,177,216,12))ui.rect(12,177,216,12,skin?skin->panel:Renderer::rgb(60,56,65));
   int filled=f.size?int(uint64_t(min(f.done,f.size))*214/f.size):0;
   if(filled&&(!skin||!ui.skinBitmap(ThemeResources::ProgressFill,13,178,filled,10)))ui.rect(13,178,filled,10,skin?skin->accent:Renderer::rgb(0,163,205));
  }
  ui.statusFlags(false,f.state==BluetoothFiles::Sending||f.state==BluetoothFiles::Receiving||f.state==BluetoothFiles::Verifying,messaging.store.unreadCount()>0);return;
 }
 if(newMessageNotice){ui.rowViewCount=0;ui.newMessageNote(messaging.store.unreadCount());touchTargets.clear();softTargets();touchTargets.add(0,ui.height()-98,ui.width(),73,Action::Key,0);return;}
 if(folderPicker>=0){
  ui.dimForDialog();int shown=min(4,folderCount),base=295-35-shown*25;
  const auto* skin=deviceprofile::n95_1?ui.skin:nullptr;
  if(!skin||!ui.skinBitmap(ThemeResources::Popup,0,base,240,295-base))ui.rect(0,base,240,295-base,skin?skin->panel:Renderer::rgb(62,58,66));
  if(skin){ui.selectedRegion={};ui.popupRegion={0,base,240,295-base};}
  ui.text("Move to:",8,base+7,16);
  auto layout=ui.rows(folderTop,folderChoice,folderCount,shown,0,base+35,232,25);
  for(int i=layout.first;i<layout.end;i++){int y=layout.y(i);if(i==folderChoice)ui.selection(5,y,220,25);ui.iconScaled(art::applications,8,y,24);ui.text(folderPages[i]==nav::Menu?"Root folder":menuLayout.title(folderPages[i]),34,y+3,16,0xffff,190);}
  ui.endRows();rowTargets(Action::Folder,folderCount,folderTop,base+35,25,shown);
  ui.scrollbar(232,base+35,shown*25,folderCount,shown,folderTop);ui.restore(0,297,240,23);ui.softkeyText("Move",0);ui.softkeyText(pickerPage==nav::Menu?"Cancel":"Back",180);return;
 }
 if(confirmTaskClose||confirmDelete){touchTargets.clear();softTargets();return;}
 if(notice.length()){touchTargets.clear();touchTargets.add(0,0,ui.width(),ui.height(),Action::Key,-1);return;}
 if(popup){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);return;}
 if(state.switcher){rowTargets(Action::Task,state.runningCount,taskScroll,3,58,3,0,80);touchTargets.add(92,0,148,296,Action::Key,1);touchTargets.add(80,6,12,166,Action::Scroll,0);return;}
 if(state.page==nav::Themes){if(themeApp.info.length()){touchTargets.clear();softTargets();return;}if(themeApp.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);}else if(themeApp.view!=ThemeApp::Preview){rowTargets(Action::Select,themeApp.count(themes),appScroll,themeApp.listTop(),themeApp.rowHeight(),themeApp.visible());if(!deviceprofile::n70&&themeApp.view!=ThemeApp::Root){touchTargets.add(72,32,18,24,Action::Key,4);touchTargets.add(211,32,18,24,Action::Key,5);}}return;}
 if(state.page==nav::AppManager){touchTargets.clear();softTargets();if(!fazManager.modal())rowTargets(Action::FazRow,fazStore.apps.size(),fazManager.top,60,38,6);return;}
 if(isNativePage(state.page)){touchTargets.clear();touchTargets.add(0,0,240,320,Action::SnakesTap);return;}
 if(state.page==nav::Video){
  auto& a=realPlayer;touchTargets.clear();
  if(a.fullScreenVisible()){touchTargets.add(0,0,320,240,Action::VideoControl,RealPlayerApp::PlayPause);touchTargets.add(286,0,34,34,Action::VideoControl,RealPlayerApp::FullScreen);return;}
  softTargets();
  if(a.info.length()||a.details){touchTargets.add(0,60,240,230,Action::Key,6);return;}
  if(a.menu){menuTargets(Action::MenuChoice);return;}
  if(a.view==RealPlayerApp::Files)rowTargets(Action::VideoRow,a.count,a.top,a.listTop(),a.rowHeight(),a.visible());
  else if(a.view==RealPlayerApp::Welcome)touchTargets.add(0,60,240,234,Action::VideoControl,RealPlayerApp::Open);
  else {touchTargets.add(0,60,240,158,Action::VideoControl,RealPlayerApp::FullScreen);touchTargets.add(0,237,240,27,Action::VideoSeek);const int actions[]={RealPlayerApp::Rewind,RealPlayerApp::PlayPause,RealPlayerApp::Stop,RealPlayerApp::Forward};for(int i=0;i<4;i++)touchTargets.add(i*60,265,60,29,Action::VideoControl,actions[i]);}
  return;
 }
 if(state.page==nav::Notes){if(notesApp.info.length()||notesApp.question){touchTargets.clear();softTargets();}else if(notesApp.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);}else rowTargets(Action::Select,notesApp.count,notesApp.top,deviceprofile::notesListTop,deviceprofile::notesRowHeight,deviceprofile::notesVisible);return;}
 if(state.page==nav::Web){if(webApp.info.length()){touchTargets.clear();softTargets();}else if(webApp.menu){touchTargets.clear();softTargets();menuTargets(Action::MenuChoice);}else{if(webApp.fullscreen)touchTargets.clear();else touchTargets.add(0,32,240,28,Action::WebAddress);if(webApp.assisted)touchTargets.add(0,webApp.viewportTop(),240,webApp.viewportHeight(),Action::WebView);else rowTargets(Action::WebRow,webApp.document.rows.size(),webApp.top,webApp.viewportTop(),18,webApp.visibleRows());if(webApp.fullscreen)touchTargets.add(216,296,24,24,Action::Key,0);}return;}
 if(settingsActive()){settingsTargets();return;}
 if(state.page==nav::Messaging){messagingTargets();return;}
 int n;auto items=grid(n);
 if(items){
  if(listView)rowTargets(Action::Select,n,appScroll,deviceprofile::menuListTop,deviceprofile::menuListRowHeight,deviceprofile::menuListRows,0,deviceprofile::menuListWidth);
  else {int offset=ui.scrollOwner==&menuGridStart?ui.dragScroll.position:menuGridStart/3*deviceprofile::gridRowHeight;int first=max(0,offset)/deviceprofile::gridRowHeight*3;for(int i=first;i<min(n,first+(deviceprofile::gridRows+1)*3);i++){int yy=deviceprofile::gridTop+i/3*deviceprofile::gridRowHeight-offset,t=max(deviceprofile::gridTop,yy),b=min(deviceprofile::gridTop+deviceprofile::gridRows*deviceprofile::gridRowHeight,yy+deviceprofile::gridRowHeight-1);if(b>t)touchTargets.add(i%3*80,t,79,b-t,Action::Select,i);}}
  if(moveNode>=0){
   for(int i=0;i<n;i++)if(menuIds[i]==moveNode){
    int x=listView?210:i%3*80+62;
    bool nativeList=deviceprofile::n70&&listView;
    int offset=nativeList&&ui.scrollOwner==&appScroll?ui.dragScroll.position:appScroll*deviceprofile::menuListRowHeight;
    int y=listView?deviceprofile::menuListTop+i*deviceprofile::menuListRowHeight-offset:deviceprofile::gridTop+(i-menuGridStart)/3*deviceprofile::gridRowHeight;
    int top=nativeList?deviceprofile::menuListTop:54,bottom=nativeList?deviceprofile::menuListTop+deviceprofile::menuListRows*deviceprofile::menuListRowHeight:294;
    if(y>=top&&(nativeList?y+12<bottom:y<bottom)){for(int d=0;d<4;d++)ui.rect(x+d,y+6+d,2,2,0x07ff);for(int d=0;d<7;d++)ui.rect(x+3+d,y+9-d,2,2,0x07ff);}
   }
   ui.restore(0,297,240,23);ui.softkeyText("OK",0);ui.softkeyText("Cancel",180);
  }
  return;
 }
 if(PhoneApps::handles(state.page)){phoneTargets();return;}if(state.page==nav::Files){xploreTargets();return;}
 switch(state.page){
  case nav::Home:
   if(deviceprofile::n95_1)touchTargets.add(17,0,66,74,Action::HomeClock);
   else touchTargets.add(16,0,64,70,Action::HomeClock);
   for(int i=0;i<standby::count;i++)touchTargets.add(standby::x(i),standby::top,standby::width,standby::height,Action::HomeIcon,i);
   for(int n=1;n<standby::rowCount;n++){
     int row=standby::rows[n];touchTargets.add(0,homeRowY(row),240,homeRowHeight(row),Action::HomeRow,row);
   }
   break;
  case nav::Dialer:{ui.chrome("Dial number",art::contacts,"Call","Back");uint16_t ink=ui.dialerPanel(5,58,230,30);String number=dialNumber;while(ui.textWidth(number,20)>185&&number.length())number.remove(0,1);ui.text(number.length()?number:"Number",10,61,20,ink,188,false);ui.text("<",211,61,20,ink,24,false);touchTargets.add(198,58,42,30,Action::Key,11);for(int i=0;i<12;i++){int x=i%3*80,y=91+i/3*50;uint16_t keyInk=ui.dialerPanel(x+2,y+2,76,46,i==state.selected);String label("123456789*0#"[i]);ui.text(label,x+40-ui.textWidth(label,20)/2,y+10,20,keyInk,70,false);touchTargets.add(x,y,80,50,Action::Dial,i);}break;}
  case nav::Messaging:rowTargets(Action::Select,7,appScroll,64,36,6);break;
  case nav::Settings:rowTargets(Action::Select,4,appScroll,64,36,6);break;
  case nav::General:rowTargets(Action::Select,5,appScroll,64,36,6);break;
  case nav::Personalisation:case nav::Display:rowTargets(Action::Select,4,0,64,36,6);break;
  case nav::Themes:rowTargets(Action::Select,themes.count,appScroll,64,36,6);break;
  case nav::Wifi:rowTargets(Action::Select,wlan.count,appScroll,62,38,6);break;
  case nav::Bluetooth:if(btSearch)rowTargets(Action::Select,bluetooth.count,btLists.found.first,159,25,5);else{touchTargets.add(deviceprofile::n70?86:0,deviceprofile::n70?44:32,deviceprofile::n70?70:120,28,Action::Tab,0);touchTargets.add(deviceprofile::n70?156:120,deviceprofile::n70?44:32,deviceprofile::n70?70:120,28,Action::Tab,1);if(!btTab)rowTargets(Action::Select,deviceprofile::bluetoothSettingsCount,0,deviceprofile::n70?77:61,deviceprofile::n70?69:59,deviceprofile::bluetoothSettingsCount);else rowTargets(Action::Select,bluetooth.bondCount,btLists.paired.first,deviceprofile::n70?77:61,deviceprofile::n70?34:32,deviceprofile::n70?6:7);}break;
  case nav::Clock:case nav::Calls:{int count=state.page==nav::Clock?deviceprofile::clockTabs:deviceprofile::n70&&callsView==1?3:deviceprofile::callsTabs;int left=deviceprofile::n70?86:0,w=deviceprofile::n70?140:240;if(state.page!=nav::Calls||!deviceprofile::n70||callsView<=1)for(int i=0;i<count;i++)touchTargets.add(left+i*w/count,deviceprofile::n70?44:32,w/count,29,Action::Tab,i);if(deviceprofile::n70&&state.page==nav::Calls&&!callsTab&&!callsView)rowTargets(Action::Select,3,0,76,66,3,0,240);break;}
  case nav::Messages:for(int i=0;i<5;i++)touchTargets.add(i*48,32,48,29,Action::Tab,i);break;
  case nav::Camera:if(deviceprofile::n70)touchTargets.add(0,68,240,180,Action::Key,6);else touchTargets.add(0,25,215,189,Action::Key,6);break;
  case nav::CameraSettings:if(deviceprofile::n70&&cameraQualityChoice>=0){touchTargets.clear();softTargets();for(int i=0;i<3;i++)touchTargets.add(0,69+i*70,59,70,Action::Select,i);}else if(deviceprofile::n70)rowTargets(Action::Select,6,appScroll,77,69,3,0,240);else rowTargets(Action::Select,8,appScroll,26,46,4,0,310);break;
  case nav::Notes:touchTargets.add(0,50,240,240,Action::Edit,1);break;
  case nav::Calculator:if(calcNumberEntry){for(int i=0;i<20;i++)touchTargets.add(8+i%4*56,92+i/4*39,52,35,Action::Select,i);}else{for(int i=0;i<10;i++)touchTargets.add(deviceprofile::n70?155+i%2*43:134+i%2*54,deviceprofile::n70?9+i/2*41:7+i/2*44,deviceprofile::n70?41:48,deviceprofile::n70?36:44,Action::Select,i);touchTargets.add(6,deviceprofile::n70?226:246,228,deviceprofile::n70?48:40,Action::Edit,2);}break;
  case nav::TextFile:touchTargets.add(0,60,240,115,Action::Key,2);touchTargets.add(0,175,240,115,Action::Key,3);break;
  case nav::MemoryDetails:touchTargets.add(0,60,240,230,Action::Key,6);break;
  default:break;
 }
 // Camera's softkey areas stay above its broad preview hit area.
 if(ui.landscape)softTargets();
}
void dispatchTouch(int x,int y){
 auto hit=touchTargets.at(x,y);Serial.printf("TOUCH_UI x=%d y=%d action=%d value=%d\n",x,y,int(hit.action),hit.value);dirty=true;
 switch(hit.action){
  case Action::VideoRow:realPlayer.focus=hit.value;realPlayer.select();break;
  case Action::VideoControl:realPlayer.control(hit.value);break;
  case Action::VideoSeek:realPlayer.beginScrub(x,ui.width());realPlayer.endScrub();break;
  case Action::FazRow:fazManager.selected=hit.value;keyDown(6);break;
  case Action::SnakesTap:snakesApp.tap(x,y);if(snakesApp.exitRequested)leavePage();break;
  case Action::WebAddress:webApp.startAddress();break;
  case Action::WebRow:webApp.activate(hit.value);break;
  case Action::WebView:webApp.remote("tap",x,y-webApp.viewportTop());break;
  case Action::HomeClock:clockTab=0;openPage(nav::Clock,true);break;
  case Action::SettingsFocus:{auto& a=settingsController();a.focus=hit.value;keyDown(6);break;}
  case Action::SettingsTab:settingsController().enter(hit.value);break;
  case Action::MessageFocus:messaging.focus=hit.value;messaging.select();break;
  case Action::MessageField:messaging.field=hit.value;messaging.editField=hit.value+1;break;
  case Action::MessageTab:messaging.openFolder(hit.value);break;
  case Action::MusicControl:phoneApps.musicControl(hit.value);break;
  case Action::MusicSeek:phoneApps.playback.position=uint64_t(phoneApps.playback.duration)*constrain(x-15,0,209)/209;phoneApps.playback.last=millis();break;
  case Action::Key:if(hit.value<0){notice="";ui.force=true;}else keyDown(hit.value);break;
  case Action::Select:if(deviceprofile::n70&&state.page==nav::CameraSettings&&cameraQualityChoice>=0){cameraQualityChoice=hit.value;break;}if(state.page==nav::Bluetooth)bluetoothSelection()=hit.value;else state.selected=hit.value;if(moveNode>=0)interactionKey(6);else activate();break;
  case Action::HomeIcon:homeRow=0;homeIcon=hit.value;activate();break;
  case Action::HomeRow:homeRow=hit.value;activate();break;
 case Action::MenuChoice:if(popup){popupChoice=hit.value;popupAction();}else if(state.page==nav::Video){realPlayer.choice=hit.value;realPlayer.menuAction();if(realPlayer.exitRequested)leavePage();}else if(state.page==nav::Web){webApp.choice=hit.value;webApp.action();if(webApp.exitRequested)leavePage();}else if(state.page==nav::Notes){notesApp.choice=hit.value;notesApp.action();}else if(state.page==nav::Themes){themeApp.choice=hit.value;keyDown(6);}else if(settingsActive()){settingsController().choice=hit.value;keyDown(6);}else if(state.page==nav::Messaging){messaging.choice=hit.value;messaging.menuAction();if(messaging.exitRequested)leavePage();}else if(state.page==nav::Contacts){phoneApps.contacts.choice=hit.value;phoneApps.contacts.action(state);}else{phoneApps.choice=hit.value;phoneApps.menuAction(state);}break;
  case Action::AppFocus:if(state.page==nav::Contacts&&hit.value==-1){phoneApps.contacts.fieldEditor(4,"Search",phoneApps.contacts.filter);break;}if(state.page==nav::RomPatcher&&hit.value==-1){phoneApps.editor(5,"Search",phoneApps.patchFilter);break;}if(state.page==nav::Contacts){phoneApps.contacts.focus=hit.value;phoneApps.contacts.select();}else{phoneApps.focus=hit.value;phoneApps.select(state);}break;
  case Action::AppTab:if(state.page==nav::Contacts)phoneApps.contacts.switchTab(hit.value);else{phoneApps.tab=hit.value;phoneApps.focus=phoneApps.top=0;}break;
  case Action::AppPhoto:if(deviceprofile::n70&&hit.value>0)phoneApps.info="not implemented";else phoneApps.select(state);break;
  case Action::CalendarDay:phoneApps.calendarDay=hit.value;phoneApps.select(state);break;
  case Action::XpRow:xplore.selected=hit.value;xplore.key(6);break;
  case Action::XpMenu:xplore.choice=hit.value;xplore.selectMenu();if(xplore.exitRequested)leavePage();break;
  case Action::Task:state.task=hit.value;keyDown(6);break;
  case Action::Scroll:state.task=min(state.runningCount-1,max(0,(y-6)*state.runningCount/166));break;
  case Action::Tab:if(state.page==nav::Clock)clockTab=hit.value;else if(state.page==nav::Calls){if(deviceprofile::n70&&callsView==1)callsSubTab=hit.value;else callsTab=hit.value;}else if(state.page==nav::Bluetooth){btTab=hit.value;}else{const int ids[]={1,2,4,5,6};messageFolder=ids[hit.value];}break;
  case Action::Edit:if(hit.value==1)beginEditor(1,notes,"Notes",512);else{calcNumberEntry=true;state.selected=0;}break;
  case Action::Type:keyboardAction(hit.value);break;
  case Action::Caret:keyboard.pointCaret(ui,x,y);break;
  case Action::Dial:state.selected=hit.value;interactionKey(6);break;
  case Action::Folder:folderChoice=hit.value;openDestination();break;
  default:break;
 }
}
// Capture the originating control and modal context. Never click through a
// dismissed popup, or activate whichever unrelated control is under release.
uint32_t interactionContext(){
 uint32_t h=2166136261u;auto mix=[&](int v){h=(h^uint32_t(v))*16777619u;};
 mix(state.page);mix(state.switcher);mix(popup);mix(popupParent);mix(confirmTaskClose);mix(confirmDelete);mix(notice.length()>0);
 mix(keyboard.active);mix(editorOwner);mix(editorKind);mix(folderPicker);mix(pickerPage);mix(moveNode>=0);
 mix(bluetooth.question);mix(bluetooth.removingAddress.length()>0);mix(bluetooth.confirmPair);mix(bluetooth.files.state);mix(bluetooth.editKind);mix(newMessageNotice);
 if(state.page==nav::Web){mix(webApp.menu);mix(webApp.edit);mix(webApp.info.length()>0);mix(webApp.assisted);mix(webApp.fullscreen);}
 if(state.page==nav::Video){mix(realPlayer.view);mix(realPlayer.menu);mix(realPlayer.info.length()>0);mix(realPlayer.details);mix(realPlayer.fullscreen);for(unsigned i=0;i<realPlayer.folder.length();i++)mix(realPlayer.folder[i]);}
 if(state.page==nav::Notes){mix(notesApp.menu);mix(notesApp.question);mix(notesApp.info.length()>0);mix(notesApp.editing);}
 if(state.page==nav::Themes){mix(themeApp.view);mix(themeApp.menu);mix(themeApp.info.length()>0);}
 mix(listView);if(state.page==nav::Bluetooth){mix(btSearch);mix(btTab);}
 if(state.page==nav::Clock)mix(clockTab);if(state.page==nav::Calls){mix(callsTab);mix(callsView);mix(callsSubTab);}
 if(settingsActive()){auto& a=settingsController();mix(a.page);mix(a.menu);mix(a.clockEdit);mix(a.info.length()>0);}
 if(state.page==nav::Messaging){mix(messaging.view);mix(messaging.menu);mix(messaging.editField);mix(messaging.info.length()>0);mix(messaging.folder);}
 if(state.page==nav::Contacts){auto& c=phoneApps.contacts;mix(c.view);mix(c.tab);mix(c.menu);mix(c.editKind);mix(c.info.length()>0);mix(c.question);}
 if(PhoneApps::handles(state.page)){mix(phoneApps.view);mix(phoneApps.tab);mix(phoneApps.menu);mix(phoneApps.editKind);mix(phoneApps.info.length()>0);mix(phoneApps.deletePhoto);mix(phoneApps.calendarDelete);}
 if(state.page==nav::Files){mix(xplore.menu);mix(xplore.viewing);mix(xplore.inputAction);mix(xplore.question.length()>0);mix(xplore.info.length()>0);mix(bool(xplore.copyIn));}
 return h;
}
bool sameHit(const touchui::Hit& a,const touchui::Hit& b){return a.action==b.action&&a.value==b.value&&a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
bool selectTouch(const touchui::Hit& hit){
 switch(hit.action){
 case Action::VideoRow:realPlayer.focus=hit.value;break;
 case Action::WebRow:webApp.focus=hit.value;break;
 case Action::Select:if(deviceprofile::n70&&state.page==nav::CameraSettings&&cameraQualityChoice>=0){cameraQualityChoice=hit.value;break;}if(state.page==nav::Bluetooth)bluetoothSelection()=hit.value;else if(state.page==nav::Notes)notesApp.focus=hit.value;else state.selected=hit.value;break;
 case Action::FazRow:fazManager.selected=hit.value;break;
 case Action::MenuChoice:if(popup)popupChoice=hit.value;else if(state.page==nav::Video)realPlayer.choice=hit.value;else if(state.page==nav::Web)webApp.choice=hit.value;else if(state.page==nav::Notes)notesApp.choice=hit.value;else if(state.page==nav::Themes)themeApp.choice=hit.value;else if(settingsActive())settingsController().choice=hit.value;else if(state.page==nav::Messaging)messaging.choice=hit.value;else if(state.page==nav::Contacts)phoneApps.contacts.choice=hit.value;else phoneApps.choice=hit.value;break;
 case Action::SettingsFocus:settingsController().focus=hit.value;break;
 case Action::MessageFocus:messaging.focus=hit.value;break;
 case Action::AppFocus:if(state.page==nav::Contacts&&hit.value==-1){phoneApps.contacts.fieldEditor(4,"Search",phoneApps.contacts.filter);break;}if(state.page==nav::RomPatcher&&hit.value==-1){phoneApps.editor(5,"Search",phoneApps.patchFilter);break;}if(state.page==nav::Contacts)phoneApps.contacts.focus=hit.value;else phoneApps.focus=hit.value;break;
 case Action::XpRow:xplore.selected=hit.value;break;
 case Action::XpMenu:xplore.choice=hit.value;break;
 case Action::Task:state.task=hit.value;break;
 case Action::Folder:folderChoice=hit.value;break;
 case Action::HomeRow:homeRow=hit.value;break;
 case Action::HomeIcon:homeRow=0;homeIcon=hit.value;break;
 default:return false;
 }dirty=true;return true;
}
bool touchMenuOpen(){return (state.page==nav::Video&&realPlayer.menu)||(state.page==nav::Web&&webApp.menu)||(state.page==nav::Notes&&notesApp.menu)||(state.page==nav::Themes&&themeApp.menu)||(state.page==nav::Bluetooth&&btSearch)||popup||(settingsActive()&&settingsController().menu)||(state.page==nav::Messaging&&messaging.menu)||(PhoneApps::handles(state.page)&&phoneApps.menu)||(state.page==nav::Files&&xplore.menu!=Xplore::None);}
bool panTouchTabs(int direction){
 if(popup||state.switcher||keyboard.active||folderPicker>=0||notice.length()||confirmDelete||confirmTaskClose)return false;
 if(settingsActive()){auto& a=settingsController();if(a.menu||a.messagingMode||a.page<1||a.page>(deviceprofile::n70?9:4))return false;a.enter(constrain(a.page+direction,1,deviceprofile::n70?9:4));dirty=true;return true;}
 int* value=nullptr;int count=0;
 if(state.page==nav::Messaging){if(messaging.view!=MessagingApp::Folder||messaging.menu)return false;messaging.openFolder(MessageTabs::move(messaging.folder,direction));dirty=true;return true;}
 if(state.page==nav::Clock){value=&clockTab;count=deviceprofile::clockTabs;}
 else if(state.page==nav::Calls){value=deviceprofile::n70&&callsView==1?&callsSubTab:&callsTab;count=deviceprofile::n70&&callsView==1?3:deviceprofile::callsTabs;}
 else if(state.page==nav::Bluetooth&&!btSearch){value=&btTab;count=2;}
 else if(state.page==nav::Contacts&&!phoneApps.view&&!phoneApps.menu){value=&phoneApps.tab;count=2;}
 else if(state.page==nav::Messages){const int ids[]={1,2,4,5,6};int i=0;while(i<4&&ids[i]!=messageFolder)i++;messageFolder=ids[constrain(i+direction,0,4)];dirty=true;return true;}
 if(!value)return false;*value=constrain(*value+direction,0,count-1);state.selected=0;phoneApps.focus=phoneApps.top=0;dirty=true;return true;
}
touchui::Hit contactHit;touchui::HoldRepeat eraseRepeat;
touchui::RowViewport contactViewport;
uint32_t contactContext=0,scrollContext=0,injectedUntil=0;
int gestureAxis=0,contactCaret=0,contactX=0,webDragY=0;bool contactValid=false,tabMoved=false,repeatableErase=false,musicContactStayed=false;
bool rowAction(Action a){return a==Action::VideoRow||a==Action::FazRow||a==Action::WebRow||a==Action::Select||a==Action::MenuChoice||a==Action::SettingsFocus||a==Action::MessageFocus||a==Action::AppFocus||a==Action::XpRow||a==Action::XpMenu||a==Action::Task||a==Action::Folder;}
bool tabAction(Action a){return a==Action::Tab||a==Action::AppTab||a==Action::MessageTab||a==Action::SettingsTab;}
void prepareScrollFrame(){uint32_t context=interactionContext();if(scrollContext!=context){ui.cancelScroll();scrollContext=context;contactValid=false;}ui.beginFrame();}
void selectPointerTab(const touchui::Hit& h){
 if(h.action==Action::Tab){if(state.page==nav::Clock)clockTab=h.value;else if(state.page==nav::Calls){if(deviceprofile::n70&&callsView==1)callsSubTab=h.value;else callsTab=h.value;}else if(state.page==nav::Bluetooth){if(btTab!=h.value){btTab=h.value;}}else{const int ids[]={1,2,4,5,6};messageFolder=ids[h.value];}}
 else if(h.action==Action::AppTab){if(state.page==nav::Contacts){if(phoneApps.contacts.tab!=h.value)phoneApps.contacts.switchTab(h.value);}else if(phoneApps.tab!=h.value){phoneApps.tab=h.value;phoneApps.focus=phoneApps.top=0;}}
 else if(h.action==Action::MessageTab){if(messaging.folder!=h.value)messaging.openFolder(h.value);}
 else if(h.action==Action::SettingsTab){if(settingsController().page!=h.value)settingsController().enter(h.value);}
 else return;
 dirty=true;contactContext=interactionContext();scrollContext=contactContext;
}
void handleContact(const touchui::ContactEvent& event,uint32_t now){
 using E=touchui::ContactEvent;if(event.kind==E::None)return;
 if(isNativePage(state.page)&&!state.switcher&&!popup&&!notice.length()&&!newMessageNotice&&snakesApp.contact(event.kind==E::Begin,event.kind==E::Release,event.x,event.y)){dirty=true;return;}
 if(event.kind==E::Begin){
  contactHit=touchTargets.at(event.x,event.y);contactContext=interactionContext();scrollContext=contactContext;contactValid=true;
  gestureAxis=0;tabMoved=false;contactViewport={};
  if(contactHit.action==Action::PhotoPan)phoneApps.photoZoom.beginPan();
  if(contactHit.action==Action::VideoSeek){realPlayer.beginScrub(event.x,ui.width());dirty=true;}
  webDragY=event.y;if(contactHit.action==Action::WebView)webApp.beginTouch(event.x,event.y-webApp.viewportTop());contactCaret=keyboard.caret;contactX=event.x;musicContactStayed=contactHit.action==Action::MusicControl;
  if(keyboard.active&&contactHit.action==Action::Caret){keyboard.pointCaret(ui,event.x,event.y);dirty=true;}
  repeatableErase=(keyboard.active&&contactHit.action==Action::Type&&contactHit.value==touchui::Keyboard::Backspace)||(!keyboard.active&&state.page==nav::Dialer&&contactHit.action==Action::Key&&contactHit.value==11);
  if(rowAction(contactHit.action)||contactHit.action==Action::MessageTab){auto v=ui.viewportAt(event.x,event.y);if(v){contactViewport=*v;ui.scrollOwner=v->owner;ui.dragScroll.begin(v->horizontal?event.x:event.y,v->offset,v->maximum());}selectTouch(contactHit);}
  else if(contactHit.action==Action::HomeRow||contactHit.action==Action::HomeIcon)selectTouch(contactHit);
  if(keyboard.active){keyboard.physicalSelection=false;keyboard.pressed=contactHit.action==Action::Type?contactHit.value:-1;dirty=true;}
  if(contactHit.action==Action::MusicControl){phoneApps.musicPressed=contactHit.value;dirty=true;}
  eraseRepeat.begin(repeatableErase,now);return;
 }
 if(!contactValid||contactContext!=interactionContext()){if(phoneApps.galleryDragging){phoneApps.endGalleryDrag();dirty=true;}contactValid=false;eraseRepeat.cancel();ui.cancelScroll();return;}
 auto hit=touchTargets.at(event.x,event.y);
 if(event.kind==E::Release){
  if(contactHit.action==Action::VideoSeek){realPlayer.moveScrub(event.x,ui.width());realPlayer.endScrub();dirty=true;contactValid=false;eraseRepeat.cancel();return;}
  if(contactHit.action==Action::PhotoPan){if(!event.dragged){phoneApps.key(state,0);dirty=true;}contactValid=false;eraseRepeat.cancel();return;}
  if(contactHit.action==Action::WebView){webApp.moveTouch(event.x,event.y-webApp.viewportTop(),true);dirty=true;contactValid=false;eraseRepeat.cancel();return;}
  if(phoneApps.musicPressed>=0){phoneApps.musicPressed=-1;dirty=true;}
  if(keyboard.active){keyboard.pressed=-1;dirty=true;}
  if(contactViewport.owner){ui.dragScroll.release(now);dirty=true;}
  if(phoneApps.galleryDragging){phoneApps.endGalleryDrag();dirty=true;}
  else if(contactHit.action==Action::MusicControl&&musicContactStayed){phoneApps.musicControl(contactHit.value);dirty=true;}
  else if(!event.dragged&&!eraseRepeat.fired()&&sameHit(contactHit,hit))dispatchTouch(event.x,event.y);
  contactValid=false;eraseRepeat.cancel();return;
 }
 if(contactHit.action==Action::PhotoPan){if(event.dragged){phoneApps.photoZoom.pan(event.dx,event.dy);dirty=true;}return;}
 if(contactHit.action==Action::WebView){if(event.dragged){webApp.moveTouch(event.x,event.y-webApp.viewportTop(),false);webDragY=event.y;dirty=true;}return;}
 if(contactHit.action==Action::MusicSeek){phoneApps.playback.position=uint64_t(phoneApps.playback.duration)*constrain(event.x-15,0,209)/209;phoneApps.playback.last=now;dirty=true;return;}
 if(contactHit.action==Action::VideoSeek){realPlayer.moveScrub(event.x,ui.width());dirty=true;return;}
 if(contactHit.action==Action::MusicControl){if(event.x<contactHit.x-6||event.x>=contactHit.x+contactHit.w+6||event.y<contactHit.y-6||event.y>=contactHit.y+contactHit.h+6){musicContactStayed=false;phoneApps.musicPressed=-1;dirty=true;}return;}
 if(keyboard.active&&contactHit.action==Action::Caret){keyboard.pointCaret(ui,event.x,event.y);dirty=true;return;}
 if(keyboard.active&&contactHit.action==Action::Type&&contactHit.value==touchui::Keyboard::Space&&event.dragged){keyboard.caret=constrain(contactCaret+(event.x-contactX)/8,0,int(keyboard.target->length()));keyboard.pressed=-1;dirty=true;return;}
 if(!sameHit(contactHit,hit)||event.dragged){eraseRepeat.cancel();if(keyboard.active&&keyboard.pressed!=-1){keyboard.pressed=-1;dirty=true;}}
 if(eraseRepeat.poll(now)){if(keyboard.active)keyboardAction(touchui::Keyboard::Backspace);else interactionKey(11);dirty=true;}
 if(!event.dragged||keyboard.active||repeatableErase)return;
 if(!gestureAxis)gestureAxis=abs(event.dx)>abs(event.dy)?1:2;
 if(state.page==nav::Gallery&&phoneApps.view==1&&!phoneApps.menu&&gestureAxis==1){if(!phoneApps.galleryDragging)phoneApps.beginGalleryDrag();phoneApps.dragGallery(event.dx);dirty=true;return;}
 if(contactHit.action==Action::Key||contactHit.action==Action::Dial||contactHit.action==Action::Type)return;
 // Fixed tab strips and fixed lists select the actual item under the stylus.
 if(tabAction(contactHit.action)&&!contactViewport.owner){if(tabAction(hit.action))selectPointerTab(hit);return;}
 if(contactViewport.owner){
  if(gestureAxis==(contactViewport.horizontal?1:2))ui.dragScroll.move(contactViewport.horizontal?event.x:event.y);
  contactViewport.offset=ui.dragScroll.position;
  int index=ui.dragScroll.elastic()?-1:contactViewport.itemAt(event.x,event.y);
  if(index>=0){auto selected=contactHit;if(contactViewport.horizontal){selected.value=MessageTabs::folders[index];selectPointerTab(selected);}else{selected.value=index;selectTouch(selected);}}dirty=true;return;
 }
 // Home and small custom menus have no scrollable content; never translate
 // finger movement into synthetic Up/Down navigation.
 if(hit.action==contactHit.action||(state.page==nav::Home&&(hit.action==Action::HomeRow||hit.action==Action::HomeIcon)))selectTouch(hit);
}
touchui::Gesture injectedTouch;
void injectContact(bool contact,int x,int y){uint32_t now=millis();injectedUntil=now+500;handleContact(injectedTouch.sample(contact,x,y,now),now);}
bool mirrorPointerDown=false,mirrorPointerDragged=false;int mirrorPointerX=0,mirrorPointerY=0,mirrorOriginX=0,mirrorOriginY=0;
void injectMirrorTouch(bool down,int x,int y){
 uint32_t now=millis();injectedUntil=now+500;touchui::ContactEvent event;
 if(down){if(!mirrorPointerDown){mirrorOriginX=x;mirrorOriginY=y;mirrorPointerDragged=false;event.kind=touchui::ContactEvent::Begin;}else event.kind=touchui::ContactEvent::Track;mirrorPointerDown=true;mirrorPointerDragged|=abs(x-mirrorOriginX)>6||abs(y-mirrorOriginY)>6;}
 else{if(!mirrorPointerDown)return;mirrorPointerDown=false;event.kind=touchui::ContactEvent::Release;}
 mirrorPointerX=x;mirrorPointerY=y;event.x=x;event.y=y;event.dx=x-mirrorOriginX;event.dy=y-mirrorOriginY;event.dragged=mirrorPointerDragged;handleContact(event,now);
}
void pollInteraction(uint32_t now){
 if(ui.dragScroll.tick(now))dirty=true;
 if(mirrorPointerDown||int32_t(now-injectedUntil)<0)return;
 handleContact(touchPointer.poll(lcd,touch.calibration,now,ui.landscape),now);
}
