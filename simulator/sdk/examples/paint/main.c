#include "faz_api.h"
static const FazHost* host;
static int x=120,y=160,quit;
static int begin(void* c){(void)c;quit=0;
 void* f=host->open(host->context,1,"position.dat",0);if(f){int p[2];if(host->read(f,p,sizeof(p))==sizeof(p)){x=p[0];y=p[1];}host->close_file(f);}return 1;}
static int tick(void* c,uint32_t now,int fg,uint16_t held){(void)c;(void)now;(void)held;return fg;}
static void key(void* c,int k,int repeat){(void)c;(void)repeat;if(k==1)quit=1;if(k==4)x-=4;if(k==5)x+=4;if(k==2)y-=4;if(k==3)y+=4;}
static void tap(void* c,int px,int py){(void)c;x=px;y=py;}
static int draw(void* c,uint16_t** frame){(void)c;uint16_t* p=*frame;for(int i=0;i<240*320;i++)p[i]=0x0821;
 for(int dy=-5;dy<=5;dy++)for(int dx=-5;dx<=5;dx++)if(x+dx>=0&&x+dx<240&&y+dy>=0&&y+dy<320)p[(y+dy)*240+x+dx]=0x07e0;
 host->text(p,"FAZ native app",14,24,18,0xffff,210);host->text(p,"Keys / touch move the dot",14,54,11,0xffff,220);return 1;}
static int exit_requested(void* c){(void)c;return quit;}
static void destroy(void* c){(void)c;
 host->mkdir(host->context,"");void* f=host->open(host->context,1,"position.dat",1);
 if(f){int p[]={x,y};host->write(f,p,sizeof(p));host->flush(f);host->close_file(f);}
 host->mkdir(host->context,"cache");f=host->open(host->context,1,"cache/last.txt",1);if(f){host->write(f,"Native paint",12);host->close_file(f);}
 host->log("FAZ_PAINT destroyed");}
extern "C" __attribute__((visibility("default"))) int app_main(int argc,char** argv){
 if(argc!=1||!argv)return -1;FazLaunch* l=(FazLaunch*)argv[0];
 if(l->magic!=FAZ_LAUNCH_MAGIC||l->size<sizeof(*l)||l->host->abi!=FAZ_ABI_VERSION)return -2;
 host=l->host;FazApp a={FAZ_ABI_VERSION,sizeof(FazApp),0,begin,tick,key,tap,0,draw,exit_requested,0,destroy};*l->app=a;
 host->log("FAZ_PAINT entry from SD");return 0;
}
