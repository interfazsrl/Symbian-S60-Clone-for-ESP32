#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

// Direct mode deliberately renders a bounded text/links/forms subset of HTML.
// No scripts execute. Page allocations live in PSRAM on the target.
namespace webdoc {
template<class T> struct Allocator {
 using value_type=T;Allocator()=default;template<class U>Allocator(const Allocator<U>&){}
 T* allocate(size_t n){
#ifdef ARDUINO
  return static_cast<T*>(heap_caps_malloc(n*sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
  return std::allocator<T>{}.allocate(n);
#endif
 }
 void deallocate(T* p,size_t n){
#ifdef ARDUINO
  heap_caps_free(p);
#else
  std::allocator<T>{}.deallocate(p,n);
#endif
 }
 template<class U>bool operator==(const Allocator<U>&)const{return true;}
 template<class U>bool operator!=(const Allocator<U>&)const{return false;}
};
using Text=std::basic_string<char,std::char_traits<char>,Allocator<char>>;
template<class T>using List=std::vector<T,Allocator<T>>;
inline Text lower(Text s){for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
inline Text trim(Text s){size_t a=s.find_first_not_of(" \r\n\t"),b=s.find_last_not_of(" \r\n\t");return a==Text::npos?Text():s.substr(a,b-a+1);}
inline bool valid(const Text& u){auto n=u.find("://");if(n==Text::npos||(u.substr(0,n)!="http"&&u.substr(0,n)!="https")||u.size()>2048)return false;auto end=u.find_first_of("/?#",n+3);Text host=u.substr(n+3,end==Text::npos?end:end-n-3);if(host.empty()||host.find('@')!=Text::npos)return false;for(unsigned char c:u)if(c<33||c==127||c=='\\')return false;return true;}
inline Text resolve(const Text& base,Text ref){
 ref=trim(ref);if(ref.empty())return base;
 if(ref.find(':')<ref.find_first_of("/?#"))return valid(ref)?ref:Text();
 auto scheme=base.find("://");if(scheme==Text::npos)return {};
 if(ref.substr(0,2)=="//"){ref=base.substr(0,scheme+1)+ref;return valid(ref)?ref:Text();}
 auto start=base.find('/',scheme+3);auto authEnd=base.find_first_of("/?#",scheme+3);Text origin=base.substr(0,authEnd);
 Text clean=base.substr(0,base.find('#'));
 if(ref[0]=='#')return clean+ref;
 if(ref[0]=='?')return clean.substr(0,clean.find('?'))+ref;
 Text path;if(ref[0]=='/')path=ref;else{clean=clean.substr(0,clean.find('?'));path=(start==Text::npos?Text("/"):clean.substr(start,clean.rfind('/')-start+1))+ref;}
 auto suffix=path.find_first_of("?#");Text tail=suffix==Text::npos?Text():path.substr(suffix);path=path.substr(0,suffix);
 List<Text> parts;size_t pos=0;while(pos<path.size()){size_t end=path.find('/',pos);Text p=path.substr(pos,end==Text::npos?end:end-pos);if(p==".."){if(!parts.empty())parts.pop_back();}else if(!p.empty()&&p!=".")parts.push_back(p);if(end==Text::npos)break;pos=end+1;}
 Text result=origin+"/";for(size_t i=0;i<parts.size();i++){if(i)result+='/';result+=parts[i];}if(path.size()>1&&path.back()=='/'&&result.back()!='/')result+='/';result+=tail;return valid(result)?result:Text();
}
inline Text encode(const Text& s){Text out;const char* hex="0123456789ABCDEF";for(unsigned char c:s){if(std::isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')out+=char(c);else if(c==' ')out+='+';else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}return out;}
inline Text entities(const Text& s){Text out;for(size_t i=0;i<s.size();i++){if(s[i]!='&'){out+=s[i];continue;}auto end=s.find(';',i+1);if(end==Text::npos||end-i>12){out+='&';continue;}Text e=s.substr(i+1,end-i-1);unsigned cp=0;if(e=="amp")cp='&';else if(e=="lt")cp='<';else if(e=="gt")cp='>';else if(e=="quot")cp='"';else if(e=="apos"||e=="#39")cp='\'';else if(e=="nbsp")cp=' ';else if(e.size()>1&&e[0]=='#')cp=std::strtoul(e.c_str()+(e[1]=='x'||e[1]=='X'?2:1),nullptr,e[1]=='x'||e[1]=='X'?16:10);if(!cp||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)){out+=s.substr(i,end-i+1);}else{if(cp<128)out+=char(cp);else if(cp<2048){out+=char(0xc0|(cp>>6));out+=char(0x80|(cp&63));}else if(cp<65536){out+=char(0xe0|(cp>>12));out+=char(0x80|((cp>>6)&63));out+=char(0x80|(cp&63));}else{out+=char(0xf0|(cp>>18));out+=char(0x80|((cp>>12)&63));out+=char(0x80|((cp>>6)&63));out+=char(0x80|(cp&63));}}i=end;}return out;}
inline Text attr(const Text& tag,const Text& wanted){size_t p=tag.find_first_of(" \t\r\n");if(p==Text::npos)return {};while(p<tag.size()){while(p<tag.size()&&std::isspace((unsigned char)tag[p]))p++;size_t a=p;while(p<tag.size()&&!std::isspace((unsigned char)tag[p])&&tag[p]!='='&&tag[p]!='>')p++;Text name=lower(tag.substr(a,p-a));while(p<tag.size()&&std::isspace((unsigned char)tag[p]))p++;Text value;if(p<tag.size()&&tag[p]=='='){p++;while(p<tag.size()&&std::isspace((unsigned char)tag[p]))p++;char q=p<tag.size()&&(tag[p]=='\''||tag[p]=='"')?tag[p++]:0;a=p;while(p<tag.size()&&(q?tag[p]!=q:!std::isspace((unsigned char)tag[p])&&tag[p]!='>'))p++;value=tag.substr(a,p-a);if(q&&p<tag.size())p++;}if(name==wanted)return entities(value);if(a==p&&p<tag.size())p++;}return {};}
struct Row{Text text,link;int field=-1,form=-1;bool heading=false;};
struct Field{Text name,value,type;int form=-1;};
struct Form{Text action,method;};
struct Document {
 List<Row> rows;List<Field> fields;List<Form> forms;Text title;bool truncated=false;
 void add(Text text,Text link={},int field=-1,int form=-1,bool heading=false){if(rows.size()>=1600){truncated=true;return;}rows.push_back({text,link,field,form,heading});}
 void wrapped(Text text,const Text& link={},bool heading=false){text=entities(text);Text line;for(size_t i=0;i<text.size();){unsigned char c=text[i];if(std::isspace(c)){if(!line.empty()&&line.back()!=' ')line+=' ';i++;}else{size_t n=c<128?1:c<224?2:c<240?3:4;if(i+n>text.size())n=1;line+=text.substr(i,n);i+=n;}if(line.size()>=32){size_t cut=line.rfind(' ');if(cut==Text::npos||cut<14)cut=line.size();add(trim(line.substr(0,cut)),link,-1,-1,heading);line=trim(line.substr(cut));}}if(!trim(line).empty())add(trim(line),link,-1,-1,heading);}
 void finishLimit(){if(truncated&&!rows.empty())rows.back()={"[Page limit reached]",{},-1,-1,false};}
 void parse(const char* input,size_t length,const Text& url){rows.clear();fields.clear();forms.clear();title.clear();truncated=false;Text html(input,std::min(length,size_t(262144)));Text link,skip;int form=-1;bool heading=false,inTitle=false;size_t p=0;
  while(p<html.size()&&!truncated){if(html[p]!='<'){size_t end=html.find('<',p);Text s=html.substr(p,end==Text::npos?end:end-p);if(skip.empty()){if(inTitle)title+=entities(s);else wrapped(s,link,heading);}if(end==Text::npos)break;p=end;continue;}
   if(html.compare(p,4,"<!--")==0){size_t e=html.find("-->",p+4);if(e==Text::npos)break;p=e+3;continue;}
   size_t end=p+1;char quote=0;for(;end<html.size();end++){char c=html[end];if(quote){if(c==quote)quote=0;}else if(c=='\''||c=='"')quote=c;else if(c=='>')break;}if(end>=html.size())break;
   Text tag=html.substr(p+1,end-p-1);p=end+1;bool closing=!tag.empty()&&tag[0]=='/';if(closing)tag.erase(0,1);Text name=lower(tag.substr(0,tag.find_first_of(" \t\r\n/")));
   if(!skip.empty()){if(closing&&name==skip)skip.clear();continue;}
   if(name=="script"||name=="style"||name=="svg"){if(!closing)skip=name;continue;}
   if(name=="title"){inTitle=!closing;continue;}if(inTitle)continue;
   if(name=="a"){link=closing?Text():resolve(url,attr(tag,"href"));continue;}
   if(name.size()==2&&name[0]=='h'&&name[1]>='1'&&name[1]<='6'){heading=!closing;continue;}
   if(name=="form"){if(closing)form=-1;else if(forms.size()<32){form=int(forms.size());Text action=attr(tag,"action");forms.push_back({resolve(url,action),lower(attr(tag,"method"))});}continue;}
   if(!closing&&name=="input"&&form>=0){Text type=lower(attr(tag,"type"));if(type.empty())type="text";if(type=="submit"){add(attr(tag,"value").empty()?"[Submit]":"["+attr(tag,"value")+"]",{},-1,form);continue;}if(fields.size()<64&&(type=="text"||type=="search"||type=="email"||type=="url"||type=="tel"||type=="password"||type=="hidden"||type=="number")){int i=int(fields.size());fields.push_back({attr(tag,"name"),attr(tag,"value"),type,form});if(type!="hidden")add("["+(attr(tag,"placeholder").empty()?fields.back().name:attr(tag,"placeholder"))+"]",{},i);}continue;}
   if(!closing&&name=="button"&&form>=0){add("[Submit]",{},-1,form);continue;}
   if(!closing&&name=="img"){Text alt=attr(tag,"alt");if(!alt.empty())wrapped("[Image: "+alt+"]",link);continue;}
   if(!closing&&(name=="br"||name=="hr"))add("");
  }
  finishLimit();if(rows.empty())add("No readable HTML text. Try Assisted mode.");
 }
 Text formData(int index)const{Text data;for(auto& f:fields)if(f.form==index&&!f.name.empty()){if(!data.empty())data+='&';data+=encode(f.name)+"="+encode(f.value);}return data;}
};
}
