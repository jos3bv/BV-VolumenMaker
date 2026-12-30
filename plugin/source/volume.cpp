#include "volume.h"
#include <cstring>
#include <cstdlib>
namespace bv {
Frame::~Frame(){std::free(v);}
bool Frame::resize(Shape size){
 if(!size.valid())return false;
 if(v&&size.w==g.w&&size.z==g.z&&size.h==g.h)return true;
 auto tmp=static_cast<Voxel*>(std::calloc(size.count(),sizeof(Voxel)));
 if(!tmp)return false;
 std::free(v);v=tmp;g=size;return true;
}
Solver::~Solver(){std::free(a);std::free(div);std::free(solid);}
bool Solver::reset(Shape size,bool gpu,bool software){
 if(!size.valid())return false;
 device.close();usingGpu=false;obstacles=false;
 std::free(a);std::free(div);std::free(solid);
 g=size;
 const int n=g.count();
 a=static_cast<Cell*>(std::calloc(n*4,sizeof(Cell)));
 div=static_cast<float*>(std::calloc(n*3,sizeof(float)));
 solid=static_cast<unsigned char*>(std::calloc(n,1));
 if(!a||!div||!solid)return false;
 b=a+n;source=b+n;aCurl=source+n;q0=div+n;q1=q0+n;
 usingGpu=gpu&&device.init(g,software);
 region={1,1,1,g.w-1,g.h-1,g.z-1};return true;
}
void Solver::clearSources(){
 std::memset(source,0,g.count()*sizeof(Cell));
 if(obstacles)std::memset(solid,0,g.count());
 obstacles=false;
}
void Solver::obstacle(float x,float y,float z,float r){
 if(!(r>0 && x>-r && x<g.w+r && y>-r && y<g.h+r && z>-r && z<g.z+r))return;
 for(int j=int(maxf(1,y-r));j<=y+r&&j<g.h-1;j++)
 for(int k=int(maxf(1,z-r));k<=z+r&&k<g.z-1;k++)
 for(int i=int(maxf(1,x-r));i<=x+r&&i<g.w-1;i++)
 if(sq(x-i)+sq(y-j)+sq(z-k)<=r*r){
  const int id=i+k*g.w+j*g.stride();solid[id]=1;a[id]={};obstacles=true;
 }
}
void Solver::emit(float x,float y,float z,float r,float density,float heat,float fuel,float vx,float vy,float vz){
 const int W=g.w,H=g.h,S=g.stride();
 if(!(r>0 && x>-r && x<W+r && y>-r && y<H+r && z>-r && z<g.z+r)) return;
 for(int j=int(maxf(1,y-r));j<=y+r && j<H-1;++j)
 for(int k=int(maxf(1,z-r));k<=z+r && k<g.z-1;++k)
 for(int i=int(maxf(1,x-r));i<=x+r && i<W-1;++i){
  float w=clamp(1-(sq(x-i)+sq(y-j)+sq(z-k))/sq(r));
  Cell& v=source[i+j*S+k*W];
  v.d=maxf(v.d,w*density);v.t=maxf(v.t,w*heat);v.f=maxf(v.f,w*fuel);
  if(std::fabs(w*vx)>std::fabs(v.u))v.u=w*vx;
  if(std::fabs(w*vy)>std::fabs(v.v))v.v=w*vy;
  if(std::fabs(w*vz)>std::fabs(v.w))v.w=w*vz;
 }
}
void Solver::snapshot(Frame& f) const{
 if(!f.resize(g))return;
 for(int i=0;i<g.count();++i) f.v[i]={a[i].d,a[i].t};
}
#define BV_GRID for(int y=region.y0;y<region.y1;y++)for(int z=region.z0;z<region.z1;z++)for(int x=region.x0;x<region.x1;x++)
void Solver::advance(int tick,const Settings& cfg){
 const int W=g.w,H=g.h,S=g.stride(),N=g.count();
 region={1,1,1,g.w-1,g.h-1,g.z-1};
 if(cfg.adaptive){
  Region r={g.w,g.h,g.z,0,0,0};
  for(int i=0;i<N;i++){
   const Cell& c=source[i];
   if(a[i].d+a[i].f+a[i].t+c.d+c.t+c.f+std::fabs(c.u)+std::fabs(c.v)+std::fabs(c.w)<.00001f)continue;
   int y=i/S,z=(i%S)/W,x=i%W;
   if(x<r.x0)r.x0=x;
   if(y<r.y0)r.y0=y;
   if(z<r.z0)r.z0=z;
   if(x>r.x1)r.x1=x;
   if(y>r.y1)r.y1=y;
   if(z>r.z1)r.z1=z;
  }
  if(!r.y1){std::memset(a,0,N*sizeof(Cell));region={};return;}
  int pad=cfg.padding;
  region={r.x0-pad<1?1:r.x0-pad,r.y0-pad<1?1:r.y0-pad,r.z0-pad<1?1:r.z0-pad,
   r.x1+pad+1>=W?W-1:r.x1+pad+1,r.y1+pad+1>=H?H-1:r.y1+pad+1,r.z1+pad+1>=g.z?g.z-1:r.z1+pad+1};
  std::memset(b,0,N*sizeof(Cell));
  std::memset(aCurl,0,N*sizeof(Cell));
 }
 std::memset(div,0,3*N*sizeof(float));
 float t=float(tick);float *q=q0,*r=q1;
 BV_GRID {
  int i=x+W*z+S*y; Cell c=a[i];
  if(solid[i]){b[i]={};aCurl[i]={};continue;}
  float vx=clamp(c.u,-12,12),vy=clamp(c.v,-12,12),vz=clamp(c.w,-12,12);
  if(obstacles){
   int num=1+int(2*maxf(std::fabs(vx),maxf(std::fabs(vy),std::fabs(vz))));
   for(int k=1;k<=num;k++){
    float frac=float(k)/num;
    int ix=int(clamp(x-vx*frac+.5f,0,float(W-1)));
    int iy=int(clamp(y-vy*frac+.5f,0,float(H-1)));
    int iz=int(clamp(z-vz*frac+.5f,0,float(g.z-1)));
    if(solid[ix+iy*S+iz*W]){
     float ok=float(k-1)/num;vx*=ok;vy*=ok;vz*=ok;break;
    }
   }
  }
  c=sample(a,x-vx,y-vy,z-vz,g);
  float edge=clamp(.24f*minf(minf(float(x),float(W-1-x)),minf(minf(float(z),float(g.z-1-z)),float(H-1-y))));
  c.t*=(1-cfg.cool)*edge;c.d*=(1-cfg.loss)*edge;
  Cell s=source[i];
  c.u+=s.u*.18f;c.v+=s.v*.18f;c.w+=s.w*.18f;
  c.f=maxf(s.f,c.f*.995f*edge);
  if(s.d+s.t>0){
   float h=.93f+.19f*wave(.5f*x+.26f*z+.22f*t)+.16f*wave(.72f*z-.17f*t);
   c.t=maxf(c.t,s.t*h);c.d=maxf(c.d,s.d);c.v=maxf(c.v,clamp(s.t+s.d)*.85f);
  }
  if(c.t>cfg.ignite && c.f>0){
   float burn=c.f*cfg.rate;
   c.f-=burn;c.t=minf(12,c.t+cfg.heat*burn);c.d=minf(12,c.d+cfg.soot*burn);
  }
  float e=cfg.turb*clamp(c.d*4+c.t),j=y-.95f*t;
  c.u=.984f*c.u+.04f*cfg.wind*clamp(3*c.d+c.t)+e*(.103f*wave(.22f*j+.26f*z)+.079f*wave(.54f*j-.47f*z));
  c.w=.984f*c.w+.04f*cfg.windZ*clamp(3*c.d+c.t)+e*(.127f*wave(.28f*j+.19f*x)+.072f*wave(.53f*x-.34f*j));
  c.v=.976f*c.v+.04f*cfg.windY*clamp(3*c.d+c.t)+cfg.lift*(.126f*c.t+.065f*c.d)+e*.112f*wave(.4f*x+.46f*z+.12f*t);
  b[i]=c;
  if(cfg.curl>0){
   Cell& omega=aCurl[i];
   omega.u=.5f*(a[i+S].w-a[i-S].w-a[i+W].v+a[i-W].v);
   omega.v=.5f*(a[i+W].u-a[i-W].u-a[i+1].w+a[i-1].w);
   omega.w=.5f*(a[i+1].v-a[i-1].v-a[i+S].u+a[i-S].u);
   omega.d=std::sqrt(sq(omega.u)+sq(omega.v)+sq(omega.w));
  }
 }
 BV_GRID {
  int i=x+W*z+S*y;
  if(cfg.curl>0){
   float gx=aCurl[i+1].d-aCurl[i-1].d,gy=aCurl[i+S].d-aCurl[i-S].d,gz=aCurl[i+W].d-aCurl[i-W].d;
   float strength=cfg.curl/(.001f+std::sqrt(sq(gx)+sq(gy)+sq(gz)));
   Cell& omega=aCurl[i];
   b[i].u+=strength*(gy*omega.w-gz*omega.v);
   b[i].v+=strength*(gz*omega.u-gx*omega.w);
   b[i].w+=strength*(gx*omega.v-gy*omega.u);
  }
 }
 BV_GRID {
  int i=x+W*z+S*y;
  if(solid[i]){div[i]=-1.e15f;continue;}
  div[i]=-.5f*(b[i+1].u-b[i-1].u+b[i+S].v-b[i-S].v+b[i+W].w-b[i-W].w);
 }
 if(usingGpu&&!device.solve(div,q0,cfg.iterations,region)){
  device.close();usingGpu=false;
  std::memset(q0,0,N*sizeof(float));
 }
 if(!usingGpu)for(int pass=0;pass<cfg.iterations;pass++){
  BV_GRID {
   int i=x+W*z+S*y;
   if(solid[i]){r[i]=0;continue;}
   int closed=solid[i+1]+solid[i-1]+solid[i+S]+solid[i-S]+solid[i+W]+solid[i-W];
   r[i]=closed==6?0:(div[i]+q[i+1]+q[i-1]+q[i+S]+q[i-S]+q[i+W]+q[i-W])/(6-closed);
  }
  float* tmp=q;q=r;r=tmp;
 }
 if(cfg.adaptive)std::memset(a,0,N*sizeof(Cell));
 BV_GRID {
  int i=x+W*z+S*y; Cell c=b[i];
  if(solid[i]){a[i]={};continue;}
  c.u-=.5f*(q[i+1]-q[i-1]);c.v-=.5f*(q[i+S]-q[i-S]);c.w-=.5f*(q[i+W]-q[i-W]);if(obstacles){
   if((solid[i+1]&&c.u>0)||(solid[i-1]&&c.u<0))c.u=0;
   if((solid[i+S]&&c.v>0)||(solid[i-S]&&c.v<0))c.v=0;
   if((solid[i+W]&&c.w>0)||(solid[i-W]&&c.w<0))c.w=0;
  }
  a[i]=c;
 }
}
#undef BV_GRID
Pixel integrate(const Frame& f,const Shade& sh,const double o[3],const double d[3],double distance){
 Pixel p={0,0,0,1};
 double a=0,b=distance,scale=0;
 const double extent[3]={double(f.g.w-1),double(f.g.h-1),double(f.g.z-1)};
 for(int i=0;i<3;++i){
  scale+=d[i]*d[i];
  if(std::fabs(d[i])<1e-14){
   if(o[i]<0||o[i]>extent[i])return p;
   continue;
  }
  double l=-o[i]/d[i],u=(extent[i]-o[i])/d[i];
  if(l>u){double tmp=l;l=u;u=tmp;}
  if(l>a)a=l;
  if(u<b)b=u;
  if(!(b>a))return p;
 }
 if(!(scale>1.e-25))return p;
 scale=std::sqrt(scale);
 double len=(b-a)*scale;
 if(!(len>0 && len<670))return p;
 int steps=int(std::ceil(len/clamp(sh.step,.15f,2.f)));
 float dt=float(len/steps);
 for(int i=0;i<steps&&p.tr>.001f;i++){
  double travel=a+(i+.5)*(b-a)/steps;
  float x=float(o[0]+travel*d[0]),y=float(o[1]+travel*d[1]),z=float(o[2]+travel*d[2]);
  Voxel v=sample(f.v,x,y,z,f.g);
  if(v.d+v.t<.0001f)continue;
  if(sh.detail>0){
   const float j=y-.85f*sh.time;
   float x1=wave(.8f*j+z*.47f)+.45f*wave(1.5f*j-x*.7f+z);
   float y1=wave(x*.56f-.69f*z+wave(j*.43f))+.44f*wave(x*1.76f+z*1.37f+j*.2f);
   float z1=wave(.59f*x-.61f*j)+.43f*wave(1.65f*x+j*1.54f);
   v=sample(f.v,x+sh.detail*x1,y+sh.detail*y1,z+sh.detail*z1,f.g);
  }
  if(sh.mode==1||sh.mode==2){
   float value=sh.mode==1?v.d:v.t;
   float a1=1-std::exp(-value*dt*.33f);
   float coreMix=clamp((h-.65f)*2.8f);
  p.r+=p.tr*a1;p.g+=p.tr*a1*(sh.mode==1?1:clamp(value));
   p.b+=p.tr*a1*(sh.mode==1?1:clamp(value-1));p.tr*=1-a1;continue;
  }
  float h=clamp((v.t-sh.threshold)/maxf(sh.range,.01f))*sh.fire;
  float smoke=v.d*.45f*sh.smoke*(1-clamp(h*1.4f)), flame=h*.74f, sigma=smoke+flame;
  if(sigma<.00001f)continue;
  float shadow=0;
  for(int k=1;k<=5;k++) shadow+=sample(f.v,x+sh.light[0]*k,y+sh.light[1]*k,z+sh.light[2]*k,f.g).d;
  float grey=.115f+.62f*sh.brightness*std::exp(-1.6f*shadow*sh.smoke*sh.shadow);
  float alpha=1-std::exp(-sigma*dt),w=p.tr*alpha/sigma;
  float coreMix=clamp((h-.65f)*2.8f);
  p.r+=w*(sh.tint[0]*smoke*(grey*.94f+.79f*h)+(sh.flame[0]*(1-coreMix)+sh.core[0]*coreMix)*flame*clamp(3*h+.25f)*1.85f);
  p.g+=w*(sh.tint[1]*smoke*(grey+.28f*h)+(sh.flame[1]*(1-coreMix)+sh.core[1]*coreMix)*flame*clamp(1.04f*h-.12f)*1.3f);
  p.b+=w*(sh.tint[2]*smoke*(grey*1.1f+.04f*h)+(sh.flame[2]*(1-coreMix)+sh.core[2]*coreMix)*flame*sq(clamp(1.6f*h-.95f)));
  p.tr*=1-alpha;
 }
 return p;
}
}
