#include "panel.h"
#include <stdio.h>
#include <vector>
#include <string>
unsigned long fakeMs=0;
static std::vector<uint8_t> P;
static void u8(int v){P.push_back(v);} static void u16(int v){u8(v&255);u8(v>>8);} static void u32(uint32_t v){u16(v&65535);u16(v>>16);}
static void clip(int tipo,int an,uint32_t dur,int vel,int bri,int pal,int mus,int r,int g,int b,int tr,int trMs){u8(tipo);u8(an);u32(dur);u8(vel);u8(bri);u8(pal);u8(mus);u8(r);u8(g);u8(b);u8(tr);u16(trMs);u8(0);}
static void texto(uint32_t ini,uint32_t dur,int col,int r,int g,int b,int modo,int pos,int vel,int fade,const char*t){u32(ini);u32(dur);u8(col);u8(r);u8(g);u8(b);u8(modo);u8(pos);u8(vel);u16(fade);u8(0);u8(strlen(t));for(const char*p=t;*p;p++)u8(*p);}
static void subir(uint32_t ir,int pausa){ for(size_t o=0;o<P.size();o+=200){ std::vector<uint8_t> d={'J',(uint8_t)(o&255),(uint8_t)(o>>8)}; for(size_t i=o;i<P.size()&&i<o+200;i++)d.push_back(P[i]); panelDibujo(d.data(),d.size()); }
  uint8_t k[8]={'K',(uint8_t)(P.size()&255),(uint8_t)(P.size()>>8),(uint8_t)(ir&255),(uint8_t)(ir>>8),(uint8_t)(ir>>16),(uint8_t)(ir>>24),(uint8_t)pausa}; panelDibujo(k,8); }
FILE* sheet;
static void frame(){ uint8_t r,g,b; for(int y=0;y<20;y++)for(int x=0;x<15;x++){panelPixel(x,y,r,g,b); fputc(r,sheet);fputc(g,sheet);fputc(b,sheet);} }
int main(int argc,char**argv){
  panelCargarRecords(); float bands[15]; for(int i=0;i<15;i++)bands[i]=.5f; panelHora(1798070000);
  P.clear(); u8('P');u8(1);u8(1);
  int nc=0; size_t posN=P.size(); u8(0); u8(0);
  // 12 transiciones distintas, 1.5 s cada bloque, transición de 800 ms
  int anims[12]={4,0,9,1,6,29,13,11,2,7,28,5};
  for(int t=0;t<12;t++){ clip(t==3?4:0, anims[t], 1500, 10+t, 100, t%9, 0, 255,0,120, t, 800); nc++; }
  clip(1,0,1000,10,100,0,0,0,0,0,1,300); nc++; clip(2,0,1000,10,80,0,0,0,0,0,6,300); nc++; clip(5,0,500,10,100,0,0,0,0,0,0,0); nc++;
  P[posN]=nc;
  int nt=0; P[posN+1]=0;
  texto(500,4000,0,0,0,0,0,1,10,400,"BARILOCHE 2026"); nt++;
  texto(5000,3000,3,255,255,0,3,0,10,300,"HOLA"); nt++;
  texto(9000,4000,4,0,0,0,1,1,15,0,"PROMO"); nt++;
  texto(13000,4000,1,0,0,0,2,1,10,500,"EGRESADOS"); nt++;
  texto(17000,3000,2,0,0,0,3,1,10,0,"TE AMO"); nt++;
  P[posN+1]=nt;
  printf("bytes=%zu\n",P.size());
  escena.tipo=ESC_PROYECTO; panelArrancar(); subir(0,0);
  sheet=fopen("pj.rgb","wb"); int nf=0;
  uint32_t tot=12*1500+2500;
  for(uint32_t ms=0; ms<tot+3000; ms+=16){ fakeMs+=16; panelTick(fakeMs,(ms%480)<16,true,bands,1,0,229,255);
    if(ms%200==0 && ms<tot){ frame(); nf++; } }
  fclose(sheet);
  // seek, pausa, recarga con loop=0, proyecto vacío/roto
  panelProyectoIr(7000); panelProyectoPausa(true); for(int i=0;i<50;i++){fakeMs+=16;panelTick(fakeMs,false,true,bands,1,0,0,0);} 
  printf("pausa t=%u\n",panelProyectoTiempo());
  panelProyectoPausa(false); for(int i=0;i<50;i++){fakeMs+=16;panelTick(fakeMs,false,true,bands,1,0,0,0);} printf("sigue t=%u\n",panelProyectoTiempo());
  P[2]=0; subir(19000,0); for(int i=0;i<500;i++){fakeMs+=16;panelTick(fakeMs,false,true,bands,1,0,0,0);} printf("sin loop t=%u\n",panelProyectoTiempo());
  uint8_t malo[]={'J',0,0,'P',1,0,99,0}; panelDibujo(malo,sizeof malo); uint8_t km[]={'K',5,0}; panelDibujo(km,3);
  for(int i=0;i<100;i++){fakeMs+=16;panelTick(fakeMs,false,true,bands,1,0,0,0);}
  // random fuzz
  for(int f=0;f<300;f++){ std::vector<uint8_t> d={'J',0,0}; int n=rand()%300; for(int i=0;i<n;i++)d.push_back(rand()); if(f%2 && n>0){d[3]='P';if(n>1)d[4]=1;} panelDibujo(d.data(),d.size()); uint8_t k2[]={'K',(uint8_t)(rand()%255),0,0,0,0,0,0}; panelDibujo(k2,8); for(int i=0;i<20;i++){fakeMs+=16;panelTick(fakeMs,false,true,bands,1,0,0,0);} }
  char buf[110]; panelEstado(buf,110); printf("OK frames=%d %s mic=%d\n",nf,buf,panelNecesitaMic());
}
