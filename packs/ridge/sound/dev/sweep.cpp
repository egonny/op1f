#include "ridge_sound.h"
#include <cstdio>
#include <cmath>
int main(){ static ridge::Voice v; int o[128]; double top=0; int hit=0; for(int k=12;k<=120;++k) for(int s=1;s<128;s+=21){ unsigned st=(unsigned)(440*pow(2,(k-69)/12.)*4294967296./88200); double tail=0; for(int b=0;b<500;++b){ ridge::render(&v,b>100&&b<200?st+st/40:st,s<<24,b==0,b==350,o); for(int i=0;i<128;++i){double a=fabs(o[i]/2147483648.); if(a>top)top=a; if(a>.999)++hit; if(b==499&&a>tail)tail=a;} } if(tail>.02)printf("still loud %d %d %.3f\n",k,s,tail);} printf("loudest %.2f clipped %d voice bytes %zu\n",top,hit,sizeof v); }
