#include "ota.h"
#include "Update.h"
#include <stdio.h>
#include <vector>
UpdC Update;
int main(int c,char**v){
  auto leer=[](const char*f){ std::vector<uint8_t> d; FILE*x=fopen(f,"rb"); int ch; while((ch=fgetc(x))!=EOF) d.push_back(ch); fclose(x); return d; };
  auto raw=leer(v[1]), z=leer(v[2]);
  for(int modo=0;modo<3;modo++){
    bool ok = modo==0 ? iniciarActualizacionOTA(raw.size()) : iniciarActualizacionOTAZ(raw.size(), z.size());
    auto& src = modo==0 ? raw : z;
    size_t lim = modo==2 ? src.size()/2 : src.size();
    for(size_t o=0;o<lim;o+=509){ size_t n=std::min((size_t)509,lim-o); if(!escribirBloqueOTA(src.data()+o,n)){ printf("fallo escribir\n"); break; } }
    bool fin = finalizarActualizacionOTA();
    printf("modo %d: iniciar=%d fin=%d igual=%d prog=%d\n", modo, ok, fin, Update.d==raw, obtenerProgresoOTA());
  }
}
