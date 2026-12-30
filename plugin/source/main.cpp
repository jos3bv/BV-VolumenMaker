#include "c4d.h"
#include "volume.h"
#include "obvgrid.h"
#include "tbvsource.h"
#include "mbvvolume.h"

static_assert(API_VERSION == 2025100, "BV Volume requires the Cinema 4D 2025.1 SDK");
namespace cinema {
namespace {
// Development IDs. Obtain assigned IDs before public redistribution.
constexpr Int32 gridId=1069581, tagId=1069582, matId=1069583, setupId=1069584, bakeId=1069585, demoId=1069586, emitId=1069587;
constexpr Int64 frameBytes=sizeof(bv::Frame);
static_assert(sizeof(bv::Voxel)==8,"BVF requires 32-bit floats");
BaseObject* gridIn(BaseObject* p){
 for(;p;p=p->GetNext()){
  if(p->GetType()==gridId)return p;
  if(BaseObject* sub=gridIn(p->GetDown()))return sub;
 }
 return nullptr;
}
Float unitOf(const BaseContainer* b){
 Float width=b->GetFloat(BVG_WIDTH);
 return (width>0.001?width:200.0)/64.0;
}
Bool loadFrame(const Filename& path,Int32 time,bv::Frame& data){
 if(!path.IsPopulated())return false;
 AutoAlloc<BaseFile> file;
 if(!file || !file->Open(path,FILEOPEN::READ,FILEDIALOG::NONE))return false;
 const Int64 size=file->GetLength();
 if(size<frameBytes || size%frameBytes)return false;
 Int64 frame=time<0?0:time;
 if(frame>=size/frameBytes)frame=size/frameBytes-1;
 if(!file->Seek(frameBytes*frame,FILESEEK::START))return false;
 if(file->ReadBytes(&data,Int(frameBytes))!=frameBytes)return false;
 for(const auto& v:data.v)
  if(!(v.d>=0&&v.d<=100&&v.t>=0&&v.t<=100))return false;
 return true;
}
Vector units(const BaseContainer* b){
 const Float w=unitOf(b);
 Float h=b->GetFloat(BVG_HEIGHT),d=b->GetFloat(BVG_DEPTH);
 return Vector(w,h>.001?h/112.:w,d>.001?d/64.:w);
}
Vector toGrid(const Vector& a,const Vector& u){
 return Vector(a.x/u.x+31.5,a.y/u.y-.5,a.z/u.z+31.5);
}
bv::Shade shading(const BaseContainer* bc,Int32 time){
 bv::Shade s;
 if(bc->GetFloat(BVG_STEP)>0){
  s.step=float(bc->GetFloat(BVG_STEP));s.fire=float(bc->GetFloat(BVG_GLOW));s.smoke=float(bc->GetFloat(BVG_OPACITY));
  s.threshold=float(bc->GetFloat(BVG_THRESH));s.detail=float(bc->GetFloat(BVG_DETAIL));s.shadow=float(bc->GetFloat(BVG_SHADOW));
  Vector a=bc->GetVector(BVG_TINT),b=bc->GetVector(BVG_FLAME);
  s.tint[0]=float(a.x);s.tint[1]=float(a.y);s.tint[2]=float(a.z);
  s.flame[0]=float(b.x);s.flame[1]=float(b.y);s.flame[2]=float(b.z);
 }
 s.time=float(time);return s;
}
// Camera-dependent volume preview, redrawn in editor space. No scene geometry.
void preview(BaseDraw* bd,BaseObject* obj,const bv::Frame& f,const Vector& u,Int32 time){
 auto bc=obj->GetDataInstance();auto sh=shading(bc,time);
 sh.mode=bc->GetInt32(BVG_MODE);sh.step=1.55f;
 const Matrix mg=obj->GetMg(),inv=~mg;
 Int32 l,t,r,b;bd->GetFrame(&l,&t,&r,&b);
 if(r<=l||b<=t)return;
 Float x0=r,x1=l,y0=b,y1=t;
 bool clip=false;
 for(int k=0;k<8;++k){
  Vector proj=bd->WS(mg*Vector((k&1?32:-32)*u.x,(k&2?112:0)*u.y,(k&4?32:-32)*u.z));
  if(proj.z<.0001)clip=true;
  if(proj.x<x0)x0=proj.x;
  if(proj.y<y0)y0=proj.y;
  if(proj.x>x1)x1=proj.x;
  if(proj.y>y1)y1=proj.y;
 }
 if(clip||x0<l)x0=l;
 if(clip||x1>r)x1=r;
 if(clip||y0<t)y0=t;
 if(clip||y1>b)y1=b;
 if(x1<=x0+1||y1<=y0+1)return;
 const Float maxRes=bv::clamp(float(bc->GetInt32(BVG_PIXELS)),48,384);
 Float largest=(x1-x0>y1-y0?x1-x0:y1-y0);
 Float ratio=largest>maxRes?maxRes/largest:1.;
 int w=int((x1-x0)*ratio)+1,h=int((y1-y0)*ratio)+1;
 AutoAlloc<BaseBitmap> bmp;
 if(!bmp||bmp->Init(w,h,24)!=IMAGERESULT::OK)return;
 auto alpha=bmp->AddChannel(true,true);if(!alpha)return;
 auto rgb=[](float c){return Int32(255*std::sqrt(bv::clamp(c)));};
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  Float X=x0+(x+.5)*(x1-x0)/w,Y=y0+(y+.5)*(y1-y0)/h;
  Vector a=toGrid(inv*bd->SW(Vector(X,Y,.01)),u);
  Vector v=toGrid(inv*bd->SW(Vector(X,Y,100.01)),u)-a;
  double o[]={a.x,a.y,a.z},d[]={v.x,v.y,v.z};
  auto px=bv::integrate(f,sh,o,d,1e12);
  float coverage=bv::clamp(1-px.tr),norm=1/bv::maxf(.001f,coverage);
  bmp->SetPixel(x,y,rgb(px.r*norm),rgb(px.g*norm),rgb(px.b*norm));
  bmp->SetAlphaPixel(alpha,x,y,Int32(255*coverage));
 }
 Vector p[]={Vector(x0,y0,0),Vector(x1,y0,0),Vector(x1,y1,0),Vector(x0,y1,0)};
 Vector uv[]={Vector(0,0,0),Vector(1,0,0),Vector(1,1,0),Vector(0,1,0)};
 Vector colors[4],normals[4];
 for(int i=0;i<4;i++){colors[i]=Vector(1.);normals[i]=Vector(0,0,-1);}
 bd->SetMatrix_Screen();bd->SetLightList(BDRAW_SETLIGHTLIST_NOLIGHTS);
 bd->DrawTexture(bmp,p,colors,normals,uv,4,DRAW_ALPHA::NORMAL,DRAW_TEXTUREFLAGS::TEMPORARY);
 bd->SetMatrix_Matrix(obj,mg);
}
class Grid final:public ObjectData {
public:
 bv::Frame* live=nullptr;
 Int32 liveIndex=-1;
 void Free(GeListNode*) override { DeleteObj(live); }
 Bool Message(GeListNode* node,Int32 type,void* data) override{
  if(type==MSG_DESCRIPTION_COMMAND && data && static_cast<DescriptionCommand*>(data)->_descId[0].id==BVG_PANEL){
   CallCommand(bakeId);return true;
  }
  return ObjectData::Message(node,type,data);
 }
 static NodeData* Alloc(){return NewObjClear(Grid);}
 Bool Init(GeListNode* node,Bool clone) override {
  if(clone)return true;
  auto b=static_cast<BaseObject*>(node)->GetDataInstance();
  b->SetFloat(BVG_HEIGHT,350);b->SetFloat(BVG_DEPTH,200);b->SetBool(BVG_BOUNDS,true);
  b->SetInt32(BVG_ITERS,12);b->SetFloat(BVG_CURL,.18);b->SetFloat(BVG_IGNITE,.32);b->SetFloat(BVG_RATE,.14);
  b->SetFloat(BVG_HEAT,1.5);b->SetFloat(BVG_SOOT,.35);b->SetInt32(BVG_PIXELS,132);
  b->SetFloat(BVG_STEP,.65);b->SetFloat(BVG_DETAIL,.8);b->SetFloat(BVG_SHADOW,1);
  b->SetFloat(BVG_THRESH,.095);b->SetFloat(BVG_OPACITY,1);b->SetFloat(BVG_GLOW,1);
  b->SetVector(BVG_TINT,Vector(1.));b->SetVector(BVG_FLAME,Vector(1.));
  b->SetFloat(BVG_WIDTH,200);b->SetInt32(BVG_COUNT,48);b->SetInt32(BVG_WARM,36);
  b->SetFloat(BVG_LIFT,1);b->SetFloat(BVG_TURB,1);b->SetFloat(BVG_WIND,0);
  b->SetFloat(BVG_COOL,.035);b->SetFloat(BVG_LOSS,.012);b->SetBool(BVG_SHOW,true);
  return true;
 }
 void GetDimension(const BaseObject* op,Vector* mp,Vector* rad) const override

 {
  Vector u=units(op->GetDataInstance());*mp=Vector(0,56*u.y,0);*rad=Vector(32*u.x,56*u.y,32*u.z);
 }
 DRAWRESULT Draw(BaseObject* op,DRAWPASS pass,BaseDraw* bd,BaseDrawHelp*) override {
  if(pass!=DRAWPASS::OBJECT)return DRAWRESULT::SKIP;
  auto bc=op->GetDataInstance();Vector u=units(bc);
  bd->SetMatrix_Matrix(op,op->GetMg());bd->SetPen(Vector(.1,.68,.9));
  Vector corners[8];
  for(int i=0;i<8;i++)corners[i]=Vector(((i&1)?32:-32)*u.x,((i&2)?112:0)*u.y,((i&4)?32:-32)*u.z);
  if(bc->GetBool(BVG_BOUNDS))for(int i=0;i<8;i++)for(int j=1;j<=4;j*=2)if(!(i&j))bd->DrawLine(corners[i],corners[i|j],0);
  auto doc=op->GetDocument();
  if(!doc||!bc->GetBool(BVG_SHOW))return DRAWRESULT::OK;
  Filename path=bc->GetFilename(BVG_CACHE);
  Int32 time=doc->GetTime().GetFrame(doc->GetFps());
  Bool isLive=live&&liveIndex==time;
  if(!isLive&&!path.IsPopulated())return DRAWRESULT::OK;
  auto frame=isLive?live:NewObjClear(bv::Frame);if(!frame)return DRAWRESULT::OK;
  if(isLive||loadFrame(path,time,*frame)){
   if(bc->GetInt32(BVG_MODE)!=3)preview(bd,op,*frame,u,time);
   else
   for(int y=1;y<bv::H;y+=3)for(int z=1;z<bv::W;z+=3)for(int x=1;x<bv::W;x+=3){
    const auto& v=frame->v[x+y*bv::S+z*bv::W];
    if(v.d+v.t<.025f)continue;
    bd->SetPen(v.t>.14f?Vector(1,.34,.04):Vector(.55,.65,.72));
    bd->DrawHandle(Vector((x-31.5)*u.x,(y+.5)*u.y,(z-31.5)*u.z),DRAWHANDLE::SMALL,0);
   }
  }
  if(!isLive){DeleteObj(frame);}
  return DRAWRESULT::OK;
 }
};
class Source final:public TagData {
public:
 static NodeData* Alloc(){return NewObjClear(Source);}
 Bool Init(GeListNode* node,Bool clone) override {
  if(clone)return true;
  auto b=static_cast<BaseTag*>(node)->GetDataInstance();
  b->SetBool(BVS_ON,true);b->SetFloat(BVS_RADIUS,2.0);
  b->SetFloat(BVS_DENSITY,.85);b->SetFloat(BVS_HEAT,1.4);
  return true;
 }
};
class Volume final:public MaterialData {
 bv::Frame* data=nullptr;
 bv::Shade shade;
 Matrix inv;
 Vector u=Vector(1.);
 bv::Pixel trace(VolumeData* vd) const{
  if(!data||!vd->ray)return {0,0,0,1};
  const Vector a=inv*Vector(vd->ray->p),v=Vector(vd->ray->v);
  const Vector b=(inv*v)-inv.off;
  const double o[3]={a.x/u.x+31.5,a.y/u.y-.5,a.z/u.z+31.5};
  const double d[3]={b.x/u.x,b.y/u.y,b.z/u.z};
  return bv::integrate(*data,shade,o,d,vd->dist);
 }
public:
 static NodeData* Alloc(){return NewObjClear(Volume);}
 Bool Init(GeListNode* node,Bool clone) override {
  if(clone)return true;
  auto b=static_cast<BaseMaterial*>(node)->GetDataInstance();
  b->SetFloat(BVM_DENSITY,1);b->SetFloat(BVM_FIRE,1);b->SetFloat(BVM_STEP,.65);
  return true;
 }
 VOLUMEINFO GetRenderInfo(BaseMaterial*) override{
  return VOLUMEINFO::TRANSPARENCY|VOLUMEINFO::VOLUMETRIC;
 }
 INITRENDERRESULT InitRender(BaseMaterial* mat,const InitRenderStruct& irs) override{
  if(!irs.doc)return INITRENDERRESULT::OK;
  auto obj=gridIn(irs.doc->GetFirstObject());
  if(!obj)return INITRENDERRESULT::OK;
  auto bc=obj->GetDataInstance();auto mb=mat->GetDataInstance();
  inv=~obj->GetMg();u=units(bc);
  shade=shading(bc,irs.doc->GetTime().GetFrame(irs.doc->GetFps()));
  shade.smoke*=float(mb->GetFloat(BVM_DENSITY));shade.fire*=float(mb->GetFloat(BVM_FIRE));
  shade.step*=float(mb->GetFloat(BVM_STEP)/.65);
  auto path=bc->GetFilename(BVG_CACHE);
  if(!path.IsPopulated())return INITRENDERRESULT::OK;
  data=NewObjClear(bv::Frame);
  if(!data)return INITRENDERRESULT::OUTOFMEMORY;
  if(!loadFrame(path,irs.doc->GetTime().GetFrame(irs.doc->GetFps()),*data)){
   DeleteObj(data);return INITRENDERRESULT::ASSETMISSING;
  }
  return INITRENDERRESULT::OK;
 }
 void FreeRender(BaseMaterial*) override{DeleteObj(data);}
 void CalcSurface(BaseMaterial*,VolumeData* vd) override{vd->trans=Vector(1.0);}
 void CalcVolumetric(BaseMaterial*,VolumeData* vd) override{
  auto p=trace(vd);vd->col=Vector(p.r,p.g,p.b);vd->trans=Vector(p.tr);
 }
 void CalcTransparency(BaseMaterial*,VolumeData* vd) override{vd->trans=Vector(trace(vd).tr);}
};

BaseObject* meshOf(BaseObject* node,int depth=0){
 if(!node||depth>12)return nullptr;
 if(auto deformed=meshOf(node->GetDeformCache(),depth+1))return deformed;
 if(auto cached=meshOf(node->GetCache(),depth+1))return cached;
 if(node->IsInstanceOf(Opoint))return node;
 if(depth)for(auto child=node->GetDown();child;child=child->GetNext())
  if(auto mesh=meshOf(child,depth+1))return mesh;
 return nullptr;
}
void gather(BaseObject* op,const Matrix& inv,const Vector& u,bv::Solver& sim,Int32& count){
 for(;op;op=op->GetNext()){
  auto tag=op->GetTag(tagId);
  if(tag&&tag->GetDataInstance()->GetBool(BVS_ON)){
   auto b=tag->GetDataInstance();
   Int32 mode=b->GetInt32(BVS_MODE);
   float radius=bv::clamp(float(b->GetFloat(BVS_RADIUS)),.65f,32.f);
   float heat=float(b->GetFloat(BVS_HEAT)),den=float(b->GetFloat(BVS_DENSITY)),fuel=float(b->GetFloat(BVS_FUEL));
   Vector speed=b->GetVector(BVS_SPEED);
   auto brush=[&](const Vector& v){
    if(v.x<-radius||v.x>64+radius||v.z<-radius||v.z>64+radius||v.y<-radius||v.y>112+radius)return;
    sim.emit(float(v.x),float(v.y),float(v.z),radius,den,heat,fuel,float(speed.x),float(speed.y),float(speed.z));
    count=1;
   };
   if(op->GetType()==Oparticle&&mode!=3){
    auto po=static_cast<ParticleObject*>(op);auto pt=static_cast<ParticleTag*>(op->GetTag(Tparticle));
    if(pt)for(Int32 i=0;i<po->GetParticleCount();++i){
     auto p=po->GetParticleR(pt,i);
     if(p&&(p->bits&PARTICLEFLAGS::ALIVE)==PARTICLEFLAGS::ALIVE)brush(toGrid(inv*p->off,u));
    }
   }else{
    auto mesh=mode==3?nullptr:meshOf(op);
    if(mesh){
     auto points=static_cast<PointObject*>(mesh);
     auto xyz=points->GetPointR();auto mg=inv*mesh->GetMg();
     if(xyz&&mode!=2&&mesh->IsInstanceOf(Opolygon)){
      auto poly=static_cast<PolygonObject*>(mesh);auto faces=poly->GetPolygonR();
      auto triangle=[&](Int32 ia,Int32 ib,Int32 ic){
       Vector a=toGrid(mg*xyz[ia],u),b1=toGrid(mg*xyz[ib],u),c=toGrid(mg*xyz[ic],u);
       Vector ab=b1-a,ac=c-a;
       float len=bv::maxf(float(ab.GetLength()),bv::maxf(float(ac.GetLength()),float((b1-c).GetLength())));
       int n=int(bv::clamp(std::ceil(len/(radius*.85f)),1,160));
       for(int j=0;j<=n;++j)for(int k=0;k<=n-j;++k)brush(a+ab*(Float(j)/n)+ac*(Float(k)/n));
      };
      for(int i=0;faces&&i<poly->GetPolygonCount();++i){
       auto f=faces[i];triangle(f.a,f.b,f.c);if(f.d!=f.c)triangle(f.a,f.c,f.d);
      }
     }else if(xyz)for(Int32 i=0;i<points->GetPointCount();++i)brush(toGrid(mg*xyz[i],u));
    }else if(!mode||mode==3)brush(toGrid(inv*op->GetMg().off,u));
   }
  }
  gather(op->GetDown(),inv,u,sim,count);
 }
}
class AddEmitter final:public CommandData{
public:
 Bool Execute(BaseDocument* doc,GeDialog*) override{
  AutoAlloc<AtomArray> selected;if(!selected)return false;
  doc->GetActiveObjects(*selected,GETACTIVEOBJECTFLAGS::CHILDREN);
  BaseTag* last=nullptr;doc->StartUndo();
  for(Int32 i=0;i<selected->GetCount();i++){
   auto obj=static_cast<BaseObject*>(selected->GetIndex(i));
   if(!obj||obj->GetType()==gridId||obj->GetType()==Oenvironment)continue;
   auto tag=obj->GetTag(tagId);
   if(!tag){
    tag=obj->MakeTag(tagId);if(!tag)continue;
    if(obj->GetType()==Onull)tag->GetDataInstance()->SetFloat(BVS_RADIUS,6);
    doc->AddUndo(UNDOTYPE::NEWOBJ,tag);
   }
   last=tag;
  }
  if(last)doc->SetActiveTag(last);
  doc->EndUndo();EventAdd();
  if(!last)MessageDialog("Selecciona la geometria, el emisor de particulas o un nulo."_s);
  return true;
 }
};
class SimulationWindow final:public GeDialog {
 bv::Solver* sim=nullptr;
 BaseFile* out=nullptr;
 AutoAlloc<BaseLink> link;
 Filename file;
 Int32 tick=0,warm=0,fps=0,n=0,sources=0;
 Bool paused=false,busy=false;
 BaseObject* active(){
  auto doc=GetActiveDocument();
  if(!link||!doc)return nullptr;
  auto node=link->GetLink(doc);
  return node&&node->GetType()==gridId?static_cast<BaseObject*>(node):nullptr;
 }
 void state(const String& text){
  SetString(120,text);
  Enable(101,!sim);Enable(102,!sim);Enable(103,!sim);Enable(104,sim!=nullptr);
  Enable(105,sim!=nullptr);SetString(104,paused?"Resume"_s:"Pause"_s);
 }
 void finish(Bool commit,const String& title){
  SetTimer(0);paused=false;
  Bool written=false;
  if(out){written=out->Close();BaseFile::Free(out);}
  DeleteObj(sim);
  auto grid=active();
  if(grid){
   auto node=grid->GetNodeData<Grid>();
   if(node){node->liveIndex=-1;DeleteObj(node->live);}
   if(commit&&written&&sources&&tick>0){
    auto doc=GetActiveDocument();doc->StartUndo();
    doc->AddUndo(UNDOTYPE::CHANGE,grid);grid->GetDataInstance()->SetFilename(BVG_CACHE,file);
    grid->Message(MSG_UPDATE);doc->EndUndo();
   }
  }
  if(commit&&!sources)state("No emission inside container. Check emitter."_s);
  else if(commit&&!written)state("Could not save cache."_s);
  else state(title);
  EventAdd();
 }
 void start(){
  auto doc=GetActiveDocument();if(!doc||!link)return;
  auto grid=gridIn(doc->GetFirstObject());
  if(!grid){state("Create a container first."_s);return;}
  if(!file.FileSelect(FILESELECTTYPE::ANYTHING,FILESELECT::SAVE,"Save new simulation cache"_s,"bvf"_s))return;
  if(GeFExist(file)){state("Choose a new file to keep the previous cache."_s);return;}
  link->SetLink(grid);
  auto b=grid->GetDataInstance();fps=doc->GetFps();warm=b->GetInt32(BVG_WARM);n=b->GetInt32(BVG_COUNT);
  if(n<1||n>1000||warm<0||warm>300){state("Invalid frame range."_s);return;}
  tick=-warm;sources=0;paused=false;
  auto node=grid->GetNodeData<Grid>();
  if(!node)return;
  sim=NewObjClear(bv::Solver);out=BaseFile::Alloc();
  if(!node->live)node->live=NewObjClear(bv::Frame);
  if(!sim||!node->live||!out||!out->Open(file,FILEOPEN::WRITE,FILEDIALOG::NONE)){
   finish(false,"Cannot start. Check disk and memory."_s);return;
  }
  sim->reset();state("Starting..."_s);SetTimer(30);
 }
public:
 Bool CreateLayout() override{
  SetTitle("BV Volume | Simulation Window"_s);
  GroupBorderSpace(12,12,12,12);
  AddStaticText(110,BFH_SCALEFIT,0,0,"BV VOLUME     /     CPU     64 x 112 x 64"_s,0);
  GroupBegin(111,BFH_SCALEFIT,2,0,String(),0);
  AddButton(101,BFH_SCALEFIT,150,26,"Create Container"_s);
  AddButton(102,BFH_SCALEFIT,150,26,"Add Emitter"_s);
  GroupEnd();
  AddSeparatorH(0);
  GroupBegin(112,BFH_SCALEFIT,3,0,String(),0);
  AddButton(103,BFH_SCALEFIT,140,30,"Start Simulation"_s);
  AddButton(104,BFH_SCALEFIT,86,30,"Pause"_s);
  AddButton(105,BFH_SCALEFIT,86,30,"Stop"_s);
  GroupEnd();
  AddStaticText(120,BFH_SCALEFIT,350,20,"Ready"_s,0);
  return true;
 }
 Bool InitValues() override{state("Ready   |   3.5 MiB per frame"_s);return true;}
 Bool Command(Int32 id,const BaseContainer&) override{
  if(busy)return true;
  if(id==101&&!sim)CallCommand(setupId);
  if(id==102&&!sim)CallCommand(emitId);
  if(id==103&&!sim)start();
  if(id==104&&sim){paused=!paused;state((paused?"Paused   |   "_s:"Running   |   "_s)+maxon::String::IntToString(tick));}
  if(id==105&&sim)finish(tick>0,"Stopped   |   "_s+maxon::String::IntToString(tick>0?tick:0)+" frames saved"_s);
  return true;
 }
 void Timer(const BaseContainer&) override{
  if(busy||!sim)return;
  auto grid=active();auto doc=GetActiveDocument();
  if(!grid||!doc||fps!=doc->GetFps()){finish(false,"Document changed. Simulation stopped."_s);return;}
  if(paused)return;
  busy=true;
  StopAllThreads();
  Int32 frame=tick<0?0:tick;
  doc->SetTime(BaseTime(frame,fps));
  if(!doc->ExecutePasses(nullptr,true,true,true,BUILDFLAGS::NONE)||active()!=grid){
   busy=false;finish(false,"Scene evaluation stopped."_s);return;
  }
  auto b=grid->GetDataInstance();auto node=grid->GetNodeData<Grid>();
  if(!node||!node->live){busy=false;finish(false,"Container changed."_s);return;}
  bv::Settings s={float(b->GetFloat(BVG_LIFT)),float(b->GetFloat(BVG_WIND)),
      float(b->GetFloat(BVG_TURB)),float(b->GetFloat(BVG_COOL)),float(b->GetFloat(BVG_LOSS))};
  s.iterations=b->GetInt32(BVG_ITERS);if(s.iterations<2||s.iterations>60)s.iterations=12;
  s.windZ=float(b->GetFloat(BVG_WINDZ));s.curl=float(b->GetFloat(BVG_CURL));
  s.ignite=float(b->GetFloat(BVG_IGNITE));s.rate=float(b->GetFloat(BVG_RATE));
  s.heat=float(b->GetFloat(BVG_HEAT));s.soot=float(b->GetFloat(BVG_SOOT));
  sim->clearSources();gather(doc->GetFirstObject(),~grid->GetMg(),units(b),*sim,sources);
  sim->advance(tick+warm,s);sim->snapshot(*node->live);node->liveIndex=frame;
  if(tick>=0&&!out->WriteBytes(node->live,Int(frameBytes))){
   busy=false;finish(false,"Write failed. Check disk space."_s);return;
  }
  grid->SetDirty(DIRTYFLAGS::DATA);
  SetString(120,(tick<0?"Pre-roll   "_s:"Frame   "_s)+maxon::String::IntToString(tick<0?warm+tick+1:tick+1)+" / "_s+maxon::String::IntToString(tick<0?warm:n));
  ++tick;busy=false;
  if(tick>=n)finish(true,"Cache complete   |   "_s+maxon::String::IntToString(n)+" frames"_s);
  else EventAdd();
 }
 void DestroyWindow() override{if(sim)finish(tick>0,"Stopped"_s);}
 ~SimulationWindow() override{if(out)BaseFile::Free(out);DeleteObj(sim);}
};
class Bake final:public CommandData {
 SimulationWindow dlg;
public:
 Bool Execute(BaseDocument*,GeDialog*) override{return dlg.Open(DLG_TYPE::ASYNC,bakeId,-1,-1,390,145);}
 Bool RestoreLayout(void* secret) override{return dlg.RestoreLayout(bakeId,0,secret);}
};
class Setup final:public CommandData{
 Bool includeSource;
public:
 explicit Setup(Bool withSource=false):includeSource(withSource){}
 Bool Execute(BaseDocument* doc,GeDialog*) override{
  if(gridIn(doc->GetFirstObject())){MessageDialog("Esta version admite un contenedor por escena."_s);return false;}
  auto grid=BaseObject::Alloc(gridId);auto env=BaseObject::Alloc(Oenvironment);
  auto src=includeSource?BaseObject::Alloc(Onull):nullptr;auto mat=BaseMaterial::Alloc(matId);
  auto texture=env?static_cast<TextureTag*>(env->MakeTag(Ttexture)):nullptr;
  if(!grid||!env||!mat||!texture||(includeSource&&(!src||!src->MakeTag(tagId)))){
   BaseObject::Free(grid);BaseObject::Free(env);BaseObject::Free(src);BaseMaterial::Free(mat);return false;
  }
  grid->SetName("BV Container"_s);env->SetName("BV Volume | Standard"_s);
  mat->SetName("BV Smoke and Fire"_s);if(src){src->GetTag(tagId)->GetDataInstance()->SetFloat(BVS_RADIUS,8);src->SetName("BV Emitter"_s);src->SetRelPos(Vector(0,25,0));
  src->InsertUnder(grid);}
  doc->StartUndo();doc->InsertMaterial(mat);doc->AddUndo(UNDOTYPE::NEWOBJ,mat);
  texture->SetMaterial(mat);doc->InsertObject(env,nullptr,nullptr);doc->AddUndo(UNDOTYPE::NEWOBJ,env);
  doc->InsertObject(grid,nullptr,nullptr);doc->AddUndo(UNDOTYPE::NEWOBJ,grid);
  doc->SetActiveObject(grid);doc->EndUndo();EventAdd();return true;
 }
};
class Demo final:public CommandData{
public:
 Bool Execute(BaseDocument*,GeDialog*) override{
  const Filename sample=GeGetPluginResourcePath()+Filename("demo.bvf"_s);
  if(!GeFExist(sample)){MessageDialog("Falta res/demo.bvf en BV Volume."_s);return false;}
  auto doc=BaseDocument::Alloc();
  if(!doc)return false;
  auto rd=doc->GetActiveRenderData();
  if(!rd){BaseDocument::Free(doc);return false;}
  auto rc=rd->GetDataInstance();
  rc->SetInt32(RDATA_RENDERENGINE,RDATA_RENDERENGINE_STANDARD);
  rc->SetFloat(RDATA_XRES,640.0);rc->SetFloat(RDATA_YRES,832.0);
  rc->SetFloat(RDATA_FILMASPECT,640.0/832.0);
  rc->SetInt32(RDATA_FRAMESEQUENCE,RDATA_FRAMESEQUENCE_CURRENTFRAME);
  rc->SetBool(RDATA_OPTION_TRANSPARENCY,true);
  rc->SetInt32(RDATA_RAYDEPTH,12);
  auto cam=BaseObject::Alloc(Ocamera);
  if(!cam){BaseDocument::Free(doc);return false;}
  cam->SetName("BV | Camara frontal"_s);cam->SetRelPos(Vector(0,164,-365));
  doc->InsertObject(cam,nullptr,nullptr);
  doc->ForceCreateBaseDraw();
  Setup setup(true);
  if(!setup.Execute(doc,nullptr)){BaseDocument::Free(doc);return false;}
  auto grid=gridIn(doc->GetFirstObject());
  if(!grid){BaseDocument::Free(doc);return false;}
  grid->GetDataInstance()->SetFilename(BVG_CACHE,sample);
  grid->Message(MSG_UPDATE);
  InsertBaseDocument(doc);
  if(auto draw=doc->GetActiveBaseDraw())draw->SetSceneCamera(cam);
  EventAdd();return true;
 }
};
}
Bool PluginStart(){
 return RegisterObjectPlugin(gridId,"BV Container"_s,0,Grid::Alloc,"Obvgrid"_s,nullptr,0)
 && RegisterTagPlugin(tagId,"BV Emitter"_s,TAG_VISIBLE,Source::Alloc,"Tbvsource"_s,nullptr,0)
 && RegisterMaterialPlugin(matId,"BV Volume"_s,0,Volume::Alloc,"Mbvvolume"_s,0)
 && RegisterCommandPlugin(setupId,"BV | Create Container"_s,0,nullptr,"Contenedor y material"_s,NewObjClear(Setup))
 && RegisterCommandPlugin(demoId,"BV | Prueba Estandar"_s,0,nullptr,"Nueva escena de prueba"_s,NewObjClear(Demo))
 && RegisterCommandPlugin(emitId,"BV | Add Emitter"_s,0,nullptr,"Asignar a la seleccion"_s,NewObjClear(AddEmitter))
 && RegisterCommandPlugin(bakeId,"BV | Simulation Window"_s,0,nullptr,"Calcular cache 3D"_s,NewObjClear(Bake));
}
void PluginEnd(){}
Bool PluginMessage(Int32 id,void*){
 if(id==C4DPL_INIT_SYS)return g_resource.Init();
 return false;
}
}
