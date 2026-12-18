#include "software_renderer.h"
#include "../memory/ds_memory_map.h"
#include <cstdio>
namespace dsdou::gpu {
namespace {
bool read16(memory::MemoryBus&b,uint32_t a,uint16_t&v){return b.read16(a,v,memory::CpuArm9);}
uint32_t color(uint16_t c){const uint32_t r=c&31,g=(c>>5)&31,b=(c>>10)&31;return 0xFF000000u|((r<<3|r>>2)<<16)|((g<<3|g>>2)<<8)|(b<<3|b>>2);}
bool readPixel(memory::MemoryBus&bus,uint32_t charBase,uint32_t mapBase,uint16_t cnt,uint32_t x,uint32_t y,uint32_t&out){
 const uint32_t size=(cnt>>14)&3;const uint32_t widthTiles=(size&1)?64:32,heightTiles=(size&2)?64:32;
 const uint32_t tileX=(x>>3)%widthTiles,tileY=(y>>3)%heightTiles;
 const uint32_t blockX=tileX/32,blockY=tileY/32;
 const uint32_t block=(heightTiles==32?0:(blockY*(widthTiles/32)))+blockX;
 uint16_t entry=0;const uint32_t mapAddress=mapBase+block*0x800+(tileY%32)*64+(tileX%32)*2;
 if(!read16(bus,mapAddress,entry))return false;
 const uint32_t tile=entry&0x3FF;const bool hflip=entry&(1u<<10),vflip=entry&(1u<<11);
 uint32_t px=x&7,py=y&7;if(hflip)px=7-px;if(vflip)py=7-py;
 const bool color256=cnt&(1u<<7);
 uint32_t paletteIndex=0;
 if(color256){
  uint8_t index=0;const uint32_t addr=charBase+tile*64+py*8+px;
  if(!bus.read8(addr,index,memory::CpuArm9))return false;paletteIndex=index;
 }else{
  uint8_t packed=0;const uint32_t addr=charBase+tile*32+py*4+(px>>1);
  if(!bus.read8(addr,packed,memory::CpuArm9))return false;
  const uint32_t index=(px&1)?(packed>>4):(packed&15);
  paletteIndex=((entry>>12)&15)*16+index;
 }
 uint16_t rgb=0;if(!read16(bus,0x05000000+paletteIndex*2,rgb))return false;
 if(x==0&&y==0)std::fprintf(stderr,"P5GPU char=%08X map=%08X cnt=%04X entry=%04X palIndex=%u rgb=%04X\\n",charBase,mapBase,cnt,entry,paletteIndex,rgb);\n out=color(rgb);return true;
}
}
RenderStatus SoftwareRenderer::render(const memory::DsMemoryMap&map,Framebuffer&frame)const{
 frame.width=Framebuffer::kWidth;frame.height=Framebuffer::kHeight;frame.pixels.assign(frame.width*frame.height,0xFFFFFFFFu);
 auto&bus=const_cast<memory::DsMemoryMap&>(map).arm9Bus();
 uint32_t dispcnt=0;if(!bus.read32(0x04000000,dispcnt,memory::CpuArm9))return RenderStatus::InvalidMemory;
 if((dispcnt&(1u<<7))||((dispcnt>>16)&3u)==0)return RenderStatus::Rendered;
 if(((dispcnt>>16)&3u)!=1u||((dispcnt&7u)!=0u))return RenderStatus::UnsupportedMode;
 if(!(dispcnt&(1u<<8)))return RenderStatus::Rendered;
 uint16_t cnt=0,hofs=0,vofs=0;
 if(!read16(bus,0x04000008,cnt)||!read16(bus,0x04000010,hofs)||!read16(bus,0x04000012,vofs))return RenderStatus::InvalidMemory;
 const uint32_t charBase=((dispcnt>>24)&7u)*0x10000u+((cnt>>2)&15u)*0x4000u;
 const uint32_t mapBase=((dispcnt>>27)&7u)*0x10000u+((cnt>>8)&31u)*0x800u;
 for(uint32_t y=0;y<frame.height;++y)for(uint32_t x=0;x<frame.width;++x){
  uint32_t pixel=0;const uint32_t sx=(x+(hofs&0x1FF))&0x1FF,sy=(y+(vofs&0x1FF))&0x1FF;
  if(!readPixel(bus,charBase,mapBase,cnt,sx,sy,pixel))return RenderStatus::InvalidMemory;
  frame.pixels[y*frame.width+x]=pixel;
 }
 return RenderStatus::Rendered;
}
}
