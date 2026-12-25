#include "ds_memory_map.h"
#include "../rom/rom_image.h"
#include "../gpu/geometry_engine.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>
namespace dsdou::memory {
namespace {
constexpr uint8_t kBoth=3;
constexpr uint64_t kMain=0x4D41494E,kItcm=0x4954434D,kDtcm=0x4454434D,kA7=0x41524D375752414D,kW0=0x5752414D30,kW1=0x5752414D31;
constexpr std::array<uint32_t,9> kVramSizes{{0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000}};
struct VramWindow { uint32_t base=0,offset=0; };
bool bankWindow(unsigned bank,uint8_t control,bool arm7,VramWindow&out){
 if(bank>=9||(control&0x80u)==0)return false;
 const uint32_t mst=(bank==0||bank==1||bank==7||bank==8)?(control&3u):(control&7u);
 const uint32_t ofs=(control>>3)&3u;
 if(arm7){
  if((bank==2||bank==3)&&mst==2u){out={0x06000000u,(ofs&1u)*0x20000u};return true;}
  return false;
 }
 if(mst==0u){
  uint32_t offset=0;for(unsigned i=0;i<bank;++i)offset+=kVramSizes[i];
  out={0x06800000u,offset};return true;
 }
 if(mst==1u){
  if(bank<=3){out={0x06000000u,ofs*0x20000u};return true;}
  if(bank==4){out={0x06000000u,0};return true;}
  if(bank==5||bank==6){out={0x06000000u,(ofs&1u)*0x4000u+((ofs>>1)&1u)*0x10000u};return true;}
  if(bank==7){out={0x06200000u,0};return true;}
  if(bank==8){out={0x06200000u,0x8000u};return true;}
 }
 if(mst==2u){
  if(bank<=1){out={0x06400000u,(ofs&1u)*0x20000u};return true;}
  if(bank==4){out={0x06400000u,0};return true;}
  if(bank==5||bank==6){out={0x06400000u,(ofs&1u)*0x4000u+((ofs>>1)&1u)*0x10000u};return true;}
  if(bank==8){out={0x06600000u,0};return true;}
 }
 if(mst==4u){
  if(bank==2){out={0x06200000u,0};return true;}
  if(bank==3){out={0x06600000u,0};return true;}
 }
 return false; // extended palettes and texture destinations are not CPU mapped in this subset
}
}
WindowRegion::WindowRegion(uint32_t n,Translate t):Region(n,Read|Write|Execute),translate_(std::move(t)){}
bool WindowRegion::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){uint32_t p=0;if(!translate_(o,w,k,false,p))return false;v=p;return true;}
bool WindowRegion::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){uint32_t p=v;if(!translate_(o,w,k,true,p))return false;return true;}
DsMemoryMap::DsMemoryMap(){
 ipc_=std::make_unique<interrupts::IpcController>([this](interrupts::CpuId cpu,uint32_t mask){irq_.raise(cpu,mask);});
  // Nitro hardware powers affine BG matrices on with an identity transform.
  bgAffineParamsA_={0x0100u,0u,0u,0x0100u,0x0100u,0u,0u,0x0100u};
  bgAffineParamsB_={0x0100u,0u,0u,0x0100u,0x0100u,0u,0u,0x0100u};
 mainRam_=std::make_shared<RamRegion>(0x400000,kMain);
 itcm_=std::make_shared<RamRegion>(0x8000,kItcm);
 dtcm_=std::make_shared<RamRegion>(0x4000,kDtcm);
 arm7Wram_=std::make_shared<RamRegion>(0x10000,kA7);
 arm7Bios_=std::make_shared<RamRegion>(0x400);
 constexpr uint32_t exceptionTrap=0xEAFFFFFEu;
 for(uint32_t vector:{0x04u,0x08u,0x0Cu,0x10u,0x18u,0x1Cu}){itcm_->write(vector,4,CpuArm9,exceptionTrap);arm7Bios_->write(vector,4,CpuArm7,exceptionTrap);}
 spu_=std::make_unique<p7::Spu>([this](uint32_t a,uint8_t&v){
  uint32_t value=0;
  if(a>=0x02000000u&&a<(dsiMainRamCompatibility_?0x03000000u:0x02400000u)){uint32_t offset=a-0x02000000u;if(!dsiMainRamCompatibility_)offset&=0x3FFFFFu;if(!mainRam_->read(offset,1,CpuArm7,value))return false;v=uint8_t(value);return true;}
  if(a>=0x03800000u&&a<0x03810000u){if(!arm7Wram_->read(a-0x03800000u,1,CpuArm7,value))return false;v=uint8_t(value);return true;}
  return false;
 });
 for(unsigned i=0;i<9;++i)vramBanks_[i]=std::make_shared<RamRegion>(kVramSizes[i]);
 wram_[0]=std::make_shared<RamRegion>(0x4000,kW0);
 wram_[1]=std::make_shared<RamRegion>(0x4000,kW1);
 palette_=std::make_shared<RamRegion>(0x800);
 vramBgA_=std::make_shared<RamRegion>(0x80000);
 vramBgB_=std::make_shared<RamRegion>(0x20000);
 vramObjA_=std::make_shared<RamRegion>(0x40000);
 vramObjB_=std::make_shared<RamRegion>(0x20000);
 vramLcdc_=std::make_shared<RamRegion>(0xA4000);
 oam_=std::make_shared<RamRegion>(0x800);
 arm7Vram_=std::make_shared<RamRegion>(0x40000);
 cartridge_=std::make_unique<p7::Cartridge>();
 backup_=std::make_unique<p7::BackupMemory>(p7::BackupType::Eeprom,8192,std::filesystem::path("files/dsdou/saves/default.sav"));
 geometryEngine_=std::make_unique<gpu::GeometryEngine>();
 arm9Timers_=std::make_unique<peripherals::TimerBank>(interrupts::CpuId::Arm9,[this](unsigned i){irq_.raise(interrupts::CpuId::Arm9,1u<<(3+i));});
 arm7Timers_=std::make_unique<peripherals::TimerBank>(interrupts::CpuId::Arm7,[this](unsigned i){irq_.raise(interrupts::CpuId::Arm7,1u<<(3+i));});
 arm9Dma_=std::make_unique<peripherals::DmaController>(interrupts::CpuId::Arm9,arm9_,[this](unsigned i){irq_.raise(interrupts::CpuId::Arm9,1u<<(8+i));});
 arm7Dma_=std::make_unique<peripherals::DmaController>(interrupts::CpuId::Arm7,arm7_,[this](unsigned i){irq_.raise(interrupts::CpuId::Arm7,1u<<(8+i));});
 displayTiming_.setVBlankCallback([this]{
  if(dispstatA_&(1u<<3))irq_.raise(interrupts::CpuId::Arm9,1u);
  if(dispstat7_&(1u<<3))irq_.raise(interrupts::CpuId::Arm7,1u);
  arm9Dma_->trigger(peripherals::DmaStartEvent::VBlank);
  arm7Dma_->trigger(peripherals::DmaStartEvent::VBlank);
 });
 displayTiming_.setHBlankCallback([this]{
  if(dispstatA_&(1u<<4))irq_.raise(interrupts::CpuId::Arm9,1u<<1);
  if(dispstat7_&(1u<<4))irq_.raise(interrupts::CpuId::Arm7,1u<<1);
  arm9Dma_->trigger(peripherals::DmaStartEvent::HBlank);
  arm7Dma_->trigger(peripherals::DmaStartEvent::HBlank);
 });
 displayTiming_.setScanlineCallback([this](uint32_t line){
  const uint32_t compareA=((dispstatA_>>8)&0xFFu)|((dispstatA_&0x80u)?0x100u:0u);
  const uint32_t compare7=((dispstat7_>>8)&0xFFu)|((dispstat7_&0x80u)?0x100u:0u);
  if((dispstatA_&(1u<<5))&&line==compareA)irq_.raise(interrupts::CpuId::Arm9,1u<<2);
  if((dispstat7_&(1u<<5))&&line==compare7)irq_.raise(interrupts::CpuId::Arm7,1u<<2);
 });
 auto registerDisplay=[this](MmioRegistry& registry,uint8_t mask,uint32_t base,bool engineB){
  auto*dc=engineB?&dispcntB_:&dispcntA_;
  auto*ds=engineB?&dispstatB_:&dispstatA_;
  auto*bc=engineB?&bgcntB_:&bgcntA_;
  auto*hx=engineB?&bghofsB_:&bghofsA_;
  auto*vy=engineB?&bgvofsB_:&bgvofsA_;
  auto*mosaic=engineB?&mosaicB_:&mosaicA_;
  registry.registerRegister(base,MmioWidth16|MmioWidth32,mask,true,false,
   [dc](unsigned width,uint32_t,AccessKind,uint32_t&v){v=width==2?(*dc&0xFFFFu):*dc;return true;},
   [dc](unsigned width,uint32_t,AccessKind,uint32_t v){*dc=width==2?((*dc&0xFFFF0000u)|(v&0xFFFFu)):v;return true;});
  registry.registerRegister(base+2,MmioWidth16,mask,true,false,
   [dc](unsigned,uint32_t,AccessKind,uint32_t&v){v=*dc>>16;return true;},
   [dc](unsigned,uint32_t,AccessKind,uint32_t v){*dc=(*dc&0xFFFFu)|((v&0xFFFFu)<<16);return true;});
  registry.registerRegister(base+0x4C,MmioWidth16,mask,true,false,
   [mosaic](unsigned,uint32_t,AccessKind,uint32_t&v){v=*mosaic;return true;},
   [mosaic](unsigned,uint32_t,AccessKind,uint32_t v){*mosaic=uint16_t(v);return true;});
  auto* windows=engineB?&windowRegsB_:&windowRegsA_;
  for(unsigned i=0;i<6;++i){
   registry.registerRegister(base+0x40u+i*2u,MmioWidth16,mask,true,false,
    [windows,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*windows)[i];return true;},
    [windows,i](unsigned,uint32_t,AccessKind,uint32_t v){(*windows)[i]=uint16_t(v);return true;});
  }
  auto* blend=engineB?&blendRegsB_:&blendRegsA_;
  for(unsigned i=0;i<3;++i){
   registry.registerRegister(base+0x50u+i*2u,MmioWidth16,mask,true,false,
    [blend,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*blend)[i];return true;},
    [blend,i](unsigned,uint32_t,AccessKind,uint32_t v){
     const uint16_t masks[3]={0x3FFFu,0x1F1Fu,0x001Fu};
     (*blend)[i]=uint16_t(v&masks[i]);return true;});
  }
  auto* masterBright=engineB?&masterBrightB_:&masterBrightA_;
  registry.registerRegister(base+0x6Cu,MmioWidth16,mask,true,false,
   [masterBright](unsigned,uint32_t,AccessKind,uint32_t&v){v=*masterBright;return true;},
   [masterBright](unsigned,uint32_t,AccessKind,uint32_t v){*masterBright=uint16_t(v&0xC01Fu);return true;});
  if(!engineB) registry.registerRegister(base+4,MmioWidth16,mask,true,false,
   [this,ds](unsigned,uint32_t,AccessKind,uint32_t&v){
    const auto&timing=displayTiming_;
    v=uint16_t((*ds&0xFFB8u)|(timing.inVBlank()?1u:0u)|((timing.dot()>=256)?2u:0u)|
      ((timing.scanline()==(((*ds>>8)&0xFFu)|((*ds&0x80u)?0x100u:0u)))?4u:0u));return true;},
   [ds](unsigned,uint32_t,AccessKind,uint32_t v){*ds=uint16_t(v&0xFFB8u);return true;});
  if(!engineB) registry.registerRegister(base+6,MmioWidth16,mask,true,false,
   [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=displayTiming_.scanline();return true;},{});
  for(unsigned i=0;i<4;++i){
   if((i&1u)==0){
    registry.registerRegister(base+8+i*2,MmioWidth16|MmioWidth32,mask,true,false,
     [bc,i](unsigned width,uint32_t,AccessKind,uint32_t&v){v=(*bc)[i];if(width==4)v|=uint32_t((*bc)[i+1])<<16;return true;},
     [bc,i](unsigned width,uint32_t,AccessKind,uint32_t v){(*bc)[i]=uint16_t(v);if(width==4)(*bc)[i+1]=uint16_t(v>>16);return true;});
   }else{
    registry.registerRegister(base+8+i*2,MmioWidth16,mask,true,false,
     [bc,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*bc)[i];return true;},
     [bc,i](unsigned,uint32_t,AccessKind,uint32_t v){(*bc)[i]=uint16_t(v);return true;});
   }
   registry.registerRegister(base+0x10+i*4,MmioWidth16,mask,true,false,
    [hx,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*hx)[i];return true;},
    [hx,i](unsigned,uint32_t,AccessKind,uint32_t v){(*hx)[i]=uint16_t(v&0x1FFu);return true;});
   registry.registerRegister(base+0x12+i*4,MmioWidth16,mask,true,false,
    [vy,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*vy)[i];return true;},
    [vy,i](unsigned,uint32_t,AccessKind,uint32_t v){(*vy)[i]=uint16_t(v&0x1FFu);return true;});
  }
  auto* affineParams=engineB?&bgAffineParamsB_:&bgAffineParamsA_;
  auto* affineRefs=engineB?&bgAffineRefsB_:&bgAffineRefsA_;
  for(unsigned bg=2;bg<4;++bg){
   const unsigned p=(bg-2u)*4u,r=(bg-2u)*2u;
   const uint32_t affineBase=base+0x20u+(bg-2u)*0x10u;
   for(unsigned n=0;n<4;++n){
    registry.registerRegister(affineBase+n*2u,MmioWidth16,mask,true,false,
     [affineParams,p,n](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*affineParams)[p+n];return true;},
     [affineParams,p,n](unsigned,uint32_t,AccessKind,uint32_t v){(*affineParams)[p+n]=uint16_t(v);return true;});
   }
   registry.registerRegister(affineBase+8u,MmioWidth32,mask,true,false,
    [affineRefs,r](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*affineRefs)[r];return true;},
    [affineRefs,r](unsigned,uint32_t,AccessKind,uint32_t v){(*affineRefs)[r]=v&0x0FFFFFFFu;return true;});
   registry.registerRegister(affineBase+12u,MmioWidth32,mask,true,false,
    [affineRefs,r](unsigned,uint32_t,AccessKind,uint32_t&v){v=(*affineRefs)[r+1];return true;},
    [affineRefs,r](unsigned,uint32_t,AccessKind,uint32_t v){(*affineRefs)[r+1]=v&0x0FFFFFFFu;return true;});
  }
 };
 registerDisplay(arm9Mmio_,MmioArm9,0,false);

 registerDisplay(arm9Mmio_,MmioArm9,0x1000,true);
 arm9Mmio_.registerRegister(0x204,MmioWidth8|MmioWidth16|MmioWidth32,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=exmemCnt_;return true;},
  [this](unsigned width,uint32_t,AccessKind,uint32_t v){
   const uint32_t mask=width==1?0xFFu:0xFFFFu;
   exmemCnt_=uint16_t((exmemCnt_&~mask)|(v&mask));return true;});
 arm9Mmio_.registerRegister(0x205,MmioWidth8,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=exmemCnt_>>8;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){exmemCnt_=uint16_t((exmemCnt_&0x00FFu)|((v&0xFFu)<<8));return true;});
 arm9Mmio_.registerRegister(0x060,MmioWidth16,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=disp3dControl_;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){disp3dControl_=uint16_t(v);return true;});
 arm9Mmio_.registerRegister(0x350,MmioWidth32,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=clearColor3d_;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){clearColor3d_=v;return true;});
 arm9Mmio_.registerRegister(0x354,MmioWidth16,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=clearDepth3d_;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){clearDepth3d_=uint16_t(v&0x7FFFu);return true;});
 arm9Mmio_.registerRegister(0x400,MmioWidth32,MmioArm9,true,false,
  [](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){return geometryEngine_->writeFifo(v);});
 constexpr uint8_t geometryCommands[]={0x10,0x11,0x12,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x20,0x22,0x23,0x29,0x2A,0x2B,0x40,0x41,0x50,0x60};
 for(uint8_t command:geometryCommands){
  arm9Mmio_.registerRegister(0x440u+uint32_t(command)*4u,MmioWidth32,MmioArm9,true,false,
   [](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,command](unsigned,uint32_t,AccessKind,uint32_t v){return geometryEngine_->writePort(command,v);});
 }
 arm9Mmio_.registerRegister(0x600,MmioWidth32,MmioArm9,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=geometryEngine_->readStatus();return true;},{});

 arm7Mmio_.registerRegister(0x004,MmioWidth16,MmioArm7,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){
   v=uint16_t((dispstat7_&0xFFB8u)|(displayTiming_.inVBlank()?1u:0u)|
    ((displayTiming_.dot()>=256)?2u:0u)|
    ((displayTiming_.scanline()==(((dispstat7_>>8)&0xFFu)|((dispstat7_&0x80u)?0x100u:0u)))?4u:0u));return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){dispstat7_=uint16_t(v&0xFFB8u);return true;});
 arm7Mmio_.registerRegister(0x006,MmioWidth16,MmioArm7,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=displayTiming_.scanline();return true;},{});

 auto registerVram=[this](MmioRegistry&registry,uint8_t mask){
  for(uint32_t offset=0x240;offset<=0x249;++offset){
   registry.registerRegister(offset,MmioWidth8|MmioWidth16|MmioWidth32,mask,true,false,
    [this,offset](unsigned width,uint32_t,AccessKind,uint32_t&v){
     v=0;
     for(unsigned lane=0;lane<width;++lane){
      const uint32_t address=offset+lane;
      uint8_t byte=0;
      if(address==0x247)byte=uint8_t(wramCnt_&3u);
      else if(address<=0x246)byte=vramControl_[address-0x240];
      else if(address==0x248||address==0x249)byte=vramControl_[address-0x248+7];
      v|=uint32_t(byte)<<(lane*8u);
     }
     return true;
    },
    [this,offset](unsigned width,uint32_t,AccessKind,uint32_t value){
     for(unsigned lane=0;lane<width;++lane){
      const uint32_t address=offset+lane;
      const uint8_t byte=uint8_t(value>>(lane*8u));
      if(address==0x247)configureWram(uint8_t(byte&3u));
      else if(address<=0x246){if(!writeVramControl(address-0x240,byte))return false;}
      else if(address==0x248||address==0x249){if(!writeVramControl(address-0x241,byte))return false;}
     }
     return true;
    });
  }
 };
 registerVram(arm9Mmio_,MmioArm9);
 auto registerIrq=[this](MmioRegistry& registry,interrupts::CpuId cpu,uint8_t mask){
  constexpr uint8_t irqWidths=MmioWidth8|MmioWidth16|MmioWidth32;
  registry.registerRegister(0x208,irqWidths,mask,true,false,
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t&v){v=irq_.readIme(cpu);return true;},
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t v){irq_.writeIme(cpu,v);return true;});
  registry.registerRegister(0x210,irqWidths,mask,true,false,
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t&v){v=irq_.readIe(cpu);return true;},
   [this,cpu](unsigned width,uint32_t,AccessKind,uint32_t v){
    const uint32_t valueMask=width==4?0xFFFFFFFFu:width==2?0xFFFFu:0xFFu;
    irq_.writeIe(cpu,(irq_.readIe(cpu)&~valueMask)|(v&valueMask));return true;});
  registry.registerRegister(0x214,irqWidths,mask,true,false,
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t&v){v=irq_.readIf(cpu);return true;},
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t v){irq_.writeIf(cpu,v);return true;});
 };
 registerIrq(arm9Mmio_,interrupts::CpuId::Arm9,MmioArm9);
 registerIrq(arm7Mmio_,interrupts::CpuId::Arm7,MmioArm7);
 auto registerIpc=[this](MmioRegistry&registry,interrupts::CpuId cpu,uint8_t mask){
  registry.registerRegister(0x180,uint8_t(MmioWidth8|MmioWidth16|MmioWidth32),mask,true,false,
   [this,cpu](unsigned width,uint32_t,AccessKind,uint32_t&v){const uint16_t sync=ipc_->readSync(cpu);v=width==1?uint32_t(sync&0xFFu):uint32_t(sync);return true;},
   [this,cpu](unsigned width,uint32_t,AccessKind,uint32_t v){const uint16_t current=ipc_->readSync(cpu);const uint16_t value=width==1?uint16_t((current&0xFF00u)|(v&0xFFu)):uint16_t(v);ipc_->writeSync(cpu,value);return true;});
  registry.registerRegister(0x181,MmioWidth8,mask,true,false,
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t&v){v=uint32_t((ipc_->readSync(cpu)>>8)&0xFFu);return true;},
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t v){const uint16_t current=ipc_->readSync(cpu);ipc_->writeSync(cpu,uint16_t((current&0x00FFu)|((v&0xFFu)<<8)));return true;});
  registry.registerRegister(0x184,MmioWidth16,mask,true,false,
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t&v){v=ipc_->readFifoControl(cpu);return true;},
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t v){ipc_->writeFifoControl(cpu,uint16_t(v));return true;});
  registry.registerRegister(0x188,MmioWidth32,mask,true,false,{},
   [this,cpu](unsigned,uint32_t,AccessKind,uint32_t v){ipc_->writeFifoSend(cpu,v);return true;});
 };
 registerIpc(arm9Mmio_,interrupts::CpuId::Arm9,MmioArm9);
 registerIpc(arm7Mmio_,interrupts::CpuId::Arm7,MmioArm7);
 auto registerKeypad=[this](MmioRegistry&registry,interrupts::CpuId cpu,uint8_t mask){
  const unsigned index=cpu==interrupts::CpuId::Arm7?1u:0u;
  registry.registerRegister(0x130,uint8_t(MmioWidth8|MmioWidth16),mask,true,false,
   [this](unsigned width,uint32_t,AccessKind,uint32_t&v){
    const uint16_t value=uint16_t(0xFC00u|((~pressedKeys_)&0x03FFu));
    v=width==1?uint32_t(value&0xFFu):uint32_t(value);return true;
   },{});
  registry.registerRegister(0x132,MmioWidth16,mask,true,false,
   [this,index](unsigned,uint32_t,AccessKind,uint32_t&v){v=keyCnt_[index];return true;},
   [this,cpu,index](unsigned,uint32_t,AccessKind,uint32_t v){keyCnt_[index]=uint16_t(v&0xC3FFu);updateKeypadIrq(cpu);return true;});
 };
 registerKeypad(arm9Mmio_,interrupts::CpuId::Arm9,MmioArm9);
 registerKeypad(arm7Mmio_,interrupts::CpuId::Arm7,MmioArm7);
 auto dispatchCardCommand=[this](){
  if(cardCommandWrittenMask_==0u||cardCommandDispatched_||!romCtrlStartPending_)return;
  // Only command-first transfers may dispatch a zero-padded partial command.
  // ROMCTRL-first transfers retain the classic eight-byte staging boundary.
  if(!romCtrlPartialCommandAllowed_&&cardCommandWrittenMask_!=0xFFu)return;
  cardCommandDispatched_=true;romCtrlStartPending_=false;romCtrlPartialCommandAllowed_=false;
  cardDataLatchValid_=false;cardDataReadMask_=0;
  const bool accepted=cartridge_->writeCommand(cardCommand_);
  lastCardCommandError_=accepted?std::string{}:cartridge_->error();
  if(accepted){
   arm9Dma_->trigger(peripherals::DmaStartEvent::Cartridge);
   arm7Dma_->trigger(peripherals::DmaStartEvent::Cartridge);
  }
 };
 auto registerCart=[this,dispatchCardCommand](MmioRegistry& registry,uint8_t mask){
  for(uint32_t lane=0;lane<16;++lane){
   uint8_t widths=MmioWidth8;
   if((lane&1u)==0u&&lane+2u<=16u)widths|=MmioWidth16;
   if((lane&3u)==0u&&lane+4u<=16u)widths|=MmioWidth32;
   registry.registerRegister(0x1A0u+lane,widths,mask,true,false,
    [this](unsigned width,uint32_t address,AccessKind,uint32_t&value){
     value=0;
     for(unsigned i=0;i<width;++i){
      const uint32_t a=address+i;uint8_t byte=0;
      if(a==0x1A0u)byte=uint8_t(auxSpiCnt_&~0x80u);
      else if(a==0x1A1u)byte=uint8_t(auxSpiCnt_>>8);
      else if(a==0x1A2u)byte=auxSpiData_;
      else if(a>=0x1A4u&&a<=0x1A7u)byte=uint8_t(romCtrlStaging_>>((a-0x1A4u)*8u));
      value|=uint32_t(byte)<<(i*8u);
     }
     return true;
    },
    [this,dispatchCardCommand](unsigned width,uint32_t address,AccessKind,uint32_t value){
     const uint32_t end=address+width;
     if(address<0x1A4u){
      uint16_t next=auxSpiCnt_;bool dataWritten=false;uint8_t data=0;
      for(unsigned i=0;i<width;++i){
       const uint32_t a=address+i;const uint8_t byte=uint8_t(value>>(i*8u));
       if(a==0x1A0u)next=uint16_t((next&0xFF00u)|byte);
       else if(a==0x1A1u)next=uint16_t((next&0x00FFu)|(uint16_t(byte)<<8));
       else if(a==0x1A2u){dataWritten=true;data=byte;}
      }
      next=uint16_t(next&0xE0C3u);
      if((auxSpiCnt_&0x8000u)&&(!(next&0x8000u)||!(next&0x40u)))backup_->commitTransaction();
      auxSpiCnt_=next;
      if(dataWritten){
       if((auxSpiCnt_&0xA000u)==0xA000u){auxSpiData_=backup_->transfer(data);if((auxSpiCnt_&0x40u)==0)backup_->commitTransaction();}
       else auxSpiData_=0xFFu;
      }
      return true;
     }
     if(address<0x1A8u){
      for(unsigned i=0;i<width;++i){
       const uint32_t a=address+i;
       if(a>=0x1A4u&&a<=0x1A7u){
        const unsigned shift=(a-0x1A4u)*8u;
        romCtrlStaging_=(romCtrlStaging_&~(0xFFu<<shift))|(uint32_t(uint8_t(value>>(i*8u)))<<shift);
       }
      }
      if(end>0x1A7u){
       cardDataLatchValid_=false;cardDataReadMask_=0;
       romCtrlStartPending_=(romCtrlStaging_&0x80000000u)!=0;
       romCtrlPartialCommandAllowed_=romCtrlStartPending_&&cardCommandWrittenMask_!=0u;
       const bool ok=cartridge_->writeRomCtrl(romCtrlStaging_);
       if(ok)dispatchCardCommand();
       return ok;
      }
      return true;
     }
     for(unsigned i=0;i<width;++i){
      const uint32_t a=address+i;
      if(a>=0x1A8u&&a<=0x1AFu){
       if(cardCommandDispatched_||cardCommandWrittenMask_==0xFFu){
        cardCommandWrittenMask_=0;cardCommandDispatched_=false;cardCommand_.fill(0);lastCardCommandError_.clear();
       }
       const unsigned index=a-0x1A8u;
       cardCommand_[index]=uint8_t(value>>(i*8u));
       cardCommandWrittenMask_=uint8_t(cardCommandWrittenMask_|(1u<<index));
      }
     }
     dispatchCardCommand();
     return true;
    });
  }
 };
 registerCart(arm9Mmio_,MmioArm9);registerCart(arm7Mmio_,MmioArm7);

 arm7Mmio_.registerRegister(0x136,MmioWidth16,MmioArm7,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){
   uint16_t value=0xFFFFu;
   if(pressedExtKeys_&1u)value=uint16_t(value&~1u);
   if(pressedExtKeys_&2u)value=uint16_t(value&~2u);
   if(touchDown_)value=uint16_t(value&~(1u<<7));
   v=value;return true;
  },{});
 auto transferSpi=[this](uint8_t value){
  if((spiCnt_&(1u<<15))==0)spiData_=0;
  else if(((spiCnt_>>8)&3u)==2u)spiData_=transferTouch(value);
  else spiData_=0xFFu;
  if((spiCnt_&(1u<<11))==0){tscPosition_=0;tscSelected_=false;}
  if(spiCnt_&(1u<<14))irq_.raise(interrupts::CpuId::Arm7,1u<<23);
 };
 for(uint32_t offset=0x1C0;offset<=0x1C3;++offset){
  arm7Mmio_.registerRegister(offset,MmioWidth8|MmioWidth16|MmioWidth32,MmioArm7,true,false,
   [this,offset](unsigned width,uint32_t,AccessKind,uint32_t&v){
    v=0;
    for(unsigned lane=0;lane<width;++lane){
     const uint32_t address=offset+lane;
     uint8_t byte=0;
     if(address==0x1C0)byte=uint8_t(spiCnt_);
     else if(address==0x1C1)byte=uint8_t(spiCnt_>>8);
     else if(address==0x1C2)byte=spiData_;
     v|=uint32_t(byte)<<(lane*8u);
    }
    return true;
   },
   [this,offset,transferSpi](unsigned width,uint32_t,AccessKind,uint32_t value){
    bool dataWritten=false;
    for(unsigned lane=0;lane<width;++lane){
     const uint32_t address=offset+lane;
     const uint8_t byte=uint8_t(value>>(lane*8u));
     if(address==0x1C0||address==0x1C1){
      const unsigned shift=(address-0x1C0u)*8u;
      const uint16_t old=spiCnt_;
      uint16_t next=uint16_t((old&~(uint16_t(0xFFu<<shift)))|(uint16_t(byte)<<shift));
      next=uint16_t(next&0xCF03u); // Busy is read-only; unused bits read as zero.
      if((next&(1u<<15))==0||((old^next)&(3u<<8))!=0){tscPosition_=0;tscSelected_=false;}
      spiCnt_=next;
     }else if(address==0x1C2&&!dataWritten){
      transferSpi(byte);
      dataWritten=true;
     }
    }
    return true;
   });
 }
 auto registerTimers=[](MmioRegistry& registry,uint8_t mask,peripherals::TimerBank* bank){
  for(unsigned i=0;i<4;++i){
   const uint32_t base=0x100+i*4;
   registry.registerRegister(base,MmioWidth16,mask,true,false,
    [bank,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=bank->readCounter(i);return true;},
    [bank,i](unsigned,uint32_t,AccessKind,uint32_t v){bank->writeReload(i,uint16_t(v));return true;});
   registry.registerRegister(base+2,MmioWidth16,mask,true,false,
    [bank,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=bank->readControl(i);return true;},
    [bank,i](unsigned,uint32_t,AccessKind,uint32_t v){bank->writeControl(i,uint16_t(v));return true;});
  }
 };
 registerTimers(arm9Mmio_,MmioArm9,arm9Timers_.get());
 registerTimers(arm7Mmio_,MmioArm7,arm7Timers_.get());
 auto registerDma=[](MmioRegistry& registry,uint8_t mask,peripherals::DmaController* dma){
  for(unsigned i=0;i<4;++i){
   const uint32_t base=0x0B0+i*12;
   registry.registerRegister(base,MmioWidth32,mask,true,false,
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=dma->readSource(i);return true;},
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t v){dma->writeSource(i,v);return true;});
   registry.registerRegister(base+4,MmioWidth32,mask,true,false,
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=dma->readDestination(i);return true;},
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t v){dma->writeDestination(i,v);return true;});
   registry.registerRegister(base+8,MmioWidth32,mask,true,false,
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t&v){v=dma->readControl(i);return true;},
    [dma,i](unsigned,uint32_t,AccessKind,uint32_t v){dma->writeControl(i,v);return true;});
  }
 };
 registerDma(arm9Mmio_,MmioArm9,arm9Dma_.get());
 registerDma(arm7Mmio_,MmioArm7,arm7Dma_.get());
 for(unsigned ch=0;ch<16;++ch){
  const uint32_t base=0x400+ch*0x10;
  arm7Mmio_.registerRegister(base,MmioWidth32,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,base](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000000u+base,4,v);});
  arm7Mmio_.registerRegister(base+4,MmioWidth32,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,base](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000000u+base+4,4,v);});
  arm7Mmio_.registerRegister(base+8,MmioWidth16,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,base](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000000u+base+8,2,v);});
  arm7Mmio_.registerRegister(base+10,MmioWidth16,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,base](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000000u+base+10,2,v);});
  arm7Mmio_.registerRegister(base+12,MmioWidth32,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
   [this,base](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000000u+base+12,4,v);});
 }
 arm7Mmio_.registerRegister(0x500,MmioWidth16,MmioArm7,true,false,[](unsigned,uint32_t,AccessKind,uint32_t&v){v=0;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){return spu_->writeRegister(0x04000500u,2,v);});
 arm7Mmio_.registerRegister(0x504,MmioWidth16,MmioArm7,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=soundBias_;return true;},
  [this](unsigned,uint32_t,AccessKind,uint32_t v){soundBias_=uint16_t(v);return true;});


 arm7Mmio_.registerRegister(0x240,MmioWidth8,MmioArm7,true,false,
  [this](unsigned,uint32_t,AccessKind,uint32_t&v){
   const uint32_t c=vramControl_[2],d=vramControl_[3];
   v=((c&0x80u)&&(c&7u)==2u?1u:0u)|((d&0x80u)&&(d&7u)==2u?2u:0u);return true;
  },{});
 arm7Mmio_.registerRegister(0x241,MmioWidth8,2,true,false,
 [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=wramCnt_==0?0:wramCnt_==3?3:wramCnt_;return true;},
 {});
 arm9Io_=std::make_shared<MmioRegion>(arm9Mmio_);arm7Io_=std::make_shared<MmioRegion>(arm7Mmio_);
 auto unmodeled=[](uint32_t o,unsigned w,AccessKind k,bool wr){std::fprintf(stderr,"DSDOU unmodeled MMIO %s: offset=0x%03X width=%u kind=%u\n",wr?"write":"read",o,w,unsigned(k));};
 arm9Mmio_.setUnmodeledAccessHandler(unmodeled);arm7Mmio_.setUnmodeledAccessHandler(unmodeled);
 ready_=mapCommon(arm9_,true)&&mapCommon(arm7_,false);
 auto invalid=[](uint32_t a,unsigned w,AccessKind k,BusError e){std::fprintf(stderr,"DSDOU invalid bus access: addr=0x%08X width=%u kind=%u error=%u\n",a,w,unsigned(k),unsigned(e));};
 arm9_.setInvalidAccessHandler(invalid);arm7_.setInvalidAccessHandler(invalid);
 configureWram(0);
}
DsMemoryMap::~DsMemoryMap()=default;
bool DsMemoryMap::enableHomebrewStackCompatibility(){
 if(!ready_)return false;
 if(homebrewCompatStack_)return true;
 auto backing=std::make_shared<RamRegion>(0x100000u);
 if(!arm9_.map(0x0B000000u,backing))return false;
 homebrewCompatStack_=std::move(backing);
 std::fprintf(stderr,"DSDOU compatibility: mapped 1 MiB ARM9 homebrew stack window at 0x0B000000\n");
 return true;
}
bool DsMemoryMap::writeVramControl(unsigned bank,uint8_t value){
 if(bank>=9)return false;
 const uint32_t mst=(bank==0||bank==1||bank==7||bank==8)?(value&3u):(value&7u);
 const uint32_t ofs=(value>>3)&3u;
 const uint32_t maxMst=bank<=1?3u:(bank<=3?4u:(bank==4?4u:(bank<=6?5u:(bank==7?2u:3u))));
 if(mst>maxMst||((bank<=1)&&mst==2u&&ofs>1u)||((bank==2||bank==3)&&mst==2u&&ofs>1u)||((bank==5||bank==6)&&mst==4u&&ofs>1u)){
  std::fprintf(stderr,"DSDOU rejected VRAMCNT_%c value=0x%02X (invalid MST/OFS)\\n",char('A'+bank),value);
  return false;
 }
 if(value&0x80u){
  VramWindow window{};
  const bool textureMapping=(bank<=6u&&mst==3u);
  const bool bgPaletteMapping=((bank>=4u&&bank<=6u&&mst==4u)||(bank==7u&&mst==2u));
  if(!bankWindow(bank,value,false,window)&&!bankWindow(bank,value,true,window)&&!textureMapping&&!bgPaletteMapping){
   std::fprintf(stderr,"DSDOU rejected VRAMCNT_%c value=0x%02X (enabled mapping not implemented)\\n",char('A'+bank),value);
   return false;
  }
 }
 vramControl_[bank]=uint8_t(value&0x9Fu); // bits 5-6 are unused
 return true;
}
bool DsMemoryMap::routeVram(uint32_t address,unsigned width,AccessKind kind,bool write,uint32_t&value,bool arm7){
 if(write&&width==1&&!arm7)return false; // ARM9 VRAM byte writes are ignored
 bool matched=false;uint32_t combined=0;bool success=true;
 for(unsigned i=0;i<9;++i){
  VramWindow window{};
  if(!bankWindow(i,vramControl_[i],arm7,window))continue;
  const uint64_t first=uint64_t(window.base)+window.offset;
  const uint64_t last=first+kVramSizes[i];
  if(uint64_t(address)<first||uint64_t(address)+width>last)continue;
  const uint32_t offset=uint32_t(uint64_t(address)-first);
  matched=true;
  if(write){
   if(!vramBanks_[i]->write(offset,width,kind,value))success=false;
  }else{
   uint32_t part=0;
   if(!vramBanks_[i]->read(offset,width,kind,part))success=false;
   combined|=part;
  }
 }
 if(!matched||!success)return false;
 if(!write)value=combined;
 return true;
}
bool DsMemoryMap::readTextureImageByte(uint32_t offset,uint8_t& value)const{
 if(offset>=0x80000u)return false;
 const unsigned slot=offset/0x20000u,within=offset%0x20000u;
 for(unsigned bank=0;bank<4;++bank){
  const uint8_t control=vramControl_[bank];
  const uint32_t mst=(bank<=1u)?(control&3u):(control&7u);
  if((control&0x80u)&&mst==3u&&((control>>3)&3u)==slot){
   uint32_t raw=0;if(!vramBanks_[bank]->read(within,1,CpuArm9,raw))return false;
   value=uint8_t(raw);return true;
  }
 }
 return false;
}
bool DsMemoryMap::readTextureImageHalfword(uint32_t offset,uint16_t& value)const{
 if((offset&1u)||offset+2u>0x80000u)return false;
 const unsigned slot=offset/0x20000u,within=offset%0x20000u;
 for(unsigned bank=0;bank<4;++bank){
  const uint8_t control=vramControl_[bank];
  const uint32_t mst=(bank<=1u)?(control&3u):(control&7u);
  if((control&0x80u)&&mst==3u&&((control>>3)&3u)==slot){
   uint32_t raw=0;if(!vramBanks_[bank]->read(within,2,CpuArm9,raw))return false;
   value=uint16_t(raw);return true;
  }
 }
 return false;
}
bool DsMemoryMap::readTexturePaletteHalfword(uint32_t offset,uint16_t& value)const{
 if((offset&1u)||offset+2u>0x18000u)return false;
 const unsigned slot=offset/0x4000u,within=offset%0x4000u;
 for(unsigned bank=4;bank<=6;++bank){
  const uint8_t control=vramControl_[bank];
  if((control&0x80u)==0||(control&7u)!=3u)continue;
  if(bank==4){
   if(slot>=4u)continue;
   uint32_t raw=0;if(!vramBanks_[bank]->read(slot*0x4000u+within,2,CpuArm9,raw))return false;
   value=uint16_t(raw);return true;
  }
  const unsigned ofs=(control>>3)&3u;
  const unsigned mappedSlot=(ofs&1u)+((ofs>>1)&1u)*4u;
  if(slot==mappedSlot){
   uint32_t raw=0;if(!vramBanks_[bank]->read(within,2,CpuArm9,raw))return false;
   value=uint16_t(raw);return true;
  }
 }
 return false;
}
bool DsMemoryMap::readBgExtendedPalette(bool engineB,unsigned slot,uint32_t offset,uint16_t& value)const{
 if(slot>=4u||(offset&1u)||offset+2u>0x2000u)return false;
 if(engineB){
  const uint8_t control=vramControl_[7];
  if((control&0x80u)==0||(control&3u)!=2u)return false;
  uint32_t raw=0;if(!vramBanks_[7]->read(slot*0x2000u+offset,2,CpuArm9,raw))return false;
  value=uint16_t(raw);return true;
 }
 const uint8_t e=vramControl_[4];
 if((e&0x80u)&&(e&7u)==4u){
  uint32_t raw=0;if(!vramBanks_[4]->read(slot*0x2000u+offset,2,CpuArm9,raw))return false;
  value=uint16_t(raw);return true;
 }
 for(unsigned bank=5;bank<=6;++bank){
  const uint8_t control=vramControl_[bank];
  if((control&0x80u)==0||(control&7u)!=4u)continue;
  const unsigned mappedSlot=(bank-5u)+(((control>>3)&1u)*2u);
  if(mappedSlot!=slot)continue;
  uint32_t raw=0;if(!vramBanks_[bank]->read(offset,2,CpuArm9,raw))return false;
  value=uint16_t(raw);return true;
 }
 return false;
}

void DsMemoryMap::setInput(uint16_t keys,uint16_t extKeys,bool touchDown,uint16_t touchX,uint16_t touchY){
 const uint16_t previousKeys=pressedKeys_;
 pressedKeys_=uint16_t(keys&0x03FFu);
 pressedExtKeys_=uint16_t(extKeys&3u);
 touchDown_=touchDown;
 touchX_=uint16_t(touchX&0x0FFFu);
 touchY_=uint16_t(touchY&0x0FFFu);
 if(previousKeys!=pressedKeys_){
  updateKeypadIrq(interrupts::CpuId::Arm9);
  updateKeypadIrq(interrupts::CpuId::Arm7);
 }
}
void DsMemoryMap::updateKeypadIrq(interrupts::CpuId cpu){
 const unsigned index=cpu==interrupts::CpuId::Arm7?1u:0u;
 const uint16_t control=keyCnt_[index],mask=uint16_t(control&0x03FFu);
 if((control&(1u<<15))==0||mask==0)return;
 const uint16_t pressed=uint16_t(pressedKeys_&mask);
 const bool condition=(control&(1u<<14))?pressed==mask:pressed!=0;
 if(condition)irq_.raise(cpu,1u<<12);
}
uint8_t DsMemoryMap::transferTouch(uint8_t value){
 if(value&0x80u){
  const unsigned channel=(value>>4)&7u;
  if(channel==1u)tscResult_=touchDown_?touchY_:0x0FFFu;
  else if(channel==5u)tscResult_=touchDown_?touchX_:0u;
  else if(channel==2u)tscResult_=0;
  else if(channel==3u)tscResult_=touchDown_?0x0100u:0u;
  else if(channel==4u)tscResult_=touchDown_?0x0F00u:0x0FFFu;
  else tscResult_=0x0800u;
  tscPosition_=0;tscSelected_=true;return 0;
 }
 if(!tscSelected_)return 0;
 if(tscPosition_==0){tscPosition_=1;return uint8_t((tscResult_>>5)&0xFFu);}
 if(tscPosition_==1){tscPosition_=2;return uint8_t((tscResult_<<3)&0xFFu);}
 if(tscPosition_!=0xFFu)++tscPosition_;
 return 0;
}
void DsMemoryMap::configureWram(uint8_t mode){wramCnt_=mode&3;}
bool DsMemoryMap::mapCommon(MemoryBus&bus,bool a9){
 auto map=[&](uint32_t base,std::shared_ptr<Region>r){return bus.map(base,std::move(r));};
 auto readCardData=[this,a9](unsigned width,uint32_t offset,AccessKind,uint32_t&value){
  if(offset==0&&width==4){value=ipc_->readFifoReceive(a9?interrupts::CpuId::Arm9:interrupts::CpuId::Arm7);return true;}
  if((width!=1&&width!=2&&width!=4)||offset<0x10u||offset+width>0x14u)return false;
  if(!cardDataLatchValid_){
   if(!cartridge_->readData32(cardDataLatch_))cardDataLatch_=0xFFFFFFFFu;
   cardDataReadMask_=0;cardDataLatchValid_=true;
  }
  value=0;uint8_t lanes=0;
  for(unsigned i=0;i<width;++i){
   const unsigned lane=offset-0x10u+i;
   value|=((cardDataLatch_>>(lane*8u))&0xFFu)<<(i*8u);
   lanes=uint8_t(lanes|(1u<<lane));
  }
  cardDataReadMask_=uint8_t(cardDataReadMask_|lanes);
  if(cardDataReadMask_==0x0Fu)cardDataLatchValid_=false;
  return true;
 };
 auto writeCardData=[](unsigned width,uint32_t offset,AccessKind,uint32_t){
  return (width==1||width==2||width==4)&&offset>=0x10u&&offset+width<=0x14u;
 };
 auto mapGbaSlot=[this,&map,a9](){
  auto rom=std::make_shared<WindowRegion>(0x02000000u,
   [this,a9](uint32_t offset,unsigned width,AccessKind,bool write,uint32_t&value){
    if(write)return true;
    const bool ownsSlot=(((exmemCnt_&0x80u)==0u)==a9);
    if(!ownsSlot){value=0;return true;}
    const unsigned timing=(exmemCnt_>>2)&3u;
    value=0;
    for(unsigned lane=0;lane<width;++lane){
     const uint32_t address=0x08000000u+offset+lane;
     uint16_t half=0xFFFFu;
     if(timing!=3u){
      half=uint16_t((address>>1)&0xFFFFu);
      if(timing==0u)half=uint16_t(half|0xFE08u);
     }
     value|=uint32_t(uint8_t(half>>((address&1u)*8u)))<<(lane*8u);
    }
    return true;
   });
  if(!map(0x08000000u,std::move(rom)))return false;
  auto sram=std::make_shared<WindowRegion>(0x01000000u,
   [this,a9](uint32_t,unsigned width,AccessKind,bool write,uint32_t&value){
    if(write)return true;
    const bool ownsSlot=(((exmemCnt_&0x80u)==0u)==a9);
    value=ownsSlot?(width==1?0xFFu:width==2?0xFFFFu:0xFFFFFFFFu):0u;
    return true;
   });
  return map(0x0A000000u,std::move(sram));
 };
 if(a9){
  if(!map(0x00000000,std::make_shared<WindowRegion>(0x00800000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){if(o>=itcmRegionSize_)return false;o%=uint32_t(itcm_->size);return wr?itcm_->write(o,w,CpuArm9,v):itcm_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x00800000,std::make_shared<WindowRegion>(0x00800000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){const uint32_t address=0x00800000u+o;const bool configured=address>=dtcmRegionBase_&&uint64_t(address)<uint64_t(dtcmRegionBase_)+dtcmRegionSize_;const bool legacyAlias=dtcmRegionBase_==0x027C0000u&&o<dtcm_->size;if(!configured&&!legacyAlias)return false;const uint32_t offset=(configured?address-dtcmRegionBase_:o)%uint32_t(dtcm_->size);return wr?dtcm_->write(offset,w,CpuArm9,v):dtcm_->read(offset,w,CpuArm9,v);})))return false;
  if(!map(0x01000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){if(o>=itcmRegionSize_)return false;o%=uint32_t(itcm_->size);return wr?itcm_->write(o,w,CpuArm9,v):itcm_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0xFFFF0000,std::make_shared<WindowRegion>(0x400,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return wr?itcm_->write(o,w,CpuArm9,v):itcm_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x02000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){
    const uint64_t address=0x02000000ull+o;
    if(address>=dtcmRegionBase_&&address<uint64_t(dtcmRegionBase_)+dtcmRegionSize_){const uint32_t offset=uint32_t((address-dtcmRegionBase_)%dtcm_->size);return wr?dtcm_->write(offset,w,k,v):dtcm_->read(offset,w,k,v);}
    if(!dsiMainRamCompatibility_)o&=0x3FFFFFu;
    return wr?mainRam_->write(o,w,k,v):mainRam_->read(o,w,k,v);})))return false;
  if(!map(0x03000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){const uint8_t m=wramCnt_;unsigned bank=0;uint32_t off=o&0x7fff;if(m==0){bank=(off<0x4000)?0:1;off&=0x3fff;}else if(m==1){bank=1;off&=0x3fff;}else if(m==2){bank=0;off&=0x3fff;}else return false;return wr?wram_[bank]->write(off,w,k,v):wram_[bank]->read(off,w,k,v);})))return false;
  if(!map(0x04000000,arm9Io_))return false;
  if(!map(0x04100000,std::make_shared<StubMmioRegion>(0x1000,readCardData,writeCardData)))return false;
  if(!map(0x05000000,std::make_shared<WindowRegion>(0x2000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){o%=palette_->size;if(wr&&w==1)return false;return wr?palette_->write(o,w,CpuArm9,v):palette_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06000000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06000000u+(o%0x80000u),w,k,wr,v);})))return false;
  if(!map(0x06200000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06200000u+(o%0x20000u),w,k,wr,v);})))return false;
  if(!map(0x06400000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06400000u+(o%0x40000u),w,k,wr,v);})))return false;
  if(!map(0x06600000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06600000u+(o%0x20000u),w,k,wr,v);})))return false;
  if(!map(0x06800000,std::make_shared<WindowRegion>(0x800000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06800000u+o,w,k,wr,v);})))return false;
  if(!map(0x07000000,std::make_shared<WindowRegion>(0x2000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){o%=oam_->size;if(wr&&w==1)return false;return wr?oam_->write(o,w,CpuArm9,v):oam_->read(o,w,CpuArm9,v);})))return false;
  if(!mapGbaSlot())return false;

 }else{
  if(!map(0x00000000,arm7Bios_))return false;
  if(!map(0x02000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){if(!dsiMainRamCompatibility_)o&=0x3FFFFFu;return wr?mainRam_->write(o,w,k,v):mainRam_->read(o,w,k,v);})))return false;
  if(!map(0x03000000,std::make_shared<WindowRegion>(0x00800000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){
   const uint8_t m=wramCnt_;unsigned bank=0;uint32_t off=o&0x7fff;
   if(m==0){off=o&0xffff;return wr?arm7Wram_->write(off,w,k,v):arm7Wram_->read(off,w,k,v);}
   if(m==1)bank=0,off&=0x3fff;
   else if(m==2)bank=1,off&=0x3fff;
   else bank=off<0x4000?0:1,off&=0x3fff;
   return wr?wram_[bank]->write(off,w,k,v):wram_[bank]->read(off,w,k,v);
  })))return false;
  if(!map(0x03800000,arm7Wram_))return false;
  if(!map(0x04000000,arm7Io_))return false;
  if(!map(0x04100000,std::make_shared<StubMmioRegion>(0x1000,readCardData,writeCardData)))return false;
  if(!map(0x06000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind k,bool wr,uint32_t&v){return routeVram(0x06000000u+(o%0x40000u),w,k,wr,v,true);})))return false;
  if(!mapGbaSlot())return false;

 }
 return true;
}
void DsMemoryMap::setDsiMainRamCompatibility(bool enabled){
 if(dsiMainRamCompatibility_==enabled)return;
 if(mainRam_)mainRam_->resize(enabled?0x01000000u:0x00400000u);
 dsiMainRamCompatibility_=enabled;
}
void DsMemoryMap::setArm9TcmRegions(uint32_t dtcmRegion,uint32_t itcmRegion){
 auto decodeSize=[](uint32_t region,uint32_t minimum){const unsigned exponent=std::max(12u,std::min(24u,((region>>1)&0x1Fu)+1u));const uint32_t size=uint32_t(1u<<exponent);return std::max(minimum,std::min(0x01000000u,size));};
 dtcmRegionBase_=dtcmRegion&0xFFFFF000u;dtcmRegionSize_=decodeSize(dtcmRegion,0x4000u);
 itcmRegionSize_=decodeSize(itcmRegion,0x8000u);
}
}

namespace dsdou::memory {
bool DsMemoryMap::loadCartridgeImage(const uint8_t* image,std::size_t size,bool allowRawSecureRead){
 cartridgeLoadError_.clear();
 // The DS Slot-1 protocol owns the normalized ROM bytes; the unrelated GBA Slot-2
 // bus is modeled as no-cartridge open bus. Keep a hard bound before the single ROM copy.
 constexpr std::size_t kMaximumCartridgeBytes=512ull*1024ull*1024ull;
 if(!image){cartridgeLoadError_="cartridge image pointer is null";return false;}
 if(size==0){cartridgeLoadError_="cartridge image is empty";return false;}
 if(size>kMaximumCartridgeBytes||size>UINT32_MAX){cartridgeLoadError_="cartridge image exceeds the 512 MiB safety limit";return false;}
 std::vector<uint8_t> copy(image,image+size);
 if(!cartridge_->load(copy,allowRawSecureRead)){
  cartridgeLoadError_=cartridge_->error().empty()?"cartridge device rejected the image":cartridge_->error();
  return false;
 }
 romCtrlStaging_=0;cardCommand_.fill(0);cardCommandWrittenMask_=0;cardCommandDispatched_=false;romCtrlStartPending_=false;romCtrlPartialCommandAllowed_=false;lastCardCommandError_.clear();cardDataLatch_=0;cardDataReadMask_=0;cardDataLatchValid_=false;
 const std::string identity=rom::sha256Hex(copy.data(),copy.size());
 if(identity.empty()){cartridgeLoadError_="could not compute canonical ROM SHA-256 identity";return false;}
 const auto path=saveDirectory_/(identity+".sav");
 const auto meta=std::filesystem::path(path.string()+".meta");
 uint64_t legacyHash=1469598103934665603ull;
 for(uint8_t b:copy){legacyHash^=b;legacyHash*=1099511628211ull;}
 std::ostringstream legacyName;legacyName<<std::hex<<std::setw(16)<<std::setfill('0')<<legacyHash<<".sav";
 const auto legacyPath=saveDirectory_/legacyName.str();
 std::error_code migrationError;std::filesystem::create_directories(saveDirectory_,migrationError);
 // If the directory is unavailable, preserve P10 startImage semantics:
 // load the machine and report the write failure when the save is flushed.
 auto migrate=[&](const std::filesystem::path&source,const std::filesystem::path&destination){
  std::error_code ec;const bool sourceExists=std::filesystem::exists(source,ec);if(ec)return false;if(!sourceExists)return true;
  const bool destinationExists=std::filesystem::exists(destination,ec);if(ec)return false;if(destinationExists)return true;
  auto temporary=destination;temporary+=".migrate.tmp";
  std::filesystem::copy_file(source,temporary,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return false;
  std::filesystem::rename(temporary,destination,ec);
  if(ec){const auto failure=ec;std::error_code ignored;std::filesystem::remove(temporary,ignored);ec=failure;return false;}
  return true;
 };
 if(!migrationError&&(!migrate(legacyPath,path)||!migrate(std::filesystem::path(legacyPath.string()+".meta"),meta))){
  cartridgeLoadError_="could not migrate legacy FNV-1a save to canonical SHA-256 path";return false;
 }
 p7::BackupProfile profile=p7::detectBackupProfile(copy.data(),copy.size());
 {
  std::ifstream in(meta);
  unsigned storedType=0;size_t storedSize=0;
  if(in>>storedType>>storedSize&&storedType<=2u){
   auto stored=static_cast<p7::BackupType>(storedType);
   p7::BackupMemory probe(stored,storedSize,path);
   if(probe.valid())profile={stored,storedSize,true};
  }
 }
 backup_=std::make_unique<p7::BackupMemory>(profile.type,profile.size,path);
 if(!backup_->valid())return false;
 std::error_code ec;std::filesystem::create_directories(saveDirectory_,ec);
 if(!ec){
  auto tmp=meta;tmp+=".tmp";
  {std::ofstream out(tmp,std::ios::trunc);if(out){out<<unsigned(profile.type)<<" "<<profile.size<<"\\n";out.flush();}}
  if(std::filesystem::exists(tmp,ec)&&!ec){std::filesystem::rename(tmp,meta,ec);if(ec){std::filesystem::remove(meta,ec);ec.clear();std::filesystem::rename(tmp,meta,ec);}}
 }
 ec.clear();if(std::filesystem::exists(path,ec)&&!ec)backup_->load();
 return true;
}
}
