#include "mmio.h"
namespace dsdou::memory {
StubMmioRegion::StubMmioRegion(uint32_t n,ReadHandler r,WriteHandler w,uint64_t id):Region(n,Read|Write,id),onRead(std::move(r)),onWrite(std::move(w)){}
bool StubMmioRegion::read(uint32_t o,unsigned w,AccessKind k,uint32_t&v){return onRead&&onRead(w,o,k,v);}
bool StubMmioRegion::write(uint32_t o,unsigned w,AccessKind k,uint32_t v){return onWrite&&onWrite(w,o,k,v);}
}
