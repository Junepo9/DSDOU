#pragma once
#include "region.h"
namespace dsdou::memory {
class StubMmioRegion final:public Region{
public:
 using ReadHandler=std::function<bool(unsigned,uint32_t,AccessKind,uint32_t&)>;
 using WriteHandler=std::function<bool(unsigned,uint32_t,AccessKind,uint32_t)>;
 StubMmioRegion(uint32_t size,ReadHandler r,WriteHandler w,uint64_t identity=0);
 bool read(uint32_t,unsigned,AccessKind,uint32_t&)override;
 bool write(uint32_t,unsigned,AccessKind,uint32_t)override;
private:ReadHandler onRead;WriteHandler onWrite;
};
}
