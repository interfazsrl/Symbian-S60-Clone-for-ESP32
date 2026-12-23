#pragma once
#include <SD_MMC.h>
#include <time.h>

// Notes are separate UTF-8 files. Only the visible titles are held in RAM;
// the number of notes is limited by the card, not by a firmware array.
class NotesApp {
 public:
 int count=0,focus=0,top=0,menu=0,choice=0,menuTop=0;
 bool card=false,editing=false,question=false,exitRequested=false;
 String body,path,info;
 const char* labels[4]={"New note","Open","Delete","Exit"};
 struct Row {String path,title,stamp;} cache[9];int cachedFirst=-1,cachedCount=0;
 static String directory(){return "/Interfaz/Notes";}
 String entryPath(File& f){String n=f.name();int i=n.lastIndexOf('/');if(i>=0)n=n.substring(i+1);return directory()+"/"+n;}
 void refresh(bool followSaved=false){count=0;File d=SD_MMC.open(directory());if(d)for(File f=d.openNextFile();f;f=d.openNextFile()){if(!f.isDirectory()&&String(f.name()).endsWith(".txt")){if(followSaved&&entryPath(f)==path)focus=count;count++;}f.close();}d.close();focus=constrain(focus,0,max(0,count-1));cachedFirst=-1;}
 String at(int index){File d=SD_MMC.open(directory());String p;int i=0;if(d)for(File f=d.openNextFile();f;f=d.openNextFile()){if(!f.isDirectory()&&String(f.name()).endsWith(".txt")&&i++==index){p=entryPath(f);f.close();break;}f.close();}d.close();return p;}
 void begin(bool mounted){card=mounted;exitRequested=false;menu=0;info="";if(!card){count=0;info="Insert a microSD card";return;}SD_MMC.mkdir("/Interfaz");SD_MMC.mkdir(directory());
  // An interrupted replace retains the previous committed file.
  File d=SD_MMC.open(directory());if(d)for(File f=d.openNextFile();f;f=d.openNextFile()){String p=entryPath(f);f.close();if(p.endsWith(".bak")){String target=p.substring(0,p.length()-4);if(!SD_MMC.exists(target))SD_MMC.rename(p,target);else SD_MMC.remove(p);}}d.close();refresh();
 }
 bool save(){if(!card){info="Insert a microSD card";return false;}if(!path.length()){do{path=directory()+"/note-"+String(esp_random(),HEX)+".txt";}while(SD_MMC.exists(path));}
  String temp=path+".tmp",backup=path+".bak";File f=SD_MMC.open(temp,FILE_WRITE);bool ok=f&&f.print(body)==body.length();if(f){f.flush();f.close();}File check=SD_MMC.open(temp);ok=ok&&check&&check.size()==body.length()&&check.readString()==body;check.close();if(!ok){info="Could not save note";return false;}
  if(SD_MMC.exists(backup)&&!SD_MMC.remove(backup)){info="Could not replace note backup";return false;}bool existed=SD_MMC.exists(path);if(existed&&!SD_MMC.rename(path,backup)){info="Could not replace note";return false;}
  if(!SD_MMC.rename(temp,path)){if(existed)SD_MMC.rename(backup,path);info="Could not commit note";return false;}if(existed)SD_MMC.remove(backup);refresh(true);return true;
 }
 bool migrate(const String& legacy){if(!legacy.length())return true;path=directory()+"/imported-note.txt";if(SD_MMC.exists(path))return true;body=legacy;return save();}
 void create(){path="";body="";editing=true;}
 void open(){if(!count){create();return;}path=at(focus);File f=SD_MMC.open(path);if(!f){info="Could not open note";return;}if(f.size()>8192){f.close();info="Note exceeds editor limit (8192 bytes)";return;}body=f.readString();f.close();editing=true;}
 void finish(bool accept){editing=false;if(accept&&!save())editing=true;}
 int menuCount()const{return deviceprofile::n70?(count?8:3):4;}
 const char* const* menuLabels()const{static const char* full[]={"Open","Send","New note","Delete","Mark/Unmark","Add to 'Go to'","Help","Exit"};static const char* empty[]={"New note","Help","Exit"};return deviceprofile::n70?(count?full:empty):labels;}
 void action(){int pick=choice;menu=0;if(deviceprofile::n70){if(!count)pick=choice==0?0:choice==2?3:-1;else pick=choice==0?1:choice==2?0:choice==3?2:choice==7?3:-1;if(pick<0){info="not implemented";return;}}if(pick==0)create();else if(pick==1)open();else if(pick==2&&count)question=true;else if(pick==3)exitRequested=true;}
 void key(int k){if(info.length()){if(k==0||k==1||k==6)info="";return;}if(question){if(k==0||k==6){String p=at(focus);bool ok=p.length();if(ok&&SD_MMC.exists(p+".bak"))ok=SD_MMC.remove(p+".bak");if(ok&&SD_MMC.exists(p+".tmp"))ok=SD_MMC.remove(p+".tmp");if(!ok||!SD_MMC.remove(p))info="Could not delete note";refresh();question=false;}else if(k==1)question=false;return;}if(menu){if(k==2||k==3)choice=(choice+(k==2?menuCount()-1:1))%menuCount();else if(k==0||k==6)action();else if(k==1)menu=0;return;}if(k==0){menu=1;choice=menuTop=0;}else if(k==1)exitRequested=true;else if(k==6)open();else if(k==11&&count)question=true;else if(count&&(k==2||k==3))focus=(focus+(k==2?count-1:1))%count;}
 void loadTitles(int first){if(first==cachedFirst)return;cachedFirst=first;cachedCount=0;File d=SD_MMC.open(directory());int index=0;if(d)for(File f=d.openNextFile();f;f=d.openNextFile()){if(!f.isDirectory()&&String(f.name()).endsWith(".txt")){if(index++>=first){auto& r=cache[cachedCount++];r.path=entryPath(f);r.title="";time_t written=f.getLastWrite(),now=time(nullptr);tm stamp{},today{};localtime_r(&written,&stamp);localtime_r(&now,&today);char when[20]{};strftime(when,sizeof(when),stamp.tm_year==today.tm_year&&stamp.tm_yday==today.tm_yday?"%I:%M%p":"%d/%m",&stamp);r.stamp=when;r.stamp.toLowerCase();if(r.stamp.startsWith("0"))r.stamp.remove(0,1);while(f.available()&&r.title.length()<80){char c=f.read();if(c=='\n'||c=='\r')break;r.title+=c;}if(!r.title.length())r.title="(empty note)";}}f.close();if(cachedCount==9)break;}d.close();}
 void draw(Renderer& u){
  const bool native=deviceprofile::n70;u.chrome("Notes",art::notes,"Options",native?"Exit":"Back");
  if(native&&count){u.rect(68,68,1,215,Renderer::rgb(4,60,104));u.rect(68,282,171,1,Renderer::rgb(4,60,104));}
  auto layout=u.rows(top,focus,count,deviceprofile::notesVisible,0,deviceprofile::notesListTop,232,deviceprofile::notesRowHeight);loadTitles(layout.first);
  for(int i=layout.first;i<layout.end;i++){int y=layout.y(i),j=i-cachedFirst;if(i==focus)u.selection(0,y,232,deviceprofile::notesRowHeight-1);if(j<0||j>=cachedCount)continue;
   if(native){u.text(cache[j].stamp,9,y+7,11,0xffff,61);u.text(cache[j].title,75,y+5,16,0xffff,154);}
   else{u.iconScaled(art::notes,5,y+3,22);u.text(cache[j].title,34,y+4,16,0xffff,194);}
  }u.endRows();u.scrollbar(234,deviceprofile::notesListTop,deviceprofile::notesVisible*deviceprofile::notesRowHeight,count,deviceprofile::notesVisible,top);
  if(!count)u.centered(native?"(no data)":"(no notes)",120,native?119:136);
  if(menu){u.dimForDialog();u.nativeMenu(menuLabels(),menuCount(),choice,menuTop);u.restore(0,297,240,23);u.softkeyText("Select",0);u.softkeyText("Cancel",185);}if(question)u.note("Delete note?",true);if(info.length())u.note(info);
 }
};
