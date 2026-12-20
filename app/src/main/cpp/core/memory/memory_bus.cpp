#include "memory_bus.h"
namespace dsdou::memory{
bool MemoryBus::map(uint32_t base,std::shared_ptr<Region> r){if(!r||!r->size||uint64_t(base)+r->size>0x100000000ull)return false;uint64_t end=uint64_t(base)+r->size;for(auto&m:mappings)if(uint64_t(base)<m.end&&end>m.base)return false;mappings.push_back({base,end,std::move(r)});return true;}
bool MemoryBus::access(uint32_t a,unsigned w,bool wr,uint32_t&v,AccessKind k){lastFault_={};auto fail=[&](BusError e){lastFault_={true,a,w,k,wr?BusAccessType::Write:BusAccessType::Read,e};if(invalid)invalid(a,w,k,e);return false;};if(w!=1&&w!=2&&w!=4)return fail(BusError::HandlerFailure);if(alignment==AlignmentPolicy::Strict&&w>1&&(a&(w-1)))return fail(BusError::Alignment);
for(auto&m:mappings)if(a>=m.base&&uint64_t(a)<m.end){if(uint64_t(a)+w>m.end)return fail(BusError::OutOfBounds);auto&r=*m.region;uint8_t perm=wr?Write:Read;if(!(r.permissions&perm))return fail(BusError::Permission);uint32_t off=a-m.base;
if(!wr&&alignment==AlignmentPolicy::Arm9RotateWord&&w==4&&(a&3)){uint32_t raw=0;if(!r.read(off&~3u,4,k,raw))return fail(BusError::HandlerFailure);unsigned rot=(a&3)*8;v=(raw>>rot)|(raw<<(32-rot));return true;}
bool ok=wr?r.write(off,w,k,v):r.read(off,w,k,v);if(!ok)return fail(BusError::HandlerFailure);return true;}return fail(BusError::Unmapped);}
bool MemoryBus::fetch16(uint32_t a,uint16_t&v,AccessKind k){
 lastFault_={};auto fail=[&](BusError e){lastFault_={true,a,2,k,BusAccessType::Fetch,e};if(invalid)invalid(a,2,k,e);return false;};
 if(a&1u)return fail(BusError::Alignment);
 for(auto&m:mappings)if(a>=m.base&&uint64_t(a)<m.end){if(uint64_t(a)+2>m.end)return fail(BusError::OutOfBounds);auto&r=*m.region;if(!(r.permissions&Execute))return fail(BusError::Permission);uint32_t raw=0;if(!r.read(a-m.base,2,k,raw))return fail(BusError::HandlerFailure);v=uint16_t(raw);return true;}
 return fail(BusError::Unmapped);
}
bool MemoryBus::fetch32(uint32_t a,uint32_t&v,AccessKind k){
 lastFault_={};auto fail=[&](BusError e){lastFault_={true,a,4,k,BusAccessType::Fetch,e};if(invalid)invalid(a,4,k,e);return false;};
 if(a&3u)return fail(BusError::Alignment);
 for(auto&m:mappings)if(a>=m.base&&uint64_t(a)<m.end){
  if(uint64_t(a)+4>m.end)return fail(BusError::OutOfBounds);
  auto&r=*m.region;if(!(r.permissions&Execute))return fail(BusError::Permission);
  if(!r.read(a-m.base,4,k,v))return fail(BusError::HandlerFailure);
  return true;
 }
 return fail(BusError::Unmapped);
}
bool MemoryBus::read8(uint32_t a,uint8_t&v,AccessKind k){uint32_t x;if(!access(a,1,false,x,k))return false;v=uint8_t(x);return true;}bool MemoryBus::read16(uint32_t a,uint16_t&v,AccessKind k){uint32_t x;if(!access(a,2,false,x,k))return false;v=uint16_t(x);return true;}bool MemoryBus::read32(uint32_t a,uint32_t&v,AccessKind k){return access(a,4,false,v,k);}
bool MemoryBus::readS8(uint32_t a,int8_t&v,AccessKind k){uint8_t x;if(!read8(a,x,k))return false;v=static_cast<int8_t>(x);return true;}bool MemoryBus::readS16(uint32_t a,int16_t&v,AccessKind k){uint16_t x;if(!read16(a,x,k))return false;v=static_cast<int16_t>(x);return true;}bool MemoryBus::readS32(uint32_t a,int32_t&v,AccessKind k){uint32_t x;if(!read32(a,x,k))return false;v=static_cast<int32_t>(x);return true;}
bool MemoryBus::write8(uint32_t a,uint8_t v,AccessKind k){uint32_t x=v;return access(a,1,true,x,k);}bool MemoryBus::write16(uint32_t a,uint16_t v,AccessKind k){uint32_t x=v;return access(a,2,true,x,k);}bool MemoryBus::write32(uint32_t a,uint32_t v,AccessKind k){return access(a,4,true,v,k);}
}
