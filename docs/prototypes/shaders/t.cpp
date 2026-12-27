#include "slang.h"
#include "slang-com-ptr.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <sstream>
using Slang::ComPtr; using C=std::chrono::steady_clock;
static double ms(C::time_point a){return std::chrono::duration<double,std::milli>(C::now()-a).count();}
int main(){ auto a=C::now(); ComPtr<slang::IGlobalSession> g; if(SLANG_FAILED(slang::createGlobalSession(g.writeRef()))) return 1; printf("version %s, createGlobalSession %.1f ms\n",g->getBuildTagString(),ms(a));
 std::stringstream ss; ss<<std::ifstream("sprite.hlsl").rdbuf(); std::string src=ss.str();
 for(int opt=0;opt<2;opt++){ std::vector<double> t; size_t bytes=0;
  for(int k=0;k<21;k++){ std::string s=src+"\n// edit "+std::to_string(k); auto b=C::now();
   slang::TargetDesc td{}; td.format=SLANG_SPIRV; td.profile=g->findProfile("spirv_1_5"); slang::CompilerOptionEntry e[2]; e[0].name=slang::CompilerOptionName::Optimization; e[0].value.kind=slang::CompilerOptionValueKind::Int; e[0].value.intValue0=opt?SLANG_OPTIMIZATION_LEVEL_DEFAULT:SLANG_OPTIMIZATION_LEVEL_NONE; e[1].name=slang::CompilerOptionName::EmitSpirvDirectly; e[1].value.kind=slang::CompilerOptionValueKind::Int; e[1].value.intValue0=1; td.compilerOptionEntries=e; td.compilerOptionEntryCount=2;
   slang::SessionDesc sd{}; sd.targets=&td; sd.targetCount=1; ComPtr<slang::ISession> S; g->createSession(sd,S.writeRef()); ComPtr<slang::IBlob> d;
   slang::IModule*m=S->loadModuleFromSourceString("sprite","sprite.slang",s.c_str(),d.writeRef()); if(!m){ if(d)puts((const char*)d->getBufferPointer()); return 1; }
   ComPtr<slang::IEntryPoint> v,p; m->findEntryPointByName("vsMain",v.writeRef()); m->findEntryPointByName("psMain",p.writeRef());
   slang::IComponentType*c[]={m,v,p}; ComPtr<slang::IComponentType> pr,l; S->createCompositeComponentType(c,3,pr.writeRef(),d.writeRef()); pr->link(l.writeRef(),d.writeRef()); ComPtr<slang::IBlob> k0,k1;
   if(SLANG_FAILED(l->getEntryPointCode(0,0,k0.writeRef(),d.writeRef()))||SLANG_FAILED(l->getEntryPointCode(1,0,k1.writeRef(),d.writeRef()))){ if(d)puts((const char*)d->getBufferPointer()); return 1; }
   bytes=k0->getBufferSize()+k1->getBufferSize(); t.push_back(ms(b)); }
  std::sort(t.begin(),t.end()); printf("slang in-process VS+PS -> SPIR-V, opt=%s: median %.1f ms (min %.1f max %.1f), %zu bytes\n",opt?"default":"none",t[10],t[0],t[20],bytes); } }
