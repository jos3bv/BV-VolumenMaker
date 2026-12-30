#include "../plugin/source/volume.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
static bv::Solver solver;
static bv::Frame grid;
int main(int argc,char**argv){
 using namespace bv;
 const double front[]={31.5,10,-100},d[]={0,0,1},side[]={-100,10,31.5},dx[]={1,0,0};
 Shade sh;
 assert(integrate(grid,sh,front,d,300).tr==1);
 for(auto& voxel:grid.v)voxel={.03f,0};
 assert(std::fabs(integrate(grid,sh,front,d,300).tr-std::exp(-.03*.45*63))<.0001);
 assert(integrate(grid,sh,front,d,100).tr==1);
 assert(std::fabs(integrate(grid,sh,side,dx,300).tr-integrate(grid,sh,front,d,300).tr)<.0001);
 solver.reset();
 solver.emit(31.5f,8,31.5f,4,0,1,1);
 Settings burst;
 burst.rate=.5f;burst.heat=1.5f;
 solver.advance(0,burst);
 const auto& hot=solver.a[8*S+31*W+31];
 assert(hot.d>0 && hot.f>0 && hot.f<.51f && hot.t>1);
 solver.reset();
 solver.emit(31.5,8,31.5,8,.85f,1.4f);
 for(int i=0;i<64;i++) solver.advance(i,Settings{});
 solver.snapshot(grid);
 assert(integrate(grid,sh,front,d,300).tr<.1);
 assert(integrate(grid,sh,side,dx,300).tr<.1);
 if(argc<2) return 0;
 FILE* out=std::fopen(argv[1],"wb"); if(!out)return 2;
 std::fwrite(&grid,sizeof(grid),1,out);std::fclose(out);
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
