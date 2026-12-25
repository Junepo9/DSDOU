#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
namespace dsdou::memory {
enum AccessKind:uint8_t{CpuArm9=0,CpuArm7=1,Dma=2,DmaArm9=3,DmaArm7=4};
enum Access:uint8_t{Read=1,Write=2,Execute=4};
enum class BusError:uint8_t{None,Unmapped,OutOfBounds,Permission,Alignment,HandlerFailure};
struct Region {
 uint32_t guestBase; uint32_t size; uint64_t physicalIdentity; uint8_t permissions;
 explicit Region(uint32_t n,uint8_t p=Read|Write|Execute,uint64_t identity=0);
 virtual ~Region()=default;
 virtual bool read(uint32_t offset,unsigned width,AccessKind kind,uint32_t& value)=0;
 virtual bool write(uint32_t offset,unsigned width,AccessKind kind,uint32_t value)=0;
};
class RamRegion final:public Region{
public: explicit RamRegion(uint32_t size,uint64_t identity=0);
 bool read(uint32_t,unsigned,AccessKind,uint32_t&)override;
 bool write(uint32_t,unsigned,AccessKind,uint32_t)override;
 void resize(uint32_t newSize){data.resize(newSize,0);size=newSize;}
 std::vector<uint8_t>& bytes(){return data;} const std::vector<uint8_t>& bytes()const{return data;}
private:std::vector<uint8_t> data;
};
}
