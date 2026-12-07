#include "SongAnalyzer.h"
#include "FillEngine.h"
#include <cstdio>
#include <cstring>
#include <fstream>
using namespace dl;
struct Wav { double sr=0; int ch=0; std::vector<float> d; int64_t n=0; };
static bool readWav(const char* path, Wav& w){
  std::ifstream f(path,std::ios::binary); if(!f) return false;
  char id[4]; uint32_t sz; f.read(id,4); f.read((char*)&sz,4); char wave[4]; f.read(wave,4);
  int fmt=0,bits=0; w.ch=0; uint32_t sr=0;
  while(f.read(id,4)){ f.read((char*)&sz,4);
    if(!memcmp(id,"fmt ",4)){ uint16_t a,c,ba,bp; uint32_t s,br; f.read((char*)&a,2);f.read((char*)&c,2);f.read((char*)&s,4);f.read((char*)&br,4);f.read((char*)&ba,2);f.read((char*)&bp,2); fmt=a;w.ch=c;sr=s;bits=bp; f.seekg(sz-16,std::ios::cur);}
    else if(!memcmp(id,"data",4)){ int bytes=bits/8; int64_t frames=sz/(bytes*w.ch); w.n=frames; w.sr=sr; w.d.resize((size_t)(frames*w.ch));
       std::vector<char> raw((size_t)sz); f.read(raw.data(),sz);
       for(int64_t i=0;i<frames*w.ch;++i){ if(fmt==3||bits==32) { float v; memcpy(&v,&raw[(size_t)i*4],4); w.d[(size_t)i]=v;} else { int16_t v; memcpy(&v,&raw[(size_t)i*2],2); w.d[(size_t)i]=v/32768.f; } }
       return true; }
    else f.seekg(sz+(sz&1),std::ios::cur);
  } return false; }
static void printPat(const Pattern& p){ const char* nm[]={"KICK ","SNARE","CLAP ","HAT  ","OPEN ","TOM  ","CYMB ","PERC "};
  for(int part=0;part<kParts;++part){ bool any=false; for(int s=0;s<kSteps;++s) any|=p.vel[part][s]>0; if(!any) continue; printf("   %s ",nm[part]); for(int s=0;s<kSteps;++s){ if(s%16==0&&s) printf("| "); printf("%c", p.vel[part][s]? (p.vel[part][s]>90?'X':(p.vel[part][s]>60?'x':'.')) : '-'); } printf("\n"); } }
int main(int argc,char**argv){
  Wav w; if(!readWav(argv[1],w)){ printf("no se pudo leer\n"); return 1; }
  SongSource src; src.sampleRate=w.sr; src.length=w.n;
  src.read=[&](int64_t pos,int n,float* m,float* s){ for(int i=0;i<n;++i){ float l=w.d[(size_t)((pos+i)*w.ch)], r=w.ch>1? w.d[(size_t)((pos+i)*w.ch+1)]:l; m[i]=0.5f*(l+r); if(s) s[i]=0.5f*(l-r);} return true; };
  AnalysisControl ctl; auto R=analyzeSong(src,&ctl);
  printf("%s ok=%d err=%s bpm=%.2f evidencia=%.2f (distinto=%.2f) eventos=%d ventanas=%d remates=%d swing=%.2f humanMs=%.1f dens=%.3f\n",argv[1],R.ok,R.error.c_str(),R.bpm,R.drumEvidence,R.classDistinct,R.eventsTotal,R.windows,R.fillsDetected,R.swing,R.humanMs,R.density);
  if(R.ok){ const char* nm[]={"KICK","SNARE","CLAP","HAT","OPEN","TOM","CYMB","PERC"};
    printf("  reverb=%.2f delay=%.2f busComp=%.2f width=%.2f loud=%.1fdB\n",R.reverb,R.delay,R.busComp,R.width,R.loudDb);
    for(int p=0;p<kParts;++p){ auto&t=R.part[p]; if(t.hits<3) continue; printf("  %-5s hits=%4.0f atk=%4.1fms dec=%5.0fms EQ(%+.1f %+.1f %+.1f) comp=%.2f sat=%.2f pitch=%4.0fHz noise=%.2f bright=%.2f lvl=%.1f\n",nm[p],t.hits,t.attackMs,t.decayMs,t.lowDb,t.midDb,t.highDb,t.comp,t.sat,t.pitchHz,t.noiseMix,t.brightness,t.levelDb); }
    if(argc>2){ printf("  GROOVE:\n"); printPat(R.groove); for(int k=0;k<R.nFills;++k){ printf("  REMATE %d (desde paso %d):\n",k,R.fillStart[k]); printPat(R.fills[k]); } } }
  return 0; }
