#include "software_renderer.h"
#include "../memory/ds_memory_map.h"
#include <array>

namespace dsdou::gpu {
namespace {
constexpr uint32_t kEngineABgVram=0x06000000u;
constexpr uint32_t kEngineBBgVram=0x06200000u;

bool read16(memory::MemoryBus& bus,uint32_t address,uint16_t& value){
 return bus.read16(address,value,memory::CpuArm9);
}
bool read8(memory::MemoryBus& bus,uint32_t address,uint8_t& value){
 return bus.read8(address,value,memory::CpuArm9);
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
 uint32_t paletteIndex=0;
 if((cnt&(1u<<7))!=0){
  uint8_t index=0;
  if(!read8(bus,charBase+tile*64u+py*8u+px,index))return false;
  paletteIndex=index;
 }else{
  uint8_t packed=0;
  if(!read8(bus,charBase+tile*32u+py*4u+(px>>1),packed))return false;
  const uint32_t index=(px&1u)?(packed>>4):(packed&15u);
  paletteIndex=((entry>>12)&15u)*16u+index;
 }
 if(paletteIndex==0)return true; // color zero is transparent for text BGs
 uint16_t rgb=0;
 if(!read16(bus,paletteBase+paletteIndex*2u,rgb))return false;
 sample.visible=true;sample.color=color(rgb);
 return true;
}

bool sampleBitmapPixel(memory::MemoryBus& bus,uint32_t bgBase,uint32_t paletteBase,
 uint16_t cnt,uint32_t x,uint32_t y,PixelSample& sample){
 (void)paletteBase;
 sample={};
 // This slice intentionally supports direct-color extended bitmap only.
 if((cnt&(1u<<7))==0||(cnt&(1u<<2))==0)return false;
 static constexpr uint32_t widths[4]={128,256,512,512};
 static constexpr uint32_t heights[4]={128,256,256,512};
 const uint32_t size=(cnt>>14)&3u;
 const uint32_t width=widths[size],height=heights[size];
 if(cnt&(1u<<13)){x%=width;y%=height;}
 else if(x>=width||y>=height)return true;
 const uint32_t screenBase=((cnt>>8)&31u)*0x4000u;
 uint16_t value=0;
 if(!read16(bus,bgBase+screenBase+(y*width+x)*2u,value))return false;
 if((value&0x8000u)==0)return true; // NDS direct-color alpha clear
 sample.visible=true;sample.color=color(value);
 return true;
}

RenderStatus renderEngine(memory::MemoryBus& bus,bool engineB,uint32_t dispcnt,
 std::vector<uint32_t>& pixels){
 pixels.assign(Framebuffer::kWidth*Framebuffer::kHeight,0xFFFFFFFFu);
 if((dispcnt&(1u<<7))!=0||((dispcnt>>16)&3u)==0)return RenderStatus::Rendered;
 if(((dispcnt>>16)&3u)!=1u)return RenderStatus::UnsupportedMode;
 const uint32_t mode=dispcnt&7u;
 if(engineB&&mode!=0u)return RenderStatus::UnsupportedMode;
 if(mode>5u)return RenderStatus::UnsupportedMode;

 const uint32_t bgBase=engineB?kEngineBBgVram:kEngineABgVram;
 const uint32_t paletteBase=engineB?0x05000400u:0x05000000u;
 const uint32_t regBase=engineB?0x04001000u:0x04000000u;
 uint16_t mosaic=0;
 if(!read16(bus,regBase+0x4Cu,mosaic))return RenderStatus::InvalidMemory;

 std::array<uint16_t,4> cnt{},hofs{},vofs{};
 std::array<bool,4> enabled{};
 for(unsigned bg=0;bg<4;++bg){
  enabled[bg]=(dispcnt&(1u<<(8u+bg)))!=0;
  if(!enabled[bg])continue;
  if(!read16(bus,regBase+8u+bg*2u,cnt[bg])||
     !read16(bus,regBase+0x10u+bg*4u,hofs[bg])||
     !read16(bus,regBase+0x12u+bg*4u,vofs[bg]))return RenderStatus::InvalidMemory;
 }
 uint16_t backdropRaw=0;
 if(!read16(bus,paletteBase,backdropRaw))return RenderStatus::InvalidMemory;
 const uint32_t backdrop=color(backdropRaw);

 std::array<uint32_t,4> charBase{},mapBase{};
 for(unsigned bg=0;bg<4;++bg){
  if(!enabled[bg])continue;
  const uint32_t charHigh=engineB?0u:((dispcnt>>24)&7u)*0x10000u;
  const uint32_t mapHigh=engineB?0u:((dispcnt>>27)&7u)*0x10000u;
  charBase[bg]=bgBase+charHigh+((cnt[bg]>>2)&15u)*0x4000u;
  mapBase[bg]=bgBase+mapHigh+((cnt[bg]>>8)&31u)*0x800u;
 }

 bool unsupported=false;
 for(unsigned y=0;y<Framebuffer::kHeight;++y){
  for(unsigned x=0;x<Framebuffer::kWidth;++x){
   uint32_t bestColor=backdrop;
   unsigned bestPriority=4,bestBg=4;
   for(unsigned bg=0;bg<4;++bg){
    if(!enabled[bg])continue;
    bool textLayer=false,bitmapLayer=false;
    if(mode==0u)textLayer=true;
    else if(mode==1u){textLayer=bg<=1u;if(bg==3u)unsupported=true;}
    else if(mode==2u){textLayer=bg<=1u;if(bg>=2u)unsupported=true;}
    else if(mode==3u){textLayer=bg<=2u;bitmapLayer=bg==3u;}
    else if(mode==4u){textLayer=bg<=1u;bitmapLayer=bg==3u;if(bg==2u)unsupported=true;}
    else if(mode==5u){textLayer=bg<=1u;bitmapLayer=bg>=2u;}
    if(bg==0u&&!engineB&&(dispcnt&(1u<<3)))textLayer=false; // 3D layer is not implemented
    if(!textLayer&&!bitmapLayer)continue;

    uint32_t sx=x,sy=y;
    if(cnt[bg]&(1u<<6)){
     const uint32_t mh=(mosaic&15u)+1u,mv=((mosaic>>4)&15u)+1u;
     sx=(sx/mh)*mh;sy=(sy/mv)*mv;
    }
    PixelSample sample{};
    bool ok=true;
    if(textLayer){
     sx=(sx+(hofs[bg]&0x1FFu))&0x1FFu;
     sy=(sy+(vofs[bg]&0x1FFu))&0x1FFu;
     ok=sampleTextPixel(bus,charBase[bg],mapBase[bg],paletteBase,cnt[bg],sx,sy,sample);
    }else{
     if((cnt[bg]&(1u<<7))==0||(cnt[bg]&(1u<<2))==0){unsupported=true;continue;}
     ok=sampleBitmapPixel(bus,bgBase,paletteBase,cnt[bg],sx,sy,sample);
    }
    if(!ok)return RenderStatus::InvalidMemory;
    const unsigned priority=cnt[bg]&3u;
    if(sample.visible&&(priority<bestPriority||(priority==bestPriority&&bg<bestBg))){
     bestPriority=priority;bestBg=bg;bestColor=sample.color;
    }
   }
   pixels[y*Framebuffer::kWidth+x]=bestColor;
  }
 }
 return unsupported?RenderStatus::UnsupportedMode:RenderStatus::Rendered;
}
}

RenderStatus SoftwareRenderer::render(const memory::DsMemoryMap& map,Framebuffer& frame)const{
 frame.width=Framebuffer::kWidth;frame.height=Framebuffer::kHeight;
 auto& bus=const_cast<memory::DsMemoryMap&>(map).arm9Bus();
 uint32_t dispcntA=0,dispcntB=0;
 if(!bus.read32(0x04000000,dispcntA,memory::CpuArm9)||
    !bus.read32(0x04001000,dispcntB,memory::CpuArm9))return RenderStatus::InvalidMemory;
 const auto top=renderEngine(bus,false,dispcntA,frame.pixels);
 if(top==RenderStatus::InvalidMemory)return top;
 const auto bottom=renderEngine(bus,true,dispcntB,frame.bottomPixels);
 if(bottom==RenderStatus::InvalidMemory)return bottom;
 return (top==RenderStatus::UnsupportedMode||bottom==RenderStatus::UnsupportedMode)
  ?RenderStatus::UnsupportedMode:RenderStatus::Rendered;
}
}
