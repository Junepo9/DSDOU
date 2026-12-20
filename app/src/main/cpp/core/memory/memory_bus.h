#pragma once
#include "region.h"
#include <functional>
#include <memory>
#include <vector>
namespace dsdou::memory {
enum class BusAccessType:uint8_t{None,Fetch,Read,Write};
struct BusFault{bool valid=false;uint32_t address=0;unsigned width=0;AccessKind master=CpuArm9;BusAccessType type=BusAccessType::None;BusError error=BusError::None;};
enum class AlignmentPolicy{Strict,Arm9RotateWord,Allow};
class MemoryBus{
public:
 using InvalidAccess=std::function<void(uint32_t,unsigned,AccessKind,BusError)>;
 explicit MemoryBus(AlignmentPolicy p=AlignmentPolicy::Strict):alignment(p){}
 bool map(uint32_t base,std::shared_ptr<Region> region);
 void setInvalidAccessHandler(InvalidAccess h){invalid=std::move(h);}
 const BusFault& lastFault()const{return lastFault_;}
 bool fetch16(uint32_t,uint16_t&,AccessKind);bool fetch32(uint32_t,uint32_t&,AccessKind);
 bool read8(uint32_t,uint8_t&,AccessKind);bool read16(uint32_t,uint16_t&,AccessKind);bool read32(uint32_t,uint32_t&,AccessKind);
 bool readS8(uint32_t,int8_t&,AccessKind);bool readS16(uint32_t,int16_t&,AccessKind);bool readS32(uint32_t,int32_t&,AccessKind);
 bool write8(uint32_t,uint8_t,AccessKind);bool write16(uint32_t,uint16_t,AccessKind);bool write32(uint32_t,uint32_t,AccessKind);
private:
 struct Mapping{uint32_t base;uint64_t end;std::shared_ptr<Region> region;};
 AlignmentPolicy alignment;InvalidAccess invalid;std::vector<Mapping> mappings;BusFault lastFault_{};
 bool access(uint32_t,unsigned,bool,uint32_t&,AccessKind);
};
}
