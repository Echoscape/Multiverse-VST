#include <cstdio>
#include "Engine.h"
using namespace mv;
int main(){ Library lib; lib.loadBuiltins();
 const char* models[]={"Pass-through","Drive","Amp","Cabinet","Compressor","Limiter","Gate","Swell","EQ","Wah/Filter","Step filter","Comb/Resonator","Exciter","Chorus","Flanger","Phaser","Tremolo","Pitch","Ring mod","Delay","Reverb","Lo-fi","Synth","Glitch","Organ"};
 const char* cats[]={"DYN","FLT","DRV","AMP","CAB","MOD","SFX","DLY","REV","PDL","EQ"};
 const char* cn[]={"Dynamics","Filter","Drive","Amp","Cabinet","Modulation","SFX","Delay","Reverb","Pedal","EQ"};
 std::printf("# Multiverse effect library\n\n%d effects read from the supplied Zoom .ZDL/.ZD2 files. Each one keeps its Zoom name and knobs and is voiced by a Multiverse model.\n\n",(int)lib.effects.size()-1);
 for(int c=0;c<11;++c){ int n=0; for(auto&e:lib.effects) if(e.cat==cats[c]) ++n; std::printf("## %s (%d)\n\n| Effect | Model | Knobs | From |\n|---|---|---|---|\n",cn[c],n);
  for(auto&e:lib.effects){ if(e.cat!=cats[c]) continue; std::string k; for(auto&p:e.params){ if(!k.empty()) k+=", "; k+=p.name; }
   std::printf("| %s%s | %s | %s | %s |\n",e.name.c_str(),e.bass?" (bass)":"",models[(int)e.model],k.c_str(),e.origin.c_str()); }
  std::printf("\n"); }
}
