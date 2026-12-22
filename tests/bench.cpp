#include <chrono>
#include <cstdio>
#include "Engine.h"
using namespace mv;
int main(){ Engine e; e.prepare(48000,256);
 const char* heavy[]={"REV:ShimmerRv","REV:Hall","DLY:AnalogDly","MOD:PitchSHFT","DLY:PitchDly","AMP:MS"};
 for(int s=0;s<6;++s) e.setSlotEffect(s,e.library.find(heavy[s]));
 std::vector<float> l(256,0.1f),r(256,0.1f); int blocks=48000*10/256;
 auto t0=std::chrono::steady_clock::now(); for(int b=0;b<blocks;++b){ for(int i=0;i<256;++i){l[i]=r[i]=0.1f*std::sin(i*0.05f);} e.process(l.data(),r.data(),256);} 
 double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
 std::printf("6 heavy slots: %.2f%% of one x86 core (10 s audio in %.3f s)\n",sec/10*100,sec);}
