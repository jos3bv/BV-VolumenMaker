#pragma once
#include <cmath>
#include <cstdint>
namespace bv {
constexpr int W=64,H=112,S=W*W,N=S*H;
struct Cell { float u,v,w,d,t,f; };
struct Pixel {float r,g,b,tr;};
struct Voxel {float d,t;};
struct Frame {Voxel v[N];};
struct Settings {float lift=1,wind=0,turb=1,cool=.035f,loss=.012f;
 float windZ=0,curl=.18f,ignite=.32f,rate=.14f,heat=1.5f,soot=.35f;
 int iterations=12;};
struct Shade {float smoke=1,fire=1,step=.65f,detail=.8f,shadow=1,threshold=.095f;
 float tint[3]={1,1,1},flame[3]={1,1,1};
 int mode=0;float time=0;};
inline float minf(float a,float b){return a<b?a:b;}
inline float maxf(float a,float b){return a>b?a:b;}
inline float clamp(float a,float b=0,float c=1){return maxf(b,minf(a,c));}
inline float sq(float x){return x*x;}
inline float wave(float x){
 x=x*.159154943f+1000; x=(x-int(x))*2-1;
 float s=-4*x*(1-std::fabs(x));return s*(.775f+.225f*std::fabs(s));
}
inline Voxel mix(Voxel a,Voxel b,float f){return {a.d+(b.d-a.d)*f,a.t+(b.t-a.t)*f};}
inline Cell mix(Cell a,Cell b,float f){
 return {a.u+(b.u-a.u)*f,a.v+(b.v-a.v)*f,a.w+(b.w-a.w)*f,
         a.d+(b.d-a.d)*f,a.t+(b.t-a.t)*f,a.f+(b.f-a.f)*f};
}
template<class T> inline T layer(const T* a,float x,float z){
 return mix(mix(a[0],a[1],x),mix(a[W],a[W+1],x),z);
}
template<class T> inline T sample(const T* a,float x,float y,float z){
 x=clamp(x,0,W-1.001f);z=clamp(z,0,W-1.001f);y=clamp(y,0,H-1.001f);
 a+=int(x)+W*int(z)+S*int(y);
 return mix(layer(a,x-int(x),z-int(z)),layer(a+S,x-int(x),z-int(z)),y-int(y));
}
struct Solver {
 Cell a[N],b[N]; float div[N],q0[N],q1[N]; Cell source[N],aCurl[N];
 void reset();
 void clearSources();
 void emit(float x,float y,float z,float radius,float density,float heat,float fuel=0,float vx=0,float vy=0,float vz=0);
 void advance(int tick,const Settings& cfg);
 void snapshot(Frame& f) const;
};
// Position and direction in grid units, distance in the ray parameter's units.
Pixel integrate(const Frame& f,const Shade& sh,const double origin[3],const double dir[3],double distance);
}
