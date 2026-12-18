#pragma once
#include "region.h"
#include <functional>
#include <vector>
namespace dsdou::memory {
constexpr uint8_t MmioArm9=1;constexpr uint8_t MmioArm7=2;
enum MmioWidth:uint8_t{MmioWidth8=1,MmioWidth16=2,MmioWidth32=4};
struct MmioRegister{
 uint32_t offset;uint8_t widths;uint8_t cpuMask;bool cpuAccess;bool dmaAccess;
 std::function<bool(unsigned,uint32_t,AccessKind,uint32_t&)> read;
 std::function<bool(unsigned,uint32_t,AccessKind,uint32_t)> write;
};
class MmioRegistry{
public:
 using UnmodeledHandler=std::function<void(uint32_t,unsigned,AccessKind,bool)>;
 explicit MmioRegistry(uint32_t size):size_(size){}\n uint32_t size()const{return size_;}
 bool registerRegister(uint32_t,uint8_t,uint8_t,bool,bool,
  std::function<bool(unsigned,uint32_t,AccessKind,uint32_t&)>,
  std::function<bool(unsigned,uint32_t,AccessKind,uint32_t)>);
 void setUnmodeledAccessHandler(UnmodeledHandler h){unmodeled_=std::move(h);}
 bool read(uint32_t,unsigned,AccessKind,uint32_t&);
 bool write(uint32_t,unsigned,AccessKind,uint32_t);
private:uint32_t size_;std::vector<MmioRegister> registers_;UnmodeledHandler unmodeled_;
 bool valid(const MmioRegister&,unsigned,AccessKind)const;
};
class StubMmioRegion final:public Region{
public:
 using ReadHandler=std::function<bool(unsigned,uint32_t,AccessKind,uint32_t&)>;
 using WriteHandler=std::function<bool(unsigned,uint32_t,AccessKind,uint32_t)>;
 StubMmioRegion(uint32_t,ReadHandler,WriteHandler,uint64_t identity=0);
 bool read(uint32_t,unsigned,AccessKind,uint32_t&)override;
 bool write(uint32_t,unsigned,AccessKind,uint32_t)override;
private:ReadHandler onRead_;WriteHandler onWrite_;
};
class MmioRegion final:public Region{
public:explicit MmioRegion(MmioRegistry&);bool read(uint32_t,unsigned,AccessKind,uint32_t&)override;bool write(uint32_t,unsigned,AccessKind,uint32_t)override;
private:MmioRegistry& registry_;
};
}
