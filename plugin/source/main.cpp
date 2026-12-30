#include "c4d.h"
#include "volume.h"
#include "obvgrid.h"
#include "tbvsource.h"
#include "mbvvolume.h"

static_assert(API_VERSION == 2025100, "BV Volume requires the Cinema 4D 2025.1 SDK");
namespace cinema {
namespace {
// Development IDs. Obtain assigned IDs before public redistribution.
constexpr Int32 gridId=1069581, tagId=1069582, matId=1069583, setupId=1069584, bakeId=1069585, demoId=1069586;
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
class Grid final:public ObjectData {
public:
 static NodeData* Alloc(){return NewObjClear(Grid);}
 Bool Init(GeListNode* node,Bool clone) override {
  if(clone)return true;
  auto b=static_cast<BaseObject*>(node)->GetDataInstance();
  b->SetFloat(BVG_WIDTH,200);b->SetInt32(BVG_COUNT,48);b->SetInt32(BVG_WARM,36);
  b->SetFloat(BVG_LIFT,1);b->SetFloat(BVG_TURB,1);b->SetFloat(BVG_WIND,0);
  b->SetFloat(BVG_COOL,.035);b->SetFloat(BVG_LOSS,.012);b->SetBool(BVG_SHOW,true);
  return true;
 }
 void GetDimension(const BaseObject* op,Vector* mp,Vector* rad) const override

 {
  Float u=unitOf(op->GetDataInstance());*mp=Vector(0,56*u,0);*rad=Vector(32*u,56*u,32*u);
 }
 DRAWRESULT Draw(BaseObject* op,DRAWPASS pass,BaseDraw* bd,BaseDrawHelp*) override {
  if(pass!=DRAWPASS::OBJECT)return DRAWRESULT::SKIP;
  auto bc=op->GetDataInstance();Float u=unitOf(bc);
  bd->SetMatrix_Matrix(op,op->GetMg());bd->SetPen(Vector(.1,.68,.9));
  Vector corners[8];
  for(int i=0;i<8;i++)corners[i]=Vector((i&1)?32:-32,(i&2)?112:0,(i&4)?32:-32)*u;
  for(int i=0;i<8;i++)for(int j=1;j<=4;j*=2)if(!(i&j))bd->DrawLine(corners[i],corners[i|j],0);
  auto doc=op->GetDocument();
  if(!doc||!bc->GetBool(BVG_SHOW))return DRAWRESULT::OK;
  Filename path=bc->GetFilename(BVG_CACHE);
  if(!path.IsPopulated())return DRAWRESULT::OK;
  auto frame=NewObjClear(bv::Frame);if(!frame)return DRAWRESULT::OK;
  if(loadFrame(path,doc->GetTime().GetFrame(doc->GetFps()),*frame)){
   for(int y=1;y<bv::H;y+=3)for(int z=1;z<bv::W;z+=3)for(int x=1;x<bv::W;x+=3){
    const auto& v=frame->v[x+y*bv::S+z*bv::W];
    if(v.d+v.t<.025f)continue;
    bd->SetPen(v.t>.14f?Vector(1,.34,.04):Vector(.55,.65,.72));
    bd->DrawHandle(Vector(x-31.5,y+.5,z-31.5)*u,DRAWHANDLE::SMALL,0);
   }
  }
  DeleteObj(frame);return DRAWRESULT::OK;
 }
};
class Source final:public TagData {
public:
 static NodeData* Alloc(){return NewObjClear(Source);}
 Bool Init(GeListNode* node,Bool clone) override {
  if(clone)return true;
  auto b=static_cast<BaseTag*>(node)->GetDataInstance();
  b->SetBool(BVS_ON,true);b->SetFloat(BVS_RADIUS,6);
  b->SetFloat(BVS_DENSITY,.85);b->SetFloat(BVS_HEAT,1.4);
  return true;
 }
};
class Volume final:public MaterialData {
 bv::Frame* data=nullptr;
 bv::Shade shade;
 Matrix inv;
 Float u=1;
 bv::Pixel trace(VolumeData* vd) const{
  if(!data||!vd->ray)return {0,0,0,1};
  const Vector a=inv*Vector(vd->ray->p),v=Vector(vd->ray->v);
  const Vector b=(inv*v)-inv.off;
  const double o[3]={a.x/u+31.5,a.y/u-.5,a.z/u+31.5};
  const double d[3]={b.x/u,b.y/u,b.z/u};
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
  inv=~obj->GetMg();u=unitOf(bc);
  shade={float(mb->GetFloat(BVM_DENSITY)),float(mb->GetFloat(BVM_FIRE)),float(mb->GetFloat(BVM_STEP))};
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

void gather(BaseObject* op,const Matrix& inv,Float u,bv::Solver& sim,Int32& count){
 for(;op;op=op->GetNext()){
  auto tag=op->GetTag(tagId);
  if(tag&&tag->GetDataInstance()->GetBool(BVS_ON)){
   auto b=tag->GetDataInstance();
   auto emit=[&](const Vector& position){
    Vector v=(inv*position)/u;
    sim.emit(float(v.x+31.5),float(v.y-.5),float(v.z+31.5),
     float(b->GetFloat(BVS_RADIUS)),float(b->GetFloat(BVS_DENSITY)),float(b->GetFloat(BVS_HEAT)));
    ++count;
   };
   if(op->GetType()==Oparticle){
    auto po=static_cast<ParticleObject*>(op);auto pt=static_cast<ParticleTag*>(op->GetTag(Tparticle));
    if(pt)for(Int32 i=0;i<po->GetParticleCount();++i){
     auto p=po->GetParticleR(pt,i);
     if(p&&(p->bits&PARTICLEFLAGS::ALIVE)==PARTICLEFLAGS::ALIVE)emit(p->off);
    }
   }else if(b->GetBool(BVS_VERTICES)&&op->IsInstanceOf(Opoint)){
    auto deform=op->GetDeformCache();
    auto points=static_cast<PointObject*>((deform&&deform->IsInstanceOf(Opoint))?deform:op);
    const auto xyz=points->GetPointR();auto mg=op->GetMg();
    if(xyz)for(Int32 i=0;i<points->GetPointCount();++i)emit(mg*xyz[i]);
   }else emit(op->GetMg().off);
  }
  gather(op->GetDown(),inv,u,sim,count);
 }
}
class Bake final:public CommandData {
public:
 Bool Execute(BaseDocument* doc,GeDialog*) override{
  auto grid=gridIn(doc->GetFirstObject());
  if(!grid){MessageDialog("Primero crea el contenedor BV."_s);return false;}
  Filename file;
  if(!file.FileSelect(FILESELECTTYPE::ANYTHING,FILESELECT::SAVE,"Nueva cache BVF"_s,"bvf"_s))return false;
  if(GeFExist(file)){MessageDialog("Elige otro nombre para conservar la cache anterior."_s);return false;}
  AutoAlloc<BaseFile> out;
  if(!out||!out->Open(file,FILEOPEN::WRITE,FILEDIALOG::NONE))return false;
  auto sim=NewObjClear(bv::Solver);auto frame=NewObjClear(bv::Frame);
  if(!sim||!frame){DeleteObj(sim);DeleteObj(frame);return false;}
  sim->reset();
  auto b=grid->GetDataInstance();
  const Int32 n=b->GetInt32(BVG_COUNT),warm=b->GetInt32(BVG_WARM);
  auto saved=doc->GetTime();const Int32 fps=doc->GetFps();
  Bool ok=n>0&&n<=1000&&warm>=0&&warm<=300;Int32 sources=0;
  StopAllThreads();
  for(Int32 i=-warm;ok&&i<n;++i){
   BaseContainer keys;
   if(GetInputState(BFM_INPUT_KEYBOARD,KEY_ESC,keys)&&keys.GetInt32(BFM_INPUT_VALUE)){ok=false;break;}
   if(i==-warm||i>0){
    doc->SetTime(BaseTime(i<0?0:i,fps));
    if(!doc->ExecutePasses(nullptr,true,true,true,BUILDFLAGS::NONE)){ok=false;break;}
   }
   b=grid->GetDataInstance();
   bv::Settings s={float(b->GetFloat(BVG_LIFT)),float(b->GetFloat(BVG_WIND)),
      float(b->GetFloat(BVG_TURB)),float(b->GetFloat(BVG_COOL)),float(b->GetFloat(BVG_LOSS))};
   sim->clearSources();gather(doc->GetFirstObject(),~grid->GetMg(),unitOf(b),*sim,sources);
   sim->advance(i+warm,s);
   if(i>=0){sim->snapshot(*frame);ok=out->WriteBytes(frame,Int(frameBytes));}
   StatusSetBar(100*(i+warm+1)/(n+warm));
  }
  ok=out->Close()&&ok&&sources>0;
  DeleteObj(frame);DeleteObj(sim);StatusClear();
  doc->SetTime(saved);doc->ExecutePasses(nullptr,true,true,true,BUILDFLAGS::NONE);
  if(ok){
   doc->StartUndo();doc->AddUndo(UNDOTYPE::CHANGE,grid);
   grid->GetDataInstance()->SetFilename(BVG_CACHE,file);grid->Message(MSG_UPDATE);doc->EndUndo();
  }else MessageDialog("Cache incompleta. Revisa los emisores, el espacio y la ruta."_s);
  EventAdd();return ok;
 }
};
class Setup final:public CommandData{
public:
 Bool Execute(BaseDocument* doc,GeDialog*) override{
  if(gridIn(doc->GetFirstObject())){MessageDialog("Esta version admite un contenedor por escena."_s);return false;}
  auto grid=BaseObject::Alloc(gridId);auto env=BaseObject::Alloc(Oenvironment);
  auto src=BaseObject::Alloc(Onull);auto mat=BaseMaterial::Alloc(matId);
  auto texture=env?static_cast<TextureTag*>(env->MakeTag(Ttexture)):nullptr;
  if(!grid||!env||!src||!mat||!texture||!src->MakeTag(tagId)){
   BaseObject::Free(grid);BaseObject::Free(env);BaseObject::Free(src);BaseMaterial::Free(mat);return false;
  }
  grid->SetName("BV Container"_s);env->SetName("BV Volume | Standard"_s);
  mat->SetName("BV Smoke and Fire"_s);src->SetName("BV Emitter"_s);src->SetRelPos(Vector(0,25,0));
  src->InsertUnder(grid);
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
  Setup setup;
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
 && RegisterCommandPlugin(setupId,"BV | Crear sistema"_s,0,nullptr,"Contenedor y material"_s,NewObjClear(Setup))
 && RegisterCommandPlugin(demoId,"BV | Prueba Estandar"_s,0,nullptr,"Nueva escena de prueba"_s,NewObjClear(Demo))
 && RegisterCommandPlugin(bakeId,"BV | Simular"_s,0,nullptr,"Calcular cache 3D"_s,NewObjClear(Bake));
}
void PluginEnd(){}
Bool PluginMessage(Int32 id,void*){
 if(id==C4DPL_INIT_SYS)return g_resource.Init();
 return false;
}
}
