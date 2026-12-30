#include "../plugin/source/volume.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
static bv::Solver solver;
static bv::Frame grid;
int main(int argc,char**argv){
 using namespace bv;
 const double front[]={31.5,10,-100},d[]={0,0,1},side[]={-100,10,31.5},dx[]={1,0,0};
 Shade sh;
 assert(grid.resize({}));
 assert(!grid.resize({0,100,2}));
 assert(!grid.resize({384,384,384}));
 assert(integrate(grid,sh,front,d,300).tr==1);
 for(int j=0;j<grid.g.count();++j)grid.v[j]={.03f,0};
 assert(std::fabs(integrate(grid,sh,front,d,300).tr-std::exp(-.03*.45*63))<.0001);
 assert(integrate(grid,sh,front,d,100).tr==1);
 assert(std::fabs(integrate(grid,sh,side,dx,300).tr-integrate(grid,sh,front,d,300).tr)<.0001);
 solver.reset();
 solver.emit(31.5f,8,31.5f,4,0,1,1);
 Settings burst;
 burst.rate=.5f;burst.heat=1.5f;
 solver.advance(0,burst);
 const auto& hot=solver.a[8*4096+31*64+31];
 assert(hot.d>0 && hot.f>0 && hot.f<.51f && hot.t>1);
 {
  Shape g{34,52,27};
  Solver blocked,freePlume;
  assert(blocked.reset(g)&&freePlume.reset(g));
  for(int z=0;z<g.z;z++)for(int x=0;x<g.w;x++)blocked.obstacle(float(x),17,float(z),1.1f);
  for(auto sim:{&blocked,&freePlume})sim->emit(16,6,13,4,1,1.5f);
  for(int i=0;i<35;i++){blocked.advance(i,Settings{});freePlume.advance(i,Settings{});}
  float past=0,through=0;
  for(int j=19*g.stride();j<g.count();++j){past+=freePlume.a[j].d;through+=blocked.a[j].d;}
  std::fprintf(stderr,"Plume mass above test wall: free %.4f blocked %.4f\n",past,through);
  assert(past>1&&through<.001f);
  assert(blocked.region.y1<g.h-1);
  blocked.clearSources();assert(!blocked.obstacles);
  blocked.snapshot(grid);assert(grid.g.z==27&&grid.g.w==34);
 }
#ifdef _WIN32
 {
  Solver cpu,warp; Shape g{32,43,31};
  assert(cpu.reset(g)&&warp.reset(g,true,true));
  assert(warp.usingGpu);
  for(auto sim:{&cpu,&warp}){
   sim->emit(16,7,15,4,.9f,1.3f);sim->obstacle(17,13,15,3);
   for(int k=0;k<5;k++)sim->advance(k,Settings{});
  }
  assert(warp.usingGpu);
  float error=0;
  for(int j=0;j<g.count();j++)error=maxf(error,std::fabs(cpu.a[j].v-warp.a[j].v));
  std::fprintf(stderr,"D3D11 WARP vs CPU, max Y velocity error %.8f\n",error);
  assert(error<.001f);
 }
#endif
 assert(solver.reset());
 solver.emit(31.5,8,31.5,8,.85f,1.4f);
 for(int i=0;i<64;i++) solver.advance(i,Settings{});
 solver.snapshot(grid);
 assert(integrate(grid,sh,front,d,300).tr<.1);
 assert(integrate(grid,sh,side,dx,300).tr<.1);
 if(argc<2) return 0;
 FILE* out=std::fopen(argv[1],"wb"); if(!out)return 2;
 std::fwrite(grid.v,grid.bytes(),1,out);std::fclose(out);
 if(argc>2)return 0;
 constexpr int width=320,height=416;
 static unsigned char rgb[height][width][3];
 for(int n=0;n<96;n++){
  double angle=6.28318530718*n/96,cs=std::cos(angle),sn=std::sin(angle);
  double pos[]={31.5-160*sn,58,31.5-160*cs};
  #pragma omp parallel for schedule(dynamic)
  for(int j=0;j<height;j++)for(int i=0;i<width;i++){
   double u=(i+.5-width*.5)/540,v=(height*.5-j-.5)/540;
   double dir[]={sn+cs*u,v-.045,cs-sn*u};
   Pixel p=integrate(grid,sh,pos,dir,400);
   float values[3]={p.r+.006f*p.tr,p.g+.009f*p.tr,p.b+.015f*p.tr};
   for(int k=0;k<3;k++)rgb[j][i][k]=(unsigned char)(255*std::pow(clamp(values[k]),.53f));
  }
  std::fwrite(rgb,sizeof(rgb),1,stdout);
 }
}
