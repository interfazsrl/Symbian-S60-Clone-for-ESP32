#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Local SMS/MMS drafts and queue. No transport is invoked by this store.
struct MessageRecord {
 uint32_t magic=0x4d534731,revision=0,timestamp=0;
 uint8_t folder=0,type=0,reserved[2]{};
 char recipient[96]{},subject[96]{},body[1025]{};
 uint8_t padding[3]{};
 uint32_t checksum=0;
 uint32_t hash()const{uint32_t h=2166136261u;auto* p=reinterpret_cast<const uint8_t*>(this);for(size_t i=0;i<offsetof(MessageRecord,checksum);i++)h=(h^p[i])*16777619u;return h;}
 bool valid()const{return magic==0x4d534731&&revision&&type<=4&&(folder==0||folder==1||folder==2||folder==4||folder==5||folder==6)&&recipient[95]==0&&subject[95]==0&&body[1024]==0&&checksum==hash();}
 bool bluetooth()const{return type==4;}
 bool unread()const{return folder==1&&bluetooth()&&reserved[0]==1;}
};

class MessageStore {
public:
 static constexpr int Capacity=32;
 MessageRecord records[Capacity]{};uint8_t slots[Capacity]{};
 int list(int folder,int* ids)const{int n=0;for(int i=0;i<Capacity;i++)if(records[i].revision&&records[i].folder==folder)ids[n++]=i;if(folder==1)for(int i=0;i<n;i++)for(int j=i+1;j<n;j++)if(records[ids[j]].timestamp>records[ids[i]].timestamp||(records[ids[j]].timestamp==records[ids[i]].timestamp&&ids[j]>ids[i])){int t=ids[i];ids[i]=ids[j];ids[j]=t;}return n;}
 int freeSlot()const{for(int i=0;i<Capacity;i++)if(!records[i].folder)return i;return -1;}
 int unreadCount()const{int n=0;for(const auto& r:records)if(r.revision&&r.unread())n++;return n;}
};
