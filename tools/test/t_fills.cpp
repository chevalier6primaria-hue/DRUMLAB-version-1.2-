#include "FillEngine.h"
#include <cstdio>
using namespace dl;
static void show(const FillOption& o){ const char* nm[]={"KICK ","SNARE","CLAP ","HAT  ","OPEN ","TOM  ","CYMB ","PERC "};
  printf("  opcion %s (zona desde paso %d, %d pasos)  dens=%.2f tom=%.2f cresc=%.2f synco=%.2f roll=%.2f crash=%.0f\n",o.name,o.start,o.len,o.traits.v[0],o.traits.v[1],o.traits.v[2],o.traits.v[3],o.traits.v[4],o.traits.v[5]);
  for(int p=0;p<kParts;++p){ bool a=false; for(int s=0;s<kSteps;++s) a|=o.pat.vel[p][s]>0; if(!a) continue; printf("    %s ",nm[p]);
    for(int s=0;s<kSteps;++s){ if(s==16) printf("| "); int v=o.pat.vel[p][s]; printf("%c", v==0?'-':(v>100?'X':(v>70?'x':(v>45?'o':'.')))); } printf("\n"); } }
int main(){
  Pattern base; for(int s:{0,8,10,16,24,26}) base.vel[Kick][s]=110; for(int s:{4,12,20,28}) base.vel[Snare][s]=105; for(int s=0;s<32;s+=2) base.vel[HiHat][s]=70;
  bool present[kParts]; for(auto&b:present) b=true;
  FillTaste taste;
  struct C{int g; double bpm; const char* n;} cases[]={{1,100,"INDIE ROCK 100 BPM"},{0,160,"TRAP 160 BPM"}};
  for(auto&c:cases){ printf("== %s ==\n",c.n); FillOption o[3]; generateFills(base,c.g,c.bpm,present,taste,0,7,o); for(int i=0;i<3;++i) show(o[i]); }
  // sin toms ni cymbal
  bool p2[kParts]={true,true,false,true,false,false,false,false};
  { FillOption o[3]; generateFills(base,2,120,p2,taste,8,3,o); printf("== sin toms (POP 120) ==\n"); show(o[1]); }
  // aprendizaje: te gusta el remate C (cargado) 4 veces -> la densidad deberia subir
  FillOption o[3]; generateFills(base,1,100,present,taste,8,7,o);
  float d0=effectiveTraits(1,taste).v[0];
  for(int k=0;k<4;++k) learnFill(taste,1,o[2].traits,true);
  float d1=effectiveTraits(1,taste).v[0];
  FillTaste t2; for(int k=0;k<4;++k) learnFill(t2,1,o[2].traits,false);
  printf("== aprendizaje == densidad base %.2f -> tras 4 LIKE del remate cargado %.2f ; tras 4 NOPE del cargado %.2f\n",d0,d1,effectiveTraits(1,t2).v[0]);
  auto b=taste.toBytes(); FillTaste t3; bool okp=t3.fromBytes(b.data(),b.size()); printf("persistencia: %s votos=%d\n", okp?"ok":"FALLA", t3.votes);
  Pattern h=base; humanizePattern(h,0.6f,100,1); int mn=999,mx=-999,vmin=999,vmax=0; for(int p=0;p<kParts;++p)for(int s=0;s<kSteps;++s) if(h.vel[p][s]){ mn=std::min<int>(mn,h.micro[p][s]); mx=std::max<int>(mx,h.micro[p][s]); vmin=std::min<int>(vmin,h.vel[p][s]); vmax=std::max<int>(vmax,h.vel[p][s]); }
  printf("humanizar 60%% a 100 BPM: micro %d..%d (1/24 de paso = %.1f ms) velocidad %d..%d\n",mn,mx,60000.0/100/4/24,vmin,vmax);
}
