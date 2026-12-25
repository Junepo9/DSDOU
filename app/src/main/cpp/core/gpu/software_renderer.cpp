#include "software_renderer.h"
#include <algorithm>
#include "../memory/ds_memory_map.h"
#include "geometry_engine.h"
#include <array>

namespace dsdou::gpu {
namespace {
uint32_t applyMasterBrightness(uint32_t colorValue,uint16_t control){
 const unsigned mode=(control>>14)&3u,factor=std::min(16u,unsigned(control&31u));
 if(mode!=1u&&mode!=2u)return colorValue;
 auto channel=[&](unsigned shift){
  const unsigned input=(colorValue>>shift)&255u;
  const unsigned six=(input*63u+127u)/255u;
  unsigned output=six;
  if(mode==1u)output=std::min(63u,six+((63u-six)*factor+8u)/16u);
  else output=six-(six*factor+8u)/16u;
  return (output*255u+31u)/63u;
 };
 return (colorValue&0xFF000000u)|(channel(16)<<16)|(channel(8)<<8)|channel(0);
}
void applyMasterBrightness(std::vector<uint32_t>&pixels,uint16_t control){
 for(auto&pixel:pixels)pixel=applyMasterBrightness(pixel,control);
}
constexpr uint32_t kEngineABgVram=0x06000000u;
constexpr uint32_t kEngineBBgVram=0x06200000u;

bool read16(memory::MemoryBus& bus,uint32_t address,uint16_t& value){
 return bus.read16(address,value,memory::CpuArm9);
}
bool read8(memory::MemoryBus& bus,uint32_t address,uint8_t& value){
 return bus.read8(address,value,memory::CpuArm9);
}
bool read32(memory::MemoryBus& bus,uint32_t address,uint32_t& value){
 return bus.read32(address,value,memory::CpuArm9);
}
uint32_t color(uint16_t c){
 const uint32_t r=c&31u,g=(c>>5)&31u,b=(c>>10)&31u;
 return 0xFF000000u|((r<<3|r>>2)<<16)|((g<<3|g>>2)<<8)|(b<<3|b>>2);
}
struct PixelSample { bool visible=false; uint32_t color=0; };

bool sampleTextPixel(memory::MemoryBus& bus,uint32_t charBase,uint32_t mapBase,
 uint32_t paletteBase,uint16_t cnt,uint32_t x,uint32_t y,PixelSample& sample){
 sample={};
 const uint32_t size=(cnt>>14)&3u;
 const uint32_t widthTiles=(size&1u)?64u:32u;
 const uint32_t heightTiles=(size&2u)?64u:32u;
 const uint32_t tileX=(x>>3)%widthTiles,tileY=(y>>3)%heightTiles;
 const uint32_t blockX=tileX/32u,blockY=tileY/32u;
 const uint32_t block=(heightTiles==32u?0u:blockY*(widthTiles/32u))+blockX;
 uint16_t entry=0;
 const uint32_t mapAddress=mapBase+block*0x800u+(tileY%32u)*64u+(tileX%32u)*2u;
 if(!read16(bus,mapAddress,entry))return false;
 const uint32_t tile=entry&0x3FFu;
 const bool hflip=(entry&(1u<<10))!=0,vflip=(entry&(1u<<11))!=0;
 uint32_t px=x&7u,py=y&7u;
 if(hflip)px=7u-px;
 if(vflip)py=7u-py;
 uint32_t paletteIndex=0,pixelIndex=0;
 if((cnt&(1u<<7))!=0){
  uint8_t index=0;
  if(!read8(bus,charBase+tile*64u+py*8u+px,index))return false;
  pixelIndex=index;paletteIndex=index;
 }else{
  uint8_t packed=0;
  if(!read8(bus,charBase+tile*32u+py*4u+(px>>1),packed))return false;
  const uint32_t index=(px&1u)?(packed>>4):(packed&15u);
  pixelIndex=index;paletteIndex=((entry>>12)&15u)*16u+index;
 }
 if(pixelIndex==0)return true; // color zero is transparent for text BGs
 uint16_t rgb=0;
 if(!read16(bus,paletteBase+paletteIndex*2u,rgb))return false;
 sample.visible=true;sample.color=color(rgb);
 return true;
}

bool sampleAffineTilePixel(memory::MemoryBus& bus,uint32_t charBase,uint32_t mapBase,
 uint32_t paletteBase,uint16_t cnt,int64_t fixedX,int64_t fixedY,PixelSample& sample){
 sample={};
 const uint32_t size=(cnt>>14)&3u,dimension=128u<<size;
 auto floor8=[](int64_t value)->int64_t{return value>=0?value/256:-(((-value)+255)/256);};
 int64_t sx=floor8(fixedX),sy=floor8(fixedY);
 if(cnt&(1u<<13)){sx=(sx%dimension+dimension)%dimension;sy=(sy%dimension+dimension)%dimension;}
 else if(sx<0||sy<0||sx>=dimension||sy>=dimension)return true;
 const uint32_t tileX=uint32_t(sx)>>3,tileY=uint32_t(sy)>>3;
 uint8_t tile=0,index=0;
 if(!read8(bus,mapBase+tileY*(dimension>>3)+tileX,tile))return false;
 const uint32_t pixel=(uint32_t(sy)&7u)*8u+(uint32_t(sx)&7u);
 if(!read8(bus,charBase+uint32_t(tile)*64u+pixel,index))return false;
 if(index==0)return true;
 uint16_t raw=0;if(!read16(bus,paletteBase+uint32_t(index)*2u,raw))return false;
 sample.visible=true;sample.color=color(raw);return true;
}

bool sampleExtendedAffineTilePixel(memory::MemoryBus& bus,const memory::DsMemoryMap& map,
 bool engineB,unsigned bg,uint32_t charBase,uint32_t mapBase,uint32_t paletteBase,
 uint16_t cnt,bool extendedPalette,int64_t fixedX,int64_t fixedY,PixelSample& sample){
 sample={};
 const uint32_t dimension=128u<<((cnt>>14)&3u);
 auto floor8=[](int64_t value)->int64_t{return value>=0?value/256:-(((-value)+255)/256);};
 int64_t sx=floor8(fixedX),sy=floor8(fixedY);
 if(cnt&(1u<<13)){sx=(sx%dimension+dimension)%dimension;sy=(sy%dimension+dimension)%dimension;}
 else if(sx<0||sy<0||sx>=dimension||sy>=dimension)return true;
 const uint32_t tilesWide=dimension>>3;
 uint16_t entry=0;
 const uint32_t mapOffset=(uint32_t(sy)>>3)*tilesWide+(uint32_t(sx)>>3);
 if(!read16(bus,mapBase+mapOffset*2u,entry))return false;
 const uint32_t tile=entry&0x03FFu;
 uint32_t px=uint32_t(sx)&7u,py=uint32_t(sy)&7u;
 if(entry&(1u<<10))px=7u-px;
 if(entry&(1u<<11))py=7u-py;
 uint8_t index=0;
 if(!read8(bus,charBase+tile*64u+py*8u+px,index))return false;
 if(index==0)return true;
 uint16_t raw=0;
 if(extendedPalette){
  unsigned slot=bg;
  if(bg==0u&&(cnt&(1u<<13)))slot=2u;
  if(bg==1u&&(cnt&(1u<<13)))slot=3u;
  const uint32_t paletteIndex=((entry>>12)&15u)*256u+index;
  if(!map.readBgExtendedPalette(engineB,slot,paletteIndex*2u,raw))return false;
 }else{
  if(!read16(bus,paletteBase+uint32_t(index)*2u,raw))return false;
 }
 sample.visible=true;sample.color=color(raw);return true;
}

bool sampleBitmapPixel(memory::MemoryBus& bus,uint32_t bgBase,uint32_t paletteBase,
 uint16_t cnt,uint32_t x,uint32_t y,PixelSample& sample){
 sample={};
 // Extended bitmap BGs select indexed 256-color (bit 2 clear) or direct-color (bit 2 set).
 if((cnt&(1u<<7))==0)return false;
 static constexpr uint32_t widths[4]={128,256,512,512};
 static constexpr uint32_t heights[4]={128,256,256,512};
 const uint32_t size=(cnt>>14)&3u;
 const uint32_t width=widths[size],height=heights[size];
 if(cnt&(1u<<13)){x%=width;y%=height;}
 else if(x>=width||y>=height)return true;
 const uint32_t screenBase=((cnt>>8)&31u)*0x4000u;
 const uint32_t pixelOffset=y*width+x;
 if((cnt&(1u<<2))==0){
  uint8_t index=0;
  if(!read8(bus,bgBase+screenBase+pixelOffset,index))return false;
  if(index==0)return true; // indexed bitmap color zero is transparent
  uint16_t value=0;
  if(!read16(bus,paletteBase+uint32_t(index)*2u,value))return false;
  sample.visible=true;sample.color=color(value);
  return true;
 }
 uint16_t value=0;
 if(!read16(bus,bgBase+screenBase+pixelOffset*2u,value))return false;
 if((value&0x8000u)==0)return true; // NDS direct-color alpha clear
 sample.visible=true;sample.color=color(value);
 return true;
}

bool buildObjWindowMask(memory::MemoryBus& bus,bool engineB,uint32_t dispcnt,uint16_t mosaic,
 std::vector<uint8_t>& mask,bool& unsupported){
 mask.assign(Framebuffer::kWidth*Framebuffer::kHeight,0u);
 if((dispcnt&(1u<<15))==0||(dispcnt&(1u<<12))==0)return true;
 if((dispcnt&(1u<<4))==0){unsupported=true;return true;}
 const uint32_t objBase=engineB?0x06600000u:0x06400000u;
 const uint32_t oamBase=engineB?0x07000400u:0x07000000u;
 const uint32_t boundary=32u<<((dispcnt>>20)&3u);
 static constexpr uint8_t widths[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}};
 static constexpr uint8_t heights[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};
 for(unsigned index=0;index<128;++index){
  uint16_t a0=0,a1=0,a2=0;
  if(!read16(bus,oamBase+index*8u,a0)||!read16(bus,oamBase+index*8u+2u,a1)||!read16(bus,oamBase+index*8u+4u,a2))return false;
  if(((a0>>10)&3u)!=2u)continue;
  const bool affine=(a0&(1u<<8))!=0;
  if(affine){unsupported=true;continue;}
  if(a0&(1u<<9))continue;
  const unsigned shape=(a0>>14)&3u,size=(a1>>14)&3u;
  if(shape>=3u)continue;
  const uint32_t width=widths[shape][size],height=heights[shape][size];
  int ox=int(a1&0x1FFu);if(ox>=256)ox-=512;
  int oy=int(a0&0xFFu);if(oy>=192)oy-=256;
  const bool color256=(a0&(1u<<13))!=0,mosaicEnabled=(a0&(1u<<12))!=0;
  uint32_t tileNumber=a2&0x03FFu;if(color256)tileNumber&=~1u;
  if(!engineB&&(dispcnt&7u)>=3u&&tileNumber<512u)continue;
  const uint32_t tileBytes=color256?64u:32u,tilesWide=width/8u;
  const uint32_t tileBase=tileNumber*boundary,rowStride=tilesWide*tileBytes;
  const bool hflip=(a1&(1u<<12))!=0,vflip=(a1&(1u<<13))!=0;
  const uint32_t mw=((mosaic>>8)&15u)+1u,mh=((mosaic>>12)&15u)+1u;
  for(uint32_t y=0;y<height;++y){
   const int sy=oy+int(y);if(sy<0||sy>=int(Framebuffer::kHeight))continue;
   for(uint32_t x=0;x<width;++x){
    const int sxScreen=ox+int(x);if(sxScreen<0||sxScreen>=int(Framebuffer::kWidth))continue;
    uint32_t sx=hflip?width-1u-x:x,syLocal=vflip?height-1u-y:y;
    if(mosaicEnabled){sx=(sx/mw)*mw;syLocal=(syLocal/mh)*mh;}
    const uint32_t tx=sx>>3,ty=syLocal>>3,px=sx&7u,py=syLocal&7u;
    const uint32_t address=objBase+tileBase+ty*rowStride+tx*tileBytes;
    uint32_t pixel=0;
    if(color256){uint8_t v=0;if(!read8(bus,address+py*8u+px,v))return false;pixel=v;}
    else{uint8_t v=0;if(!read8(bus,address+py*4u+(px>>1),v))return false;pixel=(px&1u)?(v>>4):(v&15u);}
    if(pixel)mask[uint32_t(sy)*Framebuffer::kWidth+uint32_t(sxScreen)]=1u;
   }
  }
 }
 return true;
}

bool renderObjects(memory::MemoryBus& bus,bool engineB,uint32_t dispcnt,uint16_t mosaic,
 const std::vector<uint8_t>& bgPriorities,const std::vector<uint8_t>& bgLayers,
 const std::vector<uint8_t>& windowMasks,const std::array<uint16_t,3>& blend,
 std::vector<uint32_t>& pixels,bool& unsupported){
 if((dispcnt&(1u<<12))==0)return true;
 // This renderer supports 1D tiled normal/affine OBJ, semi-transparency and normal OBJ windows.
 // 2D tile mapping, affine OBJ-window and bitmap OBJ remain explicit gaps.
 if((dispcnt&(1u<<4))==0){unsupported=true;return true;}
 const uint32_t objBase=engineB?0x06600000u:0x06400000u;
 const uint32_t paletteBase=engineB?0x05000600u:0x05000200u;
 const uint32_t oamBase=engineB?0x07000400u:0x07000000u;
 const uint32_t boundary=32u<<((dispcnt>>20)&3u);
 std::vector<uint16_t> ranks(pixels.size(),0xFFFFu);
 std::vector<uint32_t> colors(pixels.size(),0u);
 std::vector<uint8_t> modes(pixels.size(),0u);
 static constexpr uint8_t widths[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}};
 static constexpr uint8_t heights[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};
 for(unsigned index=0;index<128;++index){
  uint16_t attr0=0,attr1=0,attr2=0;
  if(!read16(bus,oamBase+index*8u,attr0)||
     !read16(bus,oamBase+index*8u+2u,attr1)||
     !read16(bus,oamBase+index*8u+4u,attr2))return false;
  const bool affine=(attr0&(1u<<8))!=0;
  const bool disabled=!affine&&(attr0&(1u<<9))!=0;
  const unsigned mode=(attr0>>10)&3u;
  if(disabled||mode==2u)continue;
  if(mode==3u){unsupported=true;continue;}
  const unsigned shape=(attr0>>14)&3u,size=(attr1>>14)&3u;
  if(shape>=3u)continue;
  const uint32_t width=widths[shape][size],height=heights[shape][size];
  int originX=int(attr1&0x1FFu);if(originX>=256)originX-=512;
  int originY=int(attr0&0xFFu);if(originY>=192)originY-=256;
  const bool doubleSize=affine&&(attr0&(1u<<9))!=0;
  const uint32_t boundsWidth=width*(doubleSize?2u:1u),boundsHeight=height*(doubleSize?2u:1u);
  int16_t pa=0x100,pb=0,pc=0,pd=0x100;
  if(affine){
   const unsigned matrix=(attr1>>9)&31u;
   uint16_t raw[4]{};
   for(unsigned n=0;n<4;++n)
    if(!read16(bus,oamBase+(matrix*4u+n)*8u+6u,raw[n]))return false;
   pa=int16_t(raw[0]);pb=int16_t(raw[1]);pc=int16_t(raw[2]);pd=int16_t(raw[3]);
  }
  const bool color256=(attr0&(1u<<13))!=0;
  const bool mosaicEnabled=(attr0&(1u<<12))!=0;
  uint32_t tileNumber=attr2&0x03FFu;
  if(color256)tileNumber&=~1u;
  if(!engineB&&(dispcnt&7u)>=3u&&tileNumber<512u)continue;
  const uint32_t tileBytes=color256?64u:32u;
  const uint32_t tilesWide=width/8u;
  const uint32_t tileBase=tileNumber*boundary;
  const uint32_t rowStride=tilesWide*tileBytes;
  const unsigned priority=(attr2>>10)&3u;
  const unsigned paletteBank=(attr2>>12)&15u;
  const bool hflip=(attr1&(1u<<12))!=0,vflip=(attr1&(1u<<13))!=0;
  const uint32_t mosaicW=((mosaic>>8)&15u)+1u,mosaicH=((mosaic>>12)&15u)+1u;
  auto floor8=[](int32_t v)->int32_t{return v>=0?v/256:-(((-v)+255)/256);};
  for(uint32_t localY=0;localY<boundsHeight;++localY){
   const int screenY=originY+int(localY);
   if(screenY<0||screenY>=int(Framebuffer::kHeight))continue;
   for(uint32_t localX=0;localX<boundsWidth;++localX){
    const int screenX=originX+int(localX);
    if(screenX<0||screenX>=int(Framebuffer::kWidth))continue;
    int32_t sx=0,sy=0;
    if(affine){
     const int32_t dx=int32_t(localX)-int32_t(boundsWidth/2u);
     const int32_t dy=int32_t(localY)-int32_t(boundsHeight/2u);
     sx=floor8(int32_t(pa)*dx+int32_t(pb)*dy)+int32_t(width/2u);
     sy=floor8(int32_t(pc)*dx+int32_t(pd)*dy)+int32_t(height/2u);
     if(sx<0||sy<0||sx>=int32_t(width)||sy>=int32_t(height))continue;
    }else{
     sx=int32_t(hflip?(width-1u-localX):localX);
     sy=int32_t(vflip?(height-1u-localY):localY);
    }
    if(mosaicEnabled){sx=(sx/int32_t(mosaicW))*int32_t(mosaicW);sy=(sy/int32_t(mosaicH))*int32_t(mosaicH);}
    const uint32_t tileX=uint32_t(sx)>>3,tileY=uint32_t(sy)>>3,px=uint32_t(sx)&7u,py=uint32_t(sy)&7u;
    const uint32_t tileAddress=objBase+tileBase+tileY*rowStride+tileX*tileBytes;
    uint32_t pixelIndex=0;
    if(color256){
     uint8_t value=0;if(!read8(bus,tileAddress+py*8u+px,value))return false;
     pixelIndex=value;
    }else{
     uint8_t packed=0;if(!read8(bus,tileAddress+py*4u+(px>>1),packed))return false;
     pixelIndex=(px&1u)?(packed>>4):(packed&15u);
    }
    if(pixelIndex==0)continue;
    const uint32_t paletteIndex=color256?pixelIndex:paletteBank*16u+pixelIndex;
    uint16_t raw=0;if(!read16(bus,paletteBase+paletteIndex*2u,raw))return false;
    const uint32_t outIndex=uint32_t(screenY)*Framebuffer::kWidth+uint32_t(screenX);
    if((windowMasks[outIndex]&(1u<<4))==0)continue;
    const uint16_t rank=uint16_t((priority<<7)|index);
    if(rank<ranks[outIndex]){ranks[outIndex]=rank;colors[outIndex]=color(raw);modes[outIndex]=uint8_t(mode);}
   }
  }
 }
 auto blendObjPixel=[](uint32_t first,uint32_t second,unsigned eva,unsigned evb)->uint32_t{
  auto channel=[&](unsigned shift){return std::min(31u,((((first>>shift)&255u)>>3)*eva+(((second>>shift)&255u)>>3)*evb)/16u);};
  return color(uint16_t(channel(16)|(channel(8)<<5)|(channel(0)<<10)));
 };
 auto brightenObjPixel=[](uint32_t value,unsigned amount,bool increase)->uint32_t{
  auto adjust=[&](unsigned shift){const unsigned v=((value>>shift)&255u)>>3;
   return std::min(31u,increase?v+(31u-v)*amount/16u:v-v*amount/16u);};
  return color(uint16_t(adjust(16)|(adjust(8)<<5)|(adjust(0)<<10)));
 };
 for(std::size_t i=0;i<pixels.size();++i){
  if(ranks[i]==0xFFFFu)continue;
  const unsigned objPriority=ranks[i]>>7;
  if(objPriority<=bgPriorities[i]){
   const bool effectsAllowed=(windowMasks[i]&(1u<<5))!=0;
   const bool semiTransparent=modes[i]==1u;
   const bool objFirstTarget=semiTransparent||(blend[0]&(1u<<4))!=0;
   const bool secondTarget=(blend[0]&(1u<<(8u+bgLayers[i])))!=0;
   const unsigned effect=(blend[0]>>6)&3u;
   if(effectsAllowed&&objFirstTarget){
    if((semiTransparent||effect==1u)&&secondTarget){
     const unsigned eva=std::min(16u,unsigned(blend[1]&31u)),evb=std::min(16u,unsigned((blend[1]>>8)&31u));
     pixels[i]=blendObjPixel(colors[i],pixels[i],eva,evb);
    }else if(!semiTransparent&&(effect==2u||effect==3u)){
     pixels[i]=brightenObjPixel(colors[i],std::min(16u,unsigned(blend[2]&31u)),effect==2u);
    }else pixels[i]=colors[i];
   }else pixels[i]=colors[i];
  }
 }
 return true;
}

RenderStatus renderEngine(memory::MemoryBus& bus,const memory::DsMemoryMap& map,bool engineB,uint32_t dispcnt,
 std::vector<uint32_t>& pixels,const std::vector<uint32_t>* threeD=nullptr){
 pixels.assign(Framebuffer::kWidth*Framebuffer::kHeight,0xFFFFFFFFu);
 uint32_t* pixelOutput=pixels.data();
 if((dispcnt&(1u<<7))!=0||((dispcnt>>16)&3u)==0)return RenderStatus::Rendered;
 if(((dispcnt>>16)&3u)!=1u)return RenderStatus::UnsupportedMode;
 const uint32_t mode=dispcnt&7u;
 if(mode>(engineB?5u:6u))return RenderStatus::UnsupportedMode;
 if(engineB&&mode==6u)return RenderStatus::UnsupportedMode;
 const uint32_t bgBase=engineB?kEngineBBgVram:kEngineABgVram;
 const uint32_t paletteBase=engineB?0x05000400u:0x05000000u;
 const uint32_t regBase=engineB?0x04001000u:0x04000000u;
 uint16_t mosaic=0;if(!read16(bus,regBase+0x4Cu,mosaic))return RenderStatus::InvalidMemory;
 std::array<uint16_t,4> cnt{},hofs{},vofs{};
 std::array<bool,4> enabled{},affineLayer{};
 std::array<std::array<int16_t,4>,4> affine{};
 std::array<std::array<int64_t,2>,4> reference{};
 for(unsigned bg=0;bg<4;++bg){
  enabled[bg]=(dispcnt&(1u<<(8u+bg)))!=0;if(!enabled[bg])continue;
  if(!read16(bus,regBase+8u+bg*2u,cnt[bg])||
     !read16(bus,regBase+0x10u+bg*4u,hofs[bg])||
     !read16(bus,regBase+0x12u+bg*4u,vofs[bg]))return RenderStatus::InvalidMemory;
 }
 for(unsigned bg=2;bg<4;++bg){
  const uint32_t base=regBase+0x20u+(bg-2u)*0x10u;
  for(unsigned n=0;n<4;++n){uint16_t v=0;if(!read16(bus,base+n*2u,v))return RenderStatus::InvalidMemory;affine[bg][n]=int16_t(v);}
  uint32_t x=0,y=0;if(!read32(bus,base+8u,x)||!read32(bus,base+12u,y))return RenderStatus::InvalidMemory;
  auto sign28=[](uint32_t v)->int64_t{v&=0x0FFFFFFFu;return (v&0x08000000u)?int64_t(v)-0x10000000ll:int64_t(v);};
  reference[bg][0]=sign28(x);reference[bg][1]=sign28(y);
 }
 uint16_t backdropRaw=0;if(!read16(bus,paletteBase,backdropRaw))return RenderStatus::InvalidMemory;
 const uint32_t backdrop=color(backdropRaw);
 std::array<uint16_t,6> windows{};
  std::array<uint16_t,3> blend{};
 for(unsigned i=0;i<6;++i)if(!read16(bus,regBase+0x40u+i*2u,windows[i]))return RenderStatus::InvalidMemory;
 for(unsigned i=0;i<3;++i)if(!read16(bus,regBase+0x50u+i*2u,blend[i]))return RenderStatus::InvalidMemory;
 const bool win0=(dispcnt&(1u<<13))!=0,win1=(dispcnt&(1u<<14))!=0,objWindow=(dispcnt&(1u<<15))!=0;
 const bool anyWindow=win0||win1||objWindow;
 bool unsupported=false;
 auto inWindow=[](uint32_t x,uint32_t y,uint16_t h,uint16_t v)->bool{
  uint32_t x1=(h>>8)&0xFFu,x2=h&0xFFu,y1=(v>>8)&0xFFu,y2=v&0xFFu;
  if(x2>240u||x1>x2)x2=240u;
  if(y2>192u||y1>y2)y2=192u;
  return x>=x1&&x<x2&&y>=y1&&y<y2;
 };
 std::vector<uint8_t> objWindowMask;
 if(!buildObjWindowMask(bus,engineB,dispcnt,mosaic,objWindowMask,unsupported))return RenderStatus::InvalidMemory;
 std::vector<uint8_t> windowMasks(pixels.size(),0x3Fu);
 if(anyWindow){
  for(unsigned y=0;y<Framebuffer::kHeight;++y)for(unsigned x=0;x<Framebuffer::kWidth;++x){
   const std::size_t i=y*Framebuffer::kWidth+x;
   uint8_t mask=uint8_t(windows[5]&0x3Fu);
   if(win0&&inWindow(x,y,windows[0],windows[2]))mask=uint8_t(windows[4]&0x3Fu);
   else if(win1&&inWindow(x,y,windows[1],windows[3]))mask=uint8_t((windows[4]>>8)&0x3Fu);
   else if(objWindow&&objWindowMask[i])mask=uint8_t((windows[5]>>8)&0x3Fu);
   windowMasks[i]=mask;
  }
  // Affine OBJ-window sprites are explicitly unsupported by buildObjWindowMask.
 }
 auto blendPixel=[](uint32_t first,uint32_t second,unsigned eva,unsigned evb)->uint32_t{
  const unsigned r1=(first>>16)&255u,g1=(first>>8)&255u,b1=first&255u;
  const unsigned r2=(second>>16)&255u,g2=(second>>8)&255u,b2=second&255u;
  auto channel=[&](unsigned a,unsigned b){return std::min(31u,((a>>3)*eva+(b>>3)*evb)/16u);};
  return color(uint16_t(channel(r1,r2)|(channel(g1,g2)<<5)|(channel(b1,b2)<<10)));
 };
 auto brightness=[](uint32_t value,unsigned amount,bool increase)->uint32_t{
  auto adjust=[&](unsigned shift){const unsigned v=((value>>shift)&255u)>>3;
   const unsigned n=increase?v+(31u-v)*amount/16u:v-v*amount/16u;return std::min(31u,n);};
  return color(uint16_t(adjust(16)|(adjust(8)<<5)|(adjust(0)<<10)));
 };
 std::array<uint32_t,4> charBase{},mapBase{};
 for(unsigned bg=0;bg<4;++bg){
  if(!enabled[bg])continue;
  const uint32_t charHigh=engineB?0u:((dispcnt>>24)&7u)*0x10000u;
  const uint32_t mapHigh=engineB?0u:((dispcnt>>27)&7u)*0x10000u;
  charBase[bg]=bgBase+charHigh+((cnt[bg]>>2)&15u)*0x4000u;
  mapBase[bg]=bgBase+mapHigh+((cnt[bg]>>8)&31u)*0x800u;
 }
 std::vector<uint8_t> bgPriorities(pixels.size(),4u),bgLayers(pixels.size(),5u);
 for(unsigned y=0;y<Framebuffer::kHeight;++y){
  for(unsigned x=0;x<Framebuffer::kWidth;++x){
   uint32_t bestColor=backdrop,secondColor=backdrop;
   unsigned bestPriority=4,bestBg=5,secondPriority=5,secondBg=5;bool bestIs3D=false;
   const uint8_t windowMask=windowMasks[y*Framebuffer::kWidth+x];
   for(unsigned bg=0;bg<4;++bg){
    if(!enabled[bg]||(windowMask&(1u<<bg))==0)continue;
    bool textLayer=false,bitmapLayer=false,threeDLayer=false;
    switch(mode){
     case 0:textLayer=true;break;
     case 1:textLayer=bg<=2u;affineLayer[bg]=bg==3u;break;
     case 2:textLayer=bg<=1u;affineLayer[bg]=bg>=2u;break;
     case 3:textLayer=bg<=2u;bitmapLayer=bg==3u;break;
     case 4:textLayer=bg<=1u;affineLayer[bg]=bg==2u;bitmapLayer=bg==3u;break;
     case 5:textLayer=bg<=1u;bitmapLayer=bg>=2u;break;
     case 6:threeDLayer=bg==0u;if(bg==2u)unsupported=true;break;
     default:break;
    }
    if(bg==0u&&!engineB&&(dispcnt&(1u<<3))&&mode!=6u){textLayer=false;threeDLayer=true;}
    if(!textLayer&&!bitmapLayer&&!affineLayer[bg]&&!threeDLayer)continue;
    uint32_t sx=x,sy=y;
    if(cnt[bg]&(1u<<6)){const uint32_t mh=(mosaic&15u)+1u,mv=((mosaic>>4)&15u)+1u;sx=(sx/mh)*mh;sy=(sy/mv)*mv;}
    PixelSample sample{};bool ok=true;
    if(threeDLayer){
     if(threeD&&threeD->size()==pixels.size()){
      const uint32_t value=(*threeD)[y*Framebuffer::kWidth+x];
      sample.visible=(value>>24)!=0;sample.color=value;
     }
    }else if(affineLayer[bg]){
     const int64_t fx=reference[bg][0]+int64_t(affine[bg][0])*sx+int64_t(affine[bg][1])*sy;
     const int64_t fy=reference[bg][1]+int64_t(affine[bg][2])*sx+int64_t(affine[bg][3])*sy;
     ok=sampleAffineTilePixel(bus,charBase[bg],mapBase[bg],paletteBase,cnt[bg],fx,fy,sample);
    }else if(textLayer){
     sx=(sx+(hofs[bg]&0x1FFu))&0x1FFu;sy=(sy+(vofs[bg]&0x1FFu))&0x1FFu;
     ok=sampleTextPixel(bus,charBase[bg],mapBase[bg],paletteBase,cnt[bg],sx,sy,sample);
    }else{
     const int64_t fx=reference[bg][0]+int64_t(affine[bg][0])*sx+int64_t(affine[bg][1])*sy;
     const int64_t fy=reference[bg][1]+int64_t(affine[bg][2])*sx+int64_t(affine[bg][3])*sy;
     if((cnt[bg]&(1u<<7))==0){
      ok=sampleExtendedAffineTilePixel(bus,map,engineB,bg,charBase[bg],mapBase[bg],paletteBase,cnt[bg],
       (dispcnt&(1u<<30))!=0,fx,fy,sample);
     }else{
      auto floor8=[](int64_t value)->int64_t{return value>=0?value/256:-(((-value)+255)/256);};
      int64_t bx=floor8(fx),by=floor8(fy);
      static constexpr uint32_t bitmapWidths[4]={128,256,512,512};
      static constexpr uint32_t bitmapHeights[4]={128,256,256,512};
      const unsigned bitmapSize=(cnt[bg]>>14)&3u;
      const int64_t bitmapWidth=bitmapWidths[bitmapSize],bitmapHeight=bitmapHeights[bitmapSize];
      if(cnt[bg]&(1u<<13)){
       bx=(bx%bitmapWidth+bitmapWidth)%bitmapWidth;
       by=(by%bitmapHeight+bitmapHeight)%bitmapHeight;
      }else if(bx<0||by<0||bx>=bitmapWidth||by>=bitmapHeight)continue;
      ok=sampleBitmapPixel(bus,bgBase,paletteBase,cnt[bg],uint32_t(bx),uint32_t(by),sample);
     }
    }
    if(!ok)return RenderStatus::InvalidMemory;
    const unsigned priority=cnt[bg]&3u;
    if(sample.visible){
     if(priority<bestPriority||(priority==bestPriority&&bg<bestBg)){
      secondPriority=bestPriority;secondBg=bestBg;secondColor=bestColor;
      bestPriority=priority;bestBg=bg;bestColor=sample.color;bestIs3D=threeDLayer;
     }else if(priority<secondPriority||(priority==secondPriority&&bg<secondBg)){
      secondPriority=priority;secondBg=bg;secondColor=sample.color;
     }
    }
   }
   const std::size_t outIndex=y*Framebuffer::kWidth+x;
   if(bestIs3D&&((bestColor>>24)&255u)<255u){
    const unsigned alpha5=(((bestColor>>24)&255u)*31u+127u)/255u,inv=31u-alpha5;
    auto mix3D=[&](unsigned shift){return ((((bestColor>>shift)&255u)>>3)*(alpha5+1u)+(((secondColor>>shift)&255u)>>3)*inv)/32u;};
    bestColor=0xFF000000u|(uint32_t((mix3D(16)<<3)|(mix3D(16)>>2))<<16)|
     (uint32_t((mix3D(8)<<3)|(mix3D(8)>>2))<<8)|uint32_t((mix3D(0)<<3)|(mix3D(0)>>2));
   }
   if(windowMask&(1u<<5)){
    const unsigned effect=(blend[0]>>6)&3u;
    const bool firstTarget=(blend[0]&(1u<<bestBg))!=0;
    if(firstTarget&&effect==1u&&(blend[0]&(1u<<(8u+secondBg)))){
     const unsigned eva=std::min(16u,unsigned(blend[1]&31u)),evb=std::min(16u,unsigned((blend[1]>>8)&31u));
     bestColor=blendPixel(bestColor,secondColor,eva,evb);
    }else if(firstTarget&&(effect==2u||effect==3u)){
     bestColor=brightness(bestColor,std::min(16u,unsigned(blend[2]&31u)),effect==2u);
    }
   }
   pixelOutput[outIndex]=bestColor;bgPriorities[outIndex]=uint8_t(bestPriority);bgLayers[outIndex]=uint8_t(bestBg);
  }
 }
 if(!renderObjects(bus,engineB,dispcnt,mosaic,bgPriorities,bgLayers,windowMasks,blend,pixels,unsupported))return RenderStatus::InvalidMemory;
 return unsupported?RenderStatus::UnsupportedMode:RenderStatus::Rendered;
}
}
RenderStatus SoftwareRenderer::render(const memory::DsMemoryMap& map,Framebuffer& frame)const{
 frame.width=Framebuffer::kWidth;frame.height=Framebuffer::kHeight;
 auto& bus=const_cast<memory::DsMemoryMap&>(map).arm9Bus();
 uint32_t dispcntA=0,dispcntB=0;
 if(!bus.read32(0x04000000,dispcntA,memory::CpuArm9)||
    !bus.read32(0x04001000,dispcntB,memory::CpuArm9))return RenderStatus::InvalidMemory;
 std::vector<uint32_t> threeD;
 const bool use3D=(dispcntA&7u)==6u||((dispcntA&(1u<<3))!=0u&&(dispcntA&(1u<<8))!=0u);
 if(use3D)map.geometryEngine().render(map,threeD,map.clearColor3d(),map.clearDepth3d(),map.disp3dControl());
 const auto top=renderEngine(bus,map,false,dispcntA,frame.pixels,&threeD);
 if(top==RenderStatus::InvalidMemory)return top;
 const auto bottom=renderEngine(bus,map,true,dispcntB,frame.bottomPixels,nullptr);
 if(bottom==RenderStatus::InvalidMemory)return bottom;
 applyMasterBrightness(frame.pixels,map.masterBrightness(false));
 applyMasterBrightness(frame.bottomPixels,map.masterBrightness(true));
 return (top==RenderStatus::UnsupportedMode||bottom==RenderStatus::UnsupportedMode)
  ?RenderStatus::UnsupportedMode:RenderStatus::Rendered;
}
}
