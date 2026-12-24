#include "panel.h"
#include <stdio.h>
unsigned long fakeMs=0;
int main(){
  panelCargarRecords(); float bands[15]={0};
  auto run=[&](int frames){ for(int f=0;f<frames;f++){ fakeMs+=33; for(int i=0;i<15;i++) bands[i]=(rand()%100)/100.0f;
      panelTick(fakeMs,(f%15)==0,true,(f/500)%2?bands:nullptr,1.5f,0,229,255);
      if(f%7==0){const char b[]="UDLRA"; panelBoton(b[rand()%5]);}
      uint8_t r,g,b; for(int y=0;y<20;y++)for(int x=0;x<15;x++) panelPixel(x,y,r,g,b); } };
  panelListaPropia("a31.3|tHOLA MUNDO|a33.2|a99.4|t|a5");
  panelHora(1798070000);
  for(int m=0;m<2;m++){ escena.musica=m;
  escena.tipo=ESC_FIESTA; for(int i=0;i<=8;i++){escena.fiesta=i; panelArrancar(); run(2500);}
  escena.tipo=ESC_ANIM; escena.rotSeg=0; for(int i=0;i<35;i++){escena.anim=i; panelArrancar(); run(500);}
  escena.rotSeg=2; escena.anim=30; panelArrancar(); run(600); escena.rotSeg=0;
  escena.tipo=ESC_MENSAJE; for(int md=0;md<3;md++)for(int c=0;c<4;c++)for(int b=0;b<6;b++){escena.txtModo=md;escena.txtCol=c;escena.txtFondo=b; panelArrancar(); run(150);}
  escena.tipo=ESC_JUEGO; for(int i=0;i<10;i++){escena.juego=i; panelArrancar(); run(1500);}
  escena.tipo=ESC_DIBUJO; panelArrancar(); uint8_t fr[451]; fr[0]='F'; for(int i=1;i<451;i++)fr[i]=rand(); panelDibujo(fr,451); uint8_t pp[]={'P',5,1,0xF0,0x00, 0x2B,0x01,0x0F,0xF0}; panelDibujo(pp,sizeof pp); run(100);
  escena.tipo=ESC_RELOJ; for(int rm=0;rm<2;rm++){escena.relojModo=rm; for(long off: {5000L, 3000L, 300L, 12L, 5L, -3L}){ cuentaObjetivo=1798070000+fakeMs/1000+off; panelArrancar(); run(200);} } }
  char buf[80]; panelEstado(buf,80); printf("OK %s mic=%d\n",buf,panelNecesitaMic());
}
