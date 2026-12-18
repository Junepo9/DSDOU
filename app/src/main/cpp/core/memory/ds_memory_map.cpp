#include "ds_memory_map.h"
#include <cstdio>
namespace dsdou::memory {
namespace {constexpr uint8_t kBoth=3;constexpr uint64_t kMain=0x4D41494E,kItcm=0x4954434D,kDtcm=0x4454434D,kA7=0x41524D375752414D,kW0=0x5752414D30,kW1=0x5752414D31;}
WindowRegion::WindowRegion(uint32_t n,Translate t):Region(n,Read|Write|Execute),translate_(std::move(t)){}
bool WindowRegion::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){uint32_t p=0;if(!translate_(o,w,k,false,p))return false;v=p;return true;}
bool WindowRegion::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){uint32_t p=v;if(!translate_(o,w,k,true,p))return false;return true;}
DsMemoryMap::DsMemoryMap(){
 mainRam_=std::make_shared<RamRegion>(0x400000,kMain);
 itcm_=std::make_shared<RamRegion>(0x8000,kItcm);
 dtcm_=std::make_shared<RamRegion>(0x4000,kDtcm);
 arm7Wram_=std::make_shared<RamRegion>(0x10000,kA7);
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
 cartRom_=std::make_shared<RamRegion>(0x1000000);
 cartSram_=std::make_shared<RamRegion>(0x10000);
 arm9Mmio_.registerRegister(0x247,MmioWidth8,kBoth,true,false,
 [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=wramCnt_&3;return true;},
 [this](unsigned,uint32_t,AccessKind,uint32_t v){configureWram(uint8_t(v&3));return true;});
 arm7Mmio_.registerRegister(0x241,MmioWidth8,2,true,false,
 [this](unsigned,uint32_t,AccessKind,uint32_t&v){v=wramCnt_==0?0:wramCnt_==3?3:wramCnt_;return true;},
 [](unsigned,uint32_t,AccessKind,uint32_t){return true;});
 arm9Io_=std::make_shared<MmioRegion>(arm9Mmio_);arm7Io_=std::make_shared<MmioRegion>(arm7Mmio_);
 auto unmodeled=[](uint32_t o,unsigned w,AccessKind k,bool wr){std::fprintf(stderr,"DSDOU unmodeled MMIO %s: offset=0x%03X width=%u kind=%u\n",wr?"write":"read",o,w,unsigned(k));};
 arm9Mmio_.setUnmodeledAccessHandler(unmodeled);arm7Mmio_.setUnmodeledAccessHandler(unmodeled);
 ready_=mapCommon(arm9_,true)&&mapCommon(arm7_,false);
 auto invalid=[](uint32_t a,unsigned w,AccessKind k,BusError e){std::fprintf(stderr,"DSDOU invalid bus access: addr=0x%08X width=%u kind=%u error=%u\n",a,w,unsigned(k),unsigned(e));};
 arm9_.setInvalidAccessHandler(invalid);arm7_.setInvalidAccessHandler(invalid);
 configureWram(0);
}
void DsMemoryMap::configureWram(uint8_t mode){wramCnt_=mode&3;}
bool DsMemoryMap::mapCommon(MemoryBus&bus,bool a9){
 auto map=[&](uint32_t base,std::shared_ptr<Region>r){return bus.map(base,std::move(r));};
 if(a9){
  if(!map(0x00000000,itcm_))return false;
  if(!map(0x00800000,dtcm_))return false;
  if(!map(0x01000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o&=0x7fff;if(wr)return itcm_->write(o,w,CpuArm9,v);return itcm_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x02000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o&=0x3fffff;return wr?mainRam_->write(o,w,CpuArm9,v):mainRam_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x03000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){const uint8_t m=wramCnt_;unsigned bank=0;uint32_t off=o&0x7fff;if(m==0){bank=(off<0x4000)?0:1;off&=0x3fff;}else if(m==1){bank=1;off&=0x3fff;}else if(m==2){bank=0;off&=0x3fff;}else return false;return wr?wram_[bank]->write(off,w,CpuArm9,v):wram_[bank]->read(off,w,CpuArm9,v);})))return false;
  if(!map(0x04000000,arm9Io_))return false;
  if(!map(0x05000000,std::make_shared<WindowRegion>(0x2000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=palette_->size;return wr?palette_->write(o,w,CpuArm9,v):palette_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06000000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=vramBgA_->size;return wr?vramBgA_->write(o,w,CpuArm9,v):vramBgA_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06200000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=vramBgB_->size;return wr?vramBgB_->write(o,w,CpuArm9,v):vramBgB_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06400000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=vramObjA_->size;return wr?vramObjA_->write(o,w,CpuArm9,v):vramObjA_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06600000,std::make_shared<WindowRegion>(0x200000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=vramObjB_->size;return wr?vramObjB_->write(o,w,CpuArm9,v):vramObjB_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x06800000,std::make_shared<WindowRegion>(0x800000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=vramLcdc_->size;return wr?vramLcdc_->write(o,w,CpuArm9,v):vramLcdc_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x07000000,std::make_shared<WindowRegion>(0x2000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=oam_->size;return wr?oam_->write(o,w,CpuArm9,v):oam_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x08000000,std::make_shared<WindowRegion>(0x02000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=cartRom_->size;return wr?false:cartRom_->read(o,w,CpuArm9,v);})))return false;
  if(!map(0x0A000000,std::make_shared<WindowRegion>(0x10000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){return wr?cartSram_->write(o,w,CpuArm9,v):cartSram_->read(o,w,CpuArm9,v);})))return false;
 }else{
  if(!map(0x02000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o&=0x3fffff;return wr?mainRam_->write(o,w,CpuArm7,v):mainRam_->read(o,w,CpuArm7,v);})))return false;
  if(!map(0x03000000,std::make_shared<WindowRegion>(0x00800000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){
   const uint8_t m=wramCnt_;unsigned bank=0;uint32_t off=o&0x7fff;
   if(m==0){off=o&0xffff;return wr?arm7Wram_->write(off,w,CpuArm7,v):arm7Wram_->read(off,w,CpuArm7,v);}
   if(m==1)bank=0,off&=0x3fff;
   else if(m==2)bank=1,off&=0x3fff;
   else bank=off<0x4000?0:1,off&=0x3fff;
   return wr?wram_[bank]->write(off,w,CpuArm7,v):wram_[bank]->read(off,w,CpuArm7,v);
  })))return false;
  if(!map(0x03800000,arm7Wram_))return false;
  if(!map(0x04000000,arm7Io_))return false;
  if(!map(0x06000000,std::make_shared<WindowRegion>(0x01000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=arm7Vram_->size;return wr?arm7Vram_->write(o,w,CpuArm7,v):arm7Vram_->read(o,w,CpuArm7,v);})))return false;
  if(!map(0x08000000,std::make_shared<WindowRegion>(0x02000000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){o%=cartRom_->size;return wr?false:cartRom_->read(o,w,CpuArm7,v);})))return false;
  if(!map(0x0A000000,std::make_shared<WindowRegion>(0x10000,[this](uint32_t o,unsigned w,AccessKind,bool wr,uint32_t&v){return wr?cartSram_->write(o,w,CpuArm7,v):cartSram_->read(o,w,CpuArm7,v);})))return false;
 }
 return true;
}
}
