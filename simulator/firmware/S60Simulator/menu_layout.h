#pragma once
#include <stdint.h>
#include <string.h>

// Stable node IDs preserve duplicate shortcuts and app identity. The saved
// graph stores presentation only; it never moves or removes application data.
class MenuLayout {
 public:
 static constexpr int Capacity=96,FolderBase=100,FolderLimit=116;
 struct Node {char name[48]{};int16_t icon=0,page=0,parent=0,order=0;uint8_t app=0,used=0;};
 struct Store {uint32_t magic=0x4d4e5531;uint16_t version=1,count=0;Node nodes[Capacity]{};} data;
 int add(const char* name,int icon,int page,bool app,int parent){
  if(data.count>=Capacity)return -1;int id=data.count++;auto& n=data.nodes[id];
  strncpy(n.name,name,sizeof(n.name)-1);n.icon=icon;n.page=page;n.app=app;n.parent=parent;n.used=1;n.order=id;return id;
 }
 bool folder(int page)const{if(page==1)return true;for(int i=0;i<data.count;i++)if(!data.nodes[i].app&&data.nodes[i].page==page)return true;return false;}
 bool descendant(int destination,int page)const{
  for(int depth=0;depth<Capacity;depth++){if(destination==page)return true;if(destination==1)return false;int next=-1;for(int i=0;i<data.count;i++)if(!data.nodes[i].app&&data.nodes[i].page==destination){next=data.nodes[i].parent;break;}if(next<0)return false;destination=next;}return true;
 }
 bool valid()const{
  if(data.magic!=0x4d4e5531||data.version!=1||data.count>Capacity)return false;
  for(int i=0;i<data.count;i++){auto& n=data.nodes[i];if(!n.used||!memchr(n.name,0,sizeof(n.name))||!n.name[0]||!folder(n.parent)||(!n.app&&descendant(n.parent,n.page)))return false;for(int j=0;j<i;j++)if(!n.app&&!data.nodes[j].app&&n.page==data.nodes[j].page)return false;}return true;
 }
 int list(int parent,int* ids)const{
  int count=0;for(int i=0;i<data.count;i++)if(data.nodes[i].parent==parent)ids[count++]=i;
  for(int i=1;i<count;i++){int id=ids[i],j=i;while(j&&data.nodes[ids[j-1]].order>data.nodes[id].order){ids[j]=ids[j-1];j--;}ids[j]=id;}return count;
 }
 bool move(int id,int parent,int position=Capacity){
  if(id<0||id>=data.count||!folder(parent))return false;auto& n=data.nodes[id];
  if(!n.app&&descendant(parent,n.page))return false;
  int ids[Capacity],count=list(parent,ids),ordered[Capacity],total=0;
  for(int i=0;i<count;i++)if(ids[i]!=id)ordered[total++]=ids[i];position=position<0?0:position>total?total:position;
  for(int i=total;i>position;i--)ordered[i]=ordered[i-1];ordered[position]=id;total++;n.parent=parent;
  for(int i=0;i<total;i++)data.nodes[ordered[i]].order=i;return true;
 }
 int create(const char* name,int parent,int icon){
  if(!name||!name[0]||strlen(name)>47||!folder(parent))return -1;
  for(int i=0;i<data.count;i++)if(data.nodes[i].parent==parent&&!strcmp(data.nodes[i].name,name))return -1;
  int page=FolderBase;while(page<FolderLimit&&folder(page))page++;if(page==FolderLimit)return -1;
  int id=add(name,icon,page,false,parent);if(id>=0)move(id,parent);return id;
 }
 const char* title(int page)const{for(int i=0;i<data.count;i++)if(!data.nodes[i].app&&data.nodes[i].page==page)return data.nodes[i].name;return "Menu";}
 bool uniqueApp(int page){bool found=false,changed=false;for(int i=0;i<data.count;){if(data.nodes[i].app&&data.nodes[i].page==page){if(found){for(int j=i;j<data.count-1;j++)data.nodes[j]=data.nodes[j+1];data.nodes[--data.count]=Node{};changed=true;continue;}found=true;}i++;}return changed;}
};
