#include "volume.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstring>
#include <cstdio>
#include <new>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")
namespace bv {
namespace {
constexpr char program[]=R"BV(
cbuffer Grid : register(b0) {
 uint width, stride, x0, y0;
 uint z0, x1, y1, z1;
};
Buffer<float> divergence : register(t0);
Buffer<float> prev : register(t1);
RWBuffer<float> result : register(u0);
[numthreads(8,4,8)]
void iterate(uint3 threadId:SV_DispatchThreadID){
 uint x=threadId.x+x0, y=threadId.y+y0, z=threadId.z+z0;
 if(x>=x1 || y>=y1 || z>=z1)return;
 uint i=x+z*width+y*stride;
 float d=divergence[i];
 if(d< -1e12){result[i]=0;return;}
 uint blocked=0;
 blocked+=divergence[i+1]< -1e12?1:0;
 blocked+=divergence[i-1]< -1e12?1:0;
 blocked+=divergence[i+width]< -1e12?1:0;
 blocked+=divergence[i-width]< -1e12?1:0;
 blocked+=divergence[i+stride]< -1e12?1:0;
 blocked+=divergence[i-stride]< -1e12?1:0;
 result[i]=blocked==6?0:(d+prev[i+1]+prev[i-1]+prev[i+stride]+prev[i-stride]+prev[i+width]+prev[i-width])/(6-blocked);
}
)BV";
template<class T>void release(T*& ptr){if(ptr){ptr->Release();ptr=nullptr;}}
struct Compute{
 Shape g;
 ID3D11Device* device=nullptr;
 ID3D11DeviceContext* ctx=nullptr;
 ID3D11ComputeShader* shader=nullptr;
 ID3D11Buffer* buffers[3]{};
 ID3D11ShaderResourceView* read[3]{};
 ID3D11UnorderedAccessView* write[2]{};
 ID3D11Buffer* stage=nullptr;
 ID3D11Buffer* constants=nullptr;
 ~Compute(){
  if(ctx)ctx->ClearState();
  for(auto& v:write)release(v);
  for(auto& v:read)release(v);
  for(auto& v:buffers)release(v);
  release(stage);release(constants);release(shader);release(ctx);release(device);
 }
 bool setup(Shape grid,bool test){
  g=grid;
  const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
  HRESULT hr=D3D11CreateDevice(nullptr,test?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,D3D11_SDK_VERSION,&device,nullptr,&ctx);
  if(FAILED(hr))return false;
  ID3DBlob* code=nullptr;ID3DBlob* errors=nullptr;
  hr=D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"iterate","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
  if(test&&errors)std::fprintf(stderr,"%s",static_cast<const char*>(errors->GetBufferPointer()));
  release(errors);
  if(FAILED(hr)){release(code);return false;}
  hr=device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader);
  release(code);if(FAILED(hr))return false;
  D3D11_BUFFER_DESC d{};d.ByteWidth=UINT(g.count()*sizeof(float));d.Usage=D3D11_USAGE_DEFAULT;
  for(int i=0;i<3;i++){
   d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
   if(i<2)d.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;
   if(FAILED(device->CreateBuffer(&d,nullptr,&buffers[i])))return false;
   D3D11_SHADER_RESOURCE_VIEW_DESC sr{};sr.Format=DXGI_FORMAT_R32_FLOAT;
   sr.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;sr.Buffer.NumElements=UINT(g.count());
   if(FAILED(device->CreateShaderResourceView(buffers[i],&sr,&read[i])))return false;
   if(i==2)continue;
   D3D11_UNORDERED_ACCESS_VIEW_DESC wr{};wr.Format=DXGI_FORMAT_R32_FLOAT;
   wr.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;wr.Buffer.NumElements=UINT(g.count());
   if(FAILED(device->CreateUnorderedAccessView(buffers[i],&wr,&write[i])))return false;
  }
  d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  if(FAILED(device->CreateBuffer(&d,nullptr,&stage)))return false;
  d={};d.ByteWidth=32;d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
  return SUCCEEDED(device->CreateBuffer(&d,nullptr,&constants));
 }
 bool run(const float* div,float* out,int passes,Region box){
  const int config[]={g.w,g.stride(),box.x0,box.y0,box.z0,box.x1,box.y1,box.z1};
  const float zero[4]={};
  ctx->UpdateSubresource(constants,0,nullptr,config,0,0);
  ctx->UpdateSubresource(buffers[2],0,nullptr,div,0,0);
  for(auto v:write)ctx->ClearUnorderedAccessViewFloat(v,zero);
  ctx->CSSetShader(shader,nullptr,0);ctx->CSSetConstantBuffers(0,1,&constants);
  ctx->CSSetShaderResources(0,1,&read[2]);
  ID3D11UnorderedAccessView* noWrite=nullptr;ID3D11ShaderResourceView* noRead=nullptr;
  for(int k=0;k<passes;k++){
   ctx->CSSetShaderResources(1,1,&read[k%2]);
   ctx->CSSetUnorderedAccessViews(0,1,&write[1-k%2],nullptr);
   ctx->Dispatch((box.x1-box.x0+7)/8,(box.y1-box.y0+3)/4,(box.z1-box.z0+7)/8);
   ctx->CSSetUnorderedAccessViews(0,1,&noWrite,nullptr);
   ctx->CSSetShaderResources(1,1,&noRead);
  }
  ctx->CSSetShaderResources(0,1,&noRead);
  ctx->CopyResource(stage,buffers[passes%2]);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if(FAILED(ctx->Map(stage,0,D3D11_MAP_READ,0,&mapped)))return false;
  std::memcpy(out,mapped.pData,g.count()*sizeof(float));ctx->Unmap(stage,0);
  return SUCCEEDED(device->GetDeviceRemovedReason());
 }
};
}
bool PressureDevice::init(Shape g,bool test){
 close();auto ptr=new(std::nothrow) Compute;
 if(!ptr||!ptr->setup(g,test)){delete ptr;return false;}
 impl=ptr;return true;
}
void PressureDevice::close(){delete static_cast<Compute*>(impl);impl=nullptr;}
bool PressureDevice::solve(const float* d,float* q,int n,Region r){return impl&&static_cast<Compute*>(impl)->run(d,q,n,r);}
}
#else
namespace bv {
bool PressureDevice::init(Shape,bool){return false;}
void PressureDevice::close(){}
bool PressureDevice::solve(const float*,float*,int,Region){return false;}
}
#endif
