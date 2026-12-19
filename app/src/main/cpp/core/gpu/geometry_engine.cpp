#include "geometry_engine.h"
#include "../memory/ds_memory_map.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace dsdou::gpu {
namespace {
float signed20_12(uint32_t value){
 return static_cast<float>(static_cast<int32_t>(value))/4096.0f;
}
int16_t signed16(uint32_t value){return static_cast<int16_t>(value&0xFFFFu);}
uint32_t packColor(uint16_t raw,uint8_t alpha){
 const unsigned r=raw&31u,g=(raw>>5)&31u,b=(raw>>10)&31u;
 return (uint32_t(alpha)<<24)|((r<<3|r>>2)<<16)|((g<<3|g>>2)<<8)|(b<<3|b>>2);
}
float edge(float ax,float ay,float bx,float by,float px,float py){
 return (px-ax)*(by-ay)-(py-ay)*(bx-ax);
}
}

GeometryEngine::Matrix GeometryEngine::identity(){
 Matrix m{};m[0]=m[5]=m[10]=m[15]=1.0f;return m;
}
GeometryEngine::GeometryEngine(){reset();}
void GeometryEngine::reset(){
 projection_=position_=vector_=texture_=identity();
 projectionStack_.clear();positionStack_.clear();vectorStack_.clear();textureStack_.clear();unsupportedTextureSeen_=unsupportedFeatureSeen_=false;
 matrixMode_=primitiveMode_=0;currentColor_=0xFFFFFFFFu;
 polygonAttributes_=(31u<<16)|(1u<<6)|(1u<<7);
 textureParam_=paletteBase_=0;viewport_=0xBFFF0000u;
 texS_=texT_=0;insidePrimitive_=unsupported_=stackError_=false;
 primitiveVertices_.clear();triangles_.clear();completedTriangles_.clear();swapReady_=false;queuedCommands_.clear();
 pendingCommand_=portPendingCommand_=0;pendingCount_=portPendingCount_=0;
 pendingParameters_.clear();portParameters_.clear();
}
int GeometryEngine::parameterCount(uint8_t c){
 switch(c){
  case 0x00:case 0x11:case 0x15:case 0x41:return 0;
  case 0x10:case 0x12:case 0x13:case 0x14:case 0x20:case 0x21:case 0x22:
  case 0x24:case 0x25:case 0x26:case 0x27:case 0x28:case 0x29:case 0x2A:
  case 0x2B:case 0x30:case 0x31:case 0x32:case 0x33:case 0x40:case 0x50:
  case 0x60:case 0x72:return 1;
  case 0x23:return 2;
  case 0x1B:case 0x1C:case 0x71:return 3;
  case 0x16:case 0x18:return 16;
  case 0x17:case 0x19:return 12;
  case 0x1A:return 9;
  case 0x34:return 32;
  case 0x70:return 3;
  default:return -1;
 }
}
GeometryEngine::Matrix* GeometryEngine::currentMatrix(){
 if(matrixMode_==0)return &projection_;
 if(matrixMode_==3)return &texture_;
 return &position_;
}
const GeometryEngine::Matrix& GeometryEngine::positionMatrix()const{return position_;}
const GeometryEngine::Matrix& GeometryEngine::projectionMatrix()const{return projection_;}
float GeometryEngine::fixed20_12(uint32_t value){return signed20_12(value);}
GeometryEngine::Matrix GeometryEngine::multiply(const Matrix&a,const Matrix&b){
 Matrix out{};
 for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c)
  for(unsigned k=0;k<4;++k)out[r*4+c]+=a[r*4+k]*b[k*4+c];
 return out;
}
void GeometryEngine::pumpCommands(){
 while(pendingCount_==0&&!queuedCommands_.empty()){
  const uint8_t command=queuedCommands_.front();queuedCommands_.pop_front();
  if(command==0)continue;
  const int count=parameterCount(command);
  if(count<0)continue; // Invalid packed command IDs are hardware NOP padding.
  if(count==0){dispatch(command,{});continue;}
  pendingCommand_=command;pendingCount_=unsigned(count);pendingParameters_.clear();
 }
}
bool GeometryEngine::writeFifo(uint32_t word){
 if(pendingCount_){
  pendingParameters_.push_back(word);
  if(--pendingCount_==0){
   dispatch(pendingCommand_,pendingParameters_);
   pendingCommand_=0;pendingParameters_.clear();pumpCommands();
  }
  return true;
 }
 if(queuedCommands_.size()>252u)return false;
 for(unsigned i=0;i<4;++i)queuedCommands_.push_back(uint8_t(word>>(i*8u)));
 pumpCommands();return true;
}
bool GeometryEngine::writePort(uint8_t command,uint32_t parameter){
 const int count=parameterCount(command);
 if(count<0){unsupported_=true;return false;}
 if(count==0)return dispatch(command,{});
 if(portPendingCount_&&portPendingCommand_!=command){unsupported_=true;portPendingCount_=0;portParameters_.clear();}
 if(!portPendingCount_){portPendingCommand_=command;portPendingCount_=unsigned(count);portParameters_.clear();}
 portParameters_.push_back(parameter);
 if(--portPendingCount_==0){
  const bool ok=dispatch(command,portParameters_);
  portPendingCommand_=0;portParameters_.clear();return ok;
 }
 return true;
}
bool GeometryEngine::dispatch(uint8_t command,const std::vector<uint32_t>& p){
 auto value=[&](unsigned i){return i<p.size()?p[i]:0u;};
 auto loadMatrix=[&](const Matrix&m){*currentMatrix()=m;if(matrixMode_==2)vector_=m;};
 auto multiplyCurrent=[&](const Matrix&m,bool vectorToo=true){
  *currentMatrix()=multiply(m,*currentMatrix());
  if(vectorToo&&matrixMode_==2)vector_=multiply(m,vector_);
 };
 auto matrix4x3=[&](){
  Matrix m{};
  for(unsigned r=0;r<3;++r)for(unsigned col=0;col<3;++col)m[r*4+col]=fixed20_12(value(r*3+col));
  m[3]=m[7]=m[11]=0.0f;
  for(unsigned col=0;col<3;++col)m[12+col]=fixed20_12(value(9+col));
  m[15]=1.0f;return m;
 };
 auto matrix3x3=[&](){
  Matrix m=identity();
  for(unsigned r=0;r<3;++r)for(unsigned col=0;col<3;++col)m[r*4+col]=fixed20_12(value(r*3+col));
  return m;
 };
 switch(command){
  case 0x10:matrixMode_=uint8_t(value(0)&3u);return true;
  case 0x11:{
   if(matrixMode_==0){if(projectionStack_.size()>=1u){stackError_=true;return true;}projectionStack_.push_back(projection_);}
   else if(matrixMode_==3){if(textureStack_.size()>=1u){stackError_=true;return true;}textureStack_.push_back(texture_);}
   else{
    if(positionStack_.size()>=31u||vectorStack_.size()>=31u){stackError_=true;return true;}
    positionStack_.push_back(position_);vectorStack_.push_back(vector_);
   }
   return true;
  }
  case 0x12:{
   int offset=int(value(0)&0x3Fu);if(offset&0x20)offset-=0x40;
   if(offset<=0){stackError_=true;return true;}
   if(matrixMode_==0){
    if(unsigned(offset)>projectionStack_.size()){stackError_=true;return true;}
    projection_=projectionStack_.back();projectionStack_.pop_back();
    for(int i=1;i<offset;++i){if(projectionStack_.empty()){stackError_=true;break;}projection_=projectionStack_.back();projectionStack_.pop_back();}
   }else if(matrixMode_==3){
    if(unsigned(offset)>textureStack_.size()){stackError_=true;return true;}
    texture_=textureStack_.back();textureStack_.pop_back();
    for(int i=1;i<offset;++i){if(textureStack_.empty()){stackError_=true;break;}texture_=textureStack_.back();textureStack_.pop_back();}
   }else{
    if(unsigned(offset)>positionStack_.size()||unsigned(offset)>vectorStack_.size()){stackError_=true;return true;}
    position_=positionStack_.back();positionStack_.pop_back();
    vector_=vectorStack_.back();vectorStack_.pop_back();
    for(int i=1;i<offset;++i){
     if(positionStack_.empty()||vectorStack_.empty()){stackError_=true;break;}
     position_=positionStack_.back();positionStack_.pop_back();
     vector_=vectorStack_.back();vectorStack_.pop_back();
    }
   }
   return true;
  }
  case 0x15:loadMatrix(identity());return true;
  case 0x16:{
   Matrix m{};for(unsigned i=0;i<16;++i)m[i]=fixed20_12(value(i));
   loadMatrix(m);return true;
  }
  case 0x17:loadMatrix(matrix4x3());return true;
  case 0x18:{
   Matrix m{};for(unsigned i=0;i<16;++i)m[i]=fixed20_12(value(i));
   multiplyCurrent(m);return true;
  }
  case 0x19:multiplyCurrent(matrix4x3());return true;
  case 0x1A:multiplyCurrent(matrix3x3());return true;
  case 0x1B:{
   Matrix m=identity();m[0]=fixed20_12(value(0));m[5]=fixed20_12(value(1));m[10]=fixed20_12(value(2));
   multiplyCurrent(m,false);return true;
  }
  case 0x1C:{
   Matrix m=identity();m[3]=fixed20_12(value(0));m[7]=fixed20_12(value(1));m[11]=fixed20_12(value(2));
   multiplyCurrent(m);return true;
  }
  case 0x20:currentColor_=packColor(uint16_t(value(0)),255);return true;
  case 0x22:texS_=float(static_cast<int16_t>(value(0)&0xFFFFu))/16.0f;texT_=float(static_cast<int16_t>(value(0)>>16))/16.0f;return true;
  case 0x23:addVertex(signed16(value(0)),signed16(value(0)>>16),signed16(value(1)));return true;
  case 0x29:
   polygonAttributes_=value(0);
   if(((polygonAttributes_>>4)&3u)!=0u||(polygonAttributes_&(1u<<15)))unsupportedFeatureSeen_=true;
   return true;
  case 0x2A:textureParam_=value(0);return true;
  case 0x2B:paletteBase_=value(0)&0x1FFFu;return true;
  case 0x40:primitiveMode_=uint8_t(value(0)&3u);insidePrimitive_=true;primitiveVertices_.clear();return true;
  case 0x41:insidePrimitive_=false;primitiveVertices_.clear();return true;
  case 0x50:
   if(value(0)&2u)unsupportedFeatureSeen_=true;
   completedTriangles_=std::move(triangles_);triangles_.clear();swapReady_=true;return true;
  case 0x60:viewport_=value(0);return true;
  default:unsupported_=true;return true;
 }
}
void GeometryEngine::addVertex(int16_t x,int16_t y,int16_t z){
 if(!insidePrimitive_){unsupported_=true;return;}
 const float v[4]={float(x)/16.0f,float(y)/16.0f,float(z)/16.0f,1.0f};
 float world[4]{},clip[4]{};
 const Matrix&pos=positionMatrix();const Matrix&proj=projectionMatrix();
 for(unsigned r=0;r<4;++r)for(unsigned k=0;k<4;++k)world[r]+=pos[r*4+k]*v[k];
 for(unsigned r=0;r<4;++r)for(unsigned k=0;k<4;++k)clip[r]+=proj[r*4+k]*world[k];
 Vertex out;out.x=clip[0];out.y=clip[1];out.z=clip[2];out.w=clip[3];out.s=texS_;out.t=texT_;out.color=currentColor_;
 primitiveVertices_.push_back(out);assemblePrimitive();
}
void GeometryEngine::emitTriangle(const Vertex&a,const Vertex&b,const Vertex&c){
 triangles_.push_back({a,b,c,polygonAttributes_,textureParam_,paletteBase_});
}
void GeometryEngine::assemblePrimitive(){
 const std::size_t n=primitiveVertices_.size();
 if(primitiveMode_==0&&n>=3){emitTriangle(primitiveVertices_[n-3],primitiveVertices_[n-2],primitiveVertices_[n-1]);primitiveVertices_.clear();}
 else if(primitiveMode_==1&&n==4){emitTriangle(primitiveVertices_[0],primitiveVertices_[1],primitiveVertices_[2]);emitTriangle(primitiveVertices_[0],primitiveVertices_[2],primitiveVertices_[3]);primitiveVertices_.clear();}
 else if(primitiveMode_==2&&n>=3){
  if(n&1u)emitTriangle(primitiveVertices_[n-3],primitiveVertices_[n-2],primitiveVertices_[n-1]);
  else emitTriangle(primitiveVertices_[n-2],primitiveVertices_[n-3],primitiveVertices_[n-1]);
 }
 else if(primitiveMode_==3&&n>=4&&!(n&1u)){
  emitTriangle(primitiveVertices_[n-4],primitiveVertices_[n-3],primitiveVertices_[n-1]);
  emitTriangle(primitiveVertices_[n-4],primitiveVertices_[n-1],primitiveVertices_[n-2]);
 }
}
uint32_t GeometryEngine::readStatus()const{
 uint32_t value=stackError_?(1u<<15):0u;
 const unsigned count=unsigned(std::min<std::size_t>(queuedCommands_.size()+pendingCount_,0x7FFu));
 value|=count<<16;
 if(pendingCount_||!queuedCommands_.empty())value|=1u<<27;
 return value;
}
uint32_t GeometryEngine::color555(uint16_t value,uint8_t alpha){return packColor(value,alpha);}
void GeometryEngine::render(const memory::DsMemoryMap& map,std::vector<uint32_t>& pixels,
 uint32_t clearColor,uint16_t clearDepth,uint16_t displayControl)const{
 if(displayControl&((1u<<1)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<14)))unsupportedFeatureSeen_=true;
 const uint8_t clearAlpha=uint8_t(std::min(31u,(clearColor>>16)&31u)*255u/31u);
 const uint32_t clear=packColor(uint16_t(clearColor&0x7FFFu),clearAlpha);
 pixels.assign(256u*192u,clear);
 std::vector<float> depth(256u*192u,float(clearDepth&0x7FFFu)/32767.0f);
 const auto& drawTriangles=swapReady_?completedTriangles_:triangles_;
 for(const auto&t:drawTriangles){
  const unsigned textureFormat=(t.textureParam>>26)&7u;
  const unsigned textureTransform=(t.textureParam>>30)&3u;
  if(textureFormat!=0u&&(textureFormat!=1u&&textureFormat!=6u&&textureFormat!=7u)){unsupportedTextureSeen_=true;continue;}
  if(textureFormat!=0u&&textureTransform!=0u){unsupportedTextureSeen_=true;continue;}
  const Vertex* v[3]={&t.a,&t.b,&t.c};
  float sx[3]{},sy[3]{},sz[3]{};
  bool valid=true;
  const unsigned vx1=viewport_&0xFFu,vy1=(viewport_>>8)&0xFFu;
  const unsigned vx2=(viewport_>>16)&0xFFu,vy2=(viewport_>>24)&0xFFu;
  if(vx2<vx1||vy2<vy1)continue;
  for(unsigned i=0;i<3;++i){
   if(v[i]->w<=0.00001f){valid=false;break;}
   const float nx=v[i]->x/v[i]->w,ny=v[i]->y/v[i]->w,nz=v[i]->z/v[i]->w;
   sx[i]=float(vx1)+(nx+1.0f)*0.5f*float(vx2-vx1);
   sy[i]=float(vy1)+(1.0f-ny)*0.5f*float(vy2-vy1);
   sz[i]=(nz+1.0f)*0.5f;
   if(sz[i]<0.0f||sz[i]>1.0f){valid=false;break;}
  }
  if(!valid)continue;
  const float area=edge(sx[0],sy[0],sx[1],sy[1],sx[2],sy[2]);
  if(std::abs(area)<0.00001f)continue;
  const bool front=area>0;
  if(front&&((t.attributes&(1u<<7))==0))continue;
  if(!front&&((t.attributes&(1u<<6))==0))continue;
  const int minX=std::max(0,int(std::floor(std::min({sx[0],sx[1],sx[2]}))));
  const int maxX=std::min(255,int(std::ceil(std::max({sx[0],sx[1],sx[2]}))));
  const int minY=std::max(0,int(std::floor(std::min({sy[0],sy[1],sy[2]}))));
  const int maxY=std::min(191,int(std::ceil(std::max({sy[0],sy[1],sy[2]}))));
  const unsigned alpha5=(t.attributes>>16)&31u;
  if(alpha5==0)continue;
  const uint32_t colors[3]={v[0]->color,v[1]->color,v[2]->color};
  for(int y=minY;y<=maxY;++y)for(int x=minX;x<=maxX;++x){
   const float px=float(x)+0.5f,py=float(y)+0.5f;
   const float w0=edge(sx[1],sy[1],sx[2],sy[2],px,py)/area;
   const float w1=edge(sx[2],sy[2],sx[0],sy[0],px,py)/area;
   const float w2=1.0f-w0-w1;
   if(w0<0||w1<0||w2<0)continue;
   const float z=w0*sz[0]+w1*sz[1]+w2*sz[2];
   const std::size_t index=std::size_t(y)*256u+unsigned(x);
   const bool equal=(t.attributes&(1u<<14))!=0;
   if(equal?std::abs(z-depth[index])>0.00001f:z>=depth[index])continue;
   auto interp=[&](unsigned shift){
    const float c0=float((colors[0]>>shift)&255u),c1=float((colors[1]>>shift)&255u),c2=float((colors[2]>>shift)&255u);
    return uint32_t(std::clamp(c0*w0+c1*w1+c2*w2,0.0f,255.0f));
   };
   uint32_t sourceColor=(interp(16)<<16)|(interp(8)<<8)|interp(0);
   unsigned textureAlpha=31u;
   if(textureFormat!=0u){
    const unsigned width=8u<<((t.textureParam>>20)&7u),height=8u<<((t.textureParam>>23)&7u);
    const float s=t.a.s*w0+t.b.s*w1+t.c.s*w2,tv=t.a.t*w0+t.b.t*w1+t.c.t*w2;
    auto coord=[](float value,unsigned size,bool repeat,bool flip)->unsigned{
     const int texel=int(std::floor(value));
     if(!repeat)return unsigned(std::clamp(texel,0,int(size)-1));
     int tile=texel/int(size),local=texel%int(size);if(local<0){local+=int(size);--tile;}
     if(flip&&(tile&1))local=int(size)-1-local;
     return unsigned(local);
    };
    const unsigned u=coord(s,width,(t.textureParam&(1u<<16))!=0,(t.textureParam&(1u<<18))!=0);
    const unsigned vv=coord(tv,height,(t.textureParam&(1u<<17))!=0,(t.textureParam&(1u<<19))!=0);
    const uint32_t textureBase=(t.textureParam&0xFFFFu)*8u;
    uint16_t raw=0;
    if(textureFormat==7u){
     if(!map.readTextureImageHalfword(textureBase+(vv*width+u)*2u,raw)){unsupportedTextureSeen_=true;continue;}
     if((raw&0x8000u)==0)continue;
     sourceColor=packColor(uint16_t(raw&0x7FFFu),255)&0x00FFFFFFu;
    }else{
     uint8_t texel=0;if(!map.readTextureImageByte(textureBase+vv*width+u,texel)){unsupportedTextureSeen_=true;continue;}
     const unsigned paletteIndex=textureFormat==1u?(texel&31u):(texel&7u);
     textureAlpha=textureFormat==1u?(((texel>>5)&7u)*4u+((texel>>5)&7u)/2u):((texel>>3)&31u);
     if(textureAlpha==0u)continue;
     const uint32_t paletteOffset=(t.paletteBase&0x1FFFu)*16u+paletteIndex*2u;
     if(!map.readTexturePaletteHalfword(paletteOffset,raw)){unsupportedTextureSeen_=true;continue;}
     sourceColor=packColor(raw,255)&0x00FFFFFFu;
    }
    for(unsigned shift:{0u,8u,16u}){
     const unsigned tex=(sourceColor>>shift)&255u,vertex=(interp(shift));
     const unsigned modulated=(tex*vertex)/255u;
     sourceColor=(sourceColor&~(255u<<shift))|(modulated<<shift);
    }
   }
   const unsigned effectiveAlpha=(alpha5*textureAlpha)/31u;
   if(effectiveAlpha==0u)continue;
   const uint8_t alpha=uint8_t(effectiveAlpha*255u/31u);
   const uint32_t dest=pixels[index];
   const unsigned destAlpha=(dest>>24)&255u;
   if(effectiveAlpha==31u||(displayControl&(1u<<3))==0||destAlpha==0u){
    pixels[index]=(uint32_t(alpha)<<24)|sourceColor;
   }else{
    const unsigned inv=31u-effectiveAlpha;
    auto mix=[&](unsigned shift){
     return ((((sourceColor>>shift)&255u)>>3)*(effectiveAlpha+1u)+(((dest>>shift)&255u)>>3)*inv)/32u;
    };
    const uint32_t mixed=packColor(uint16_t(mix(16)|(mix(8)<<5)|(mix(0)<<10)),255);
    const unsigned outAlpha=std::max(unsigned(alpha),destAlpha);
    pixels[index]=(outAlpha<<24)|(mixed&0x00FFFFFFu);
   }
   if(effectiveAlpha==31u||(t.attributes&(1u<<11)))depth[index]=z;
  }
 }
}
}
