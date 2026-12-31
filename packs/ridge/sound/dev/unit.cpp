#include "ridge_sound.h"
#include <cstring>
using namespace ridge;
#ifdef __bfin__
static int ask(int what,int a,int b,int c){ int w[3]={a,b,c},back; asm volatile("P0 = %1; R0 = %2; EXCPT 0; %0 = R0;":"=d"(back):"d"(what),"d"(w):"P0","R0","memory","R1","CC"); return back; }
static u32 cycles(){ return (u32)ask(COUNT,0,0,0); }
static void put(const char* t){ int n=0; while(t[n])++n; ask(0x701,1,(int)t,n); }
#else
#include <cstdio>
static u32 cycles(){ return 0; }
static void put(const char* t){ fputs(t,stdout); }
#endif
static void say(const char* what,u32 v){ char o[10]; for(int i=0;i<8;++i){u32 d=v>>(28-4*i)&15u;o[i]=(char)(d<10?'0'+d:'a'+d-10);} o[8]='\n';o[9]=0; put(what);put(o); }
static Voice v; static int out[256];
static void test(){
    // Exercises actual OP-1 Field render_interleaved path across all 4 breeds with live knobs (human=1, wag=60, fuzz=0/50, bell=55/100)
    static const struct{u32 step;int vel;int br;int fz;int bl;int wg;} P[]={
        {2126000u,127,0,0,55,60},
        {3000000u,100,1,0,55,60},
        {7584000u,120,1,50,100,60},
        {15150000u,120,2,0,55,60},
        {22700000u,100,2,50,100,60},
        {60120000u,110,3,0,55,60},
        {101900000u,127,3,50,100,60}
    };
    u32 sum=0;
    WagLfo lfo = { 0u, 32767, 32767, 32767, 32767 };
    for(int p=0;p<7;++p){
        std::memset(&v, 0, sizeof v);
        Params par = { P[p].fz, P[p].bl, P[p].wg, 60, P[p].br, 1 };
        u32 most=0,late=0;
        for(int b=0;b<300;++b){
            step_wag(&lfo, par.wag, par.breed);
            u32 a=cycles();
            render_interleaved(&v,P[p].step,P[p].vel<<24,b==0,b==260,par,&lfo,out);
            u32 t=cycles()-a;
            if(t>most)most=t;
            if(b==200)late=t;
            for(int k=0;k<256;++k)sum=(sum<<5|sum>>27)^(u32)out[k];
        }
        say("most ",most); say("later ",late);
    }
    say("sound ",sum);
}
#ifdef __bfin__
extern "C" void run(){ test(); ask(0x702,0,0,0); for(;;){} }
#else
int main(){ test(); }
#endif
