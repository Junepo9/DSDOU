#include "region.h"
namespace dsdou::memory {
Region::Region(uint32_t n,uint8_t p,uint64_t id):guestBase(0),size(n),physicalIdentity(id?id:reinterpret_cast<uintptr_t>(this)),permissions(p){}
RamRegion::RamRegion(uint32_t n,uint64_t id):Region(n,Read|Write|Execute,id),data(n){}
bool RamRegion::read(uint32_t o,unsigned w,AccessKind,uint32_t&v){if((w!=1&&w!=2&&w!=4)||o>size||w>size-o)return false;v=0;for(unsigned i=0;i<w;++i)v|=uint32_t(data[o+i])<<(8*i);return true;}
bool RamRegion::write(uint32_t o,unsigned w,AccessKind,uint32_t v){if((w!=1&&w!=2&&w!=4)||o>size||w>size-o)return false;for(unsigned i=0;i<w;++i)data[o+i]=uint8_t(v>>(8*i));return true;}
}
