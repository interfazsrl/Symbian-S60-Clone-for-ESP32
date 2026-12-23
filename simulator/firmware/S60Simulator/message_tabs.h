#pragma once
namespace MessageTabs {
constexpr int count=6;
constexpr int folders[count]={1,2,4,5,6,7};
inline int index(int folder){for(int i=0;i<count;i++)if(folders[i]==folder)return i;return 0;}
inline int first(int folder){int i=index(folder);return i>3?i-3:0;}
inline int move(int folder,int delta){int i=index(folder)+delta;if(i<0)i=0;if(i>=count)i=count-1;return folders[i];}
}
