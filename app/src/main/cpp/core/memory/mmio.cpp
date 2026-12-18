#include "mmio.h"
#include <utility>
namespace dsdou::memory {
bool MmioRegistry::registerRegister(uint32_t o,uint8_t widths,uint8_t cpuMask,bool cpu,bool dma,
 std::function<bool(unsigned,uint32_t,AccessKind,uint32_t&)> r,
 std::function<bool(unsigned,uint32_t,AccessKind,uint32_t)> w){
 if(o>=size_||!widths||(widths&uint8_t(~7u))||(!r&&!w))return false;
 for(const auto&x:registers_)if(x.offset==o)return false;
 registers_.push_back({o,widths,cpuMask,cpu,dma,std::move(r),std::move(w)});return true;
}
bool MmioRegistry::valid(const MmioRegister&r,unsigned w,AccessKind k)const{
 const uint8_t bit=(k==CpuArm9||k==DmaArm9)?1:(k==CpuArm7||k==DmaArm7)?2:0;
 const uint8_t width=static_cast<uint8_t>(w);
 const bool dma=(k==Dma||k==DmaArm9||k==DmaArm7);return (w==1||w==2||w==4)&&((r.offset&(w-1))==0)&&uint64_t(r.offset)+w<=size_&&(r.widths&width)&&((r.cpuMask&bit)!=0)&&(dma?r.dmaAccess:r.cpuAccess);
}
bool MmioRegistry::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){
 for(auto&r:registers_)if(r.offset==o){if(!valid(r,w,k)||!r.read)return false;return r.read(w,o,k,v);}
 if(unmodeled_)unmodeled_(o,w,k,false);v=0;return true;
}
bool MmioRegistry::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){
 for(auto&r:registers_)if(r.offset==o){if(!valid(r,w,k)||!r.write)return false;return r.write(w,o,k,v);}
 if(unmodeled_)unmodeled_(o,w,k,true);return true;
}
StubMmioRegion::StubMmioRegion(uint32_t n,ReadHandler r,WriteHandler w,uint64_t id):Region(n,Read|Write,id),onRead_(std::move(r)),onWrite_(std::move(w)){}
bool StubMmioRegion::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){return onRead_&&onRead_(w,o,k,v);}
bool StubMmioRegion::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){return onWrite_&&onWrite_(w,o,k,v);}
MmioRegion::MmioRegion(MmioRegistry&r):Region(r.size(),Read|Write),registry_(r){}
bool MmioRegion::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){return registry_.read(o,w,k,v);}
bool MmioRegion::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){return registry_.write(o,w,k,v);}
}
