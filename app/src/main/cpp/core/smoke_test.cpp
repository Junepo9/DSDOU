#include "smoke_test.h"
#include "memory/memory_bus.h"
#include "memory/region.h"
#include <memory>
namespace dsdou{
bool nativeSmokeTestCore(){using namespace memory;auto ram=std::make_shared<RamRegion>(16);MemoryBus bus(AlignmentPolicy::Allow);if(!bus.map(0x1000,ram))return false;if(!bus.write32(0x1000,0xD5D0A123,CpuArm9))return false;uint32_t value=0;return bus.read32(0x1000,value,CpuArm7)&&value==0xD5D0A123;}
}
