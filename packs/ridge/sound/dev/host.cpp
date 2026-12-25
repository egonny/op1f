#include "ridge_sound.h"
#include <cstring>
extern "C" void note(unsigned step,int vel,int blocks,int off,int* out){ static ridge::Voice v; memset(&v,0,sizeof v); for(int b=0;b<blocks;++b) ridge::render(&v,step,vel<<24,b==0,b==off,out+128*b); }
extern "C" void fld(const int* y,int n,int* o){ for(int i=0;i<n;++i) o[i]=ridge::field(y[i]); }
extern "C" void rod(unsigned inc,int n,int amp,int* o){ ridge::Part p={0,amp,1,0,ridge::turn_of(inc)}; for(int i=0;i<n;++i)o[i]=0; ridge::swing_part(&p,o,n,0,5); }
