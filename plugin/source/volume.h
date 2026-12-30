#pragma once
#include <cmath>
#include <cstdint>
namespace bv {
struct Shape {
 int w=64,h=112,z=64;
 bool valid()const{return w>=8&&h>=8&&z>=8&&w<=384&&h<=384&&z<=384&&w*h*z<=3145728;}
 int stride()const{return w*z;}
 int count()const{return stride()*h;}
};
struct Region { int x0,y0,z0,x1,y1,z1; };
struct CacheHeader{
 unsigned magic=0x34465642,version=1;
 int w=64,h=112,z=64,first=0;
 unsigned channels=2,bytes=32;
 bool valid()const{return magic==0x34465642&&version==1&&Shape{w,h,z}.valid()&&channels==2&&bytes==32&&first>=-100000&&first<=100000;}
};
static_assert(sizeof(CacheHeader)==32,"BVF4 size");
class PressureDevice{
 void* impl=nullptr;
public:
 bool init(Shape shape,bool software=false);
 bool solve(const float* div,float* result,int iterations,Region area);
 void close();
 ~PressureDevice(){close();}
};
struct Cell { float u,v,w,d,t,f; };
struct Pixel {float r,g,b,tr;};
struct Voxel {float d,t;};
struct Frame {
 Shape g; Voxel* v=nullptr;
 Frame()=default; Frame(const Frame&)=delete; Frame& operator=(const Frame&)=delete;
 ~Frame();
 bool resize(Shape size);
 int bytes()const{return g.count()*int(sizeof(Voxel));}
};
struct Settings {float lift=1,wind=0,turb=1,cool=.035f,loss=.012f;
 float windZ=0,windY=0,curl=.18f,ignite=.32f,rate=.14f,heat=1.5f,soot=.35f;
 int iterations=12; bool adaptive=true;int padding=8;};
struct Shade {float smoke=1,fire=1,step=.65f,detail=.8f,shadow=1,threshold=.095f;
 float tint[3]={1,1,1},flame[3]={1,1,1};
 float light[3]={-2,3,-1.5f},core[3]={1,1,1},brightness=1,range=.52f;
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
template<class T> inline T layer(const T* a,float x,float z,int W){
 return mix(mix(a[0],a[1],x),mix(a[W],a[W+1],x),z);
}
template<class T> inline T sample(const T* a,float x,float y,float z,Shape g){
 const int W=g.w,H=g.h,S=g.stride();
 x=clamp(x,0,W-1.001f);z=clamp(z,0,g.z-1.001f);y=clamp(y,0,H-1.001f);
 a+=int(x)+W*int(z)+S*int(y);
 return mix(layer(a,x-int(x),z-int(z),W),layer(a+S,x-int(x),z-int(z),W),y-int(y));
}
struct Solver {
 Shape g;
 Cell *a=nullptr,*b=nullptr,*source=nullptr,*aCurl=nullptr;
 float *div=nullptr,*q0=nullptr,*q1=nullptr;
 unsigned char* solid=nullptr;
 bool obstacles=false,usingGpu=false;
 Region region{};
 PressureDevice device;
 Solver()=default; Solver(const Solver&)=delete;Solver& operator=(const Solver&)=delete;
 ~Solver();
 bool reset(Shape size=Shape{},bool gpu=false,bool software=false);
 void obstacle(float x,float y,float z,float radius);
 void clearSources();
 void emit(float x,float y,float z,float radius,float density,float heat,float fuel=0,float vx=0,float vy=0,float vz=0);
 void advance(int tick,const Settings& cfg);
 void snapshot(Frame& f) const;
};
// Position and direction in grid units, distance in the ray parameter's units.
Pixel integrate(const Frame& f,const Shade& sh,const double origin[3],const double dir[3],double distance);
}
