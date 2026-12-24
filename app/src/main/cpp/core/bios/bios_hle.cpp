#include "bios_hle.h"
#include <algorithm>
#include <limits>

namespace dsdou::bios {
namespace {
interrupts::CpuId cpuFor(memory::AccessKind kind) {
    return kind == memory::CpuArm7 || kind == memory::DmaArm7
        ? interrupts::CpuId::Arm7 : interrupts::CpuId::Arm9;
}
uint32_t integerSqrt(uint32_t value) {
    uint64_t low = 0, high = 65536;
    while (low + 1 < high) {
        const uint64_t mid = (low + high) / 2;
        if (mid * mid <= value) low = mid;
        else high = mid;
    }
    return static_cast<uint32_t>(low);
}
}

HleResult BiosHle::cpuSet(std::array<uint32_t,16>& r, memory::MemoryBus& bus,
                          memory::AccessKind access, bool fast) {
    const uint32_t mode = r[2];
    const bool fill = (mode & (1u << 24)) != 0;
    const unsigned width = fast || (mode & (1u << 26)) ? 4u : 2u;
    const uint32_t count = mode & 0x001FFFFFu;
    if ((r[0] & (width - 1u)) || (r[1] & (width - 1u)))
        return {HleStatus::InvalidArgument, 0};
    if (fast && width != 4u) return {HleStatus::InvalidArgument, 0};

    uint32_t fillValue = 0;
    if (fill && count) {
        const bool ok = width == 4u ? bus.read32(r[0], fillValue, access)
                                    : [&] {
                                        uint16_t v = 0;
                                        const bool readOk = bus.read16(r[0], v, access);
                                        fillValue = v;
                                        return readOk;
                                      }();
        if (!ok) return {HleStatus::InvalidMemory, 0};
    }
    uint32_t source = r[0], destination = r[1];
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t value = fillValue;
        if (!fill) {
            const bool ok = width == 4u ? bus.read32(source, value, access)
                                        : [&] {
                                            uint16_t v = 0;
                                            const bool readOk = bus.read16(source, v, access);
                                            value = v;
                                            return readOk;
                                          }();
            if (!ok) return {HleStatus::InvalidMemory, 0};
        }
        const bool ok = width == 4u ? bus.write32(destination, value, access)
                                    : bus.write16(destination, static_cast<uint16_t>(value), access);
        if (!ok) return {HleStatus::InvalidMemory, 0};
        if (!fill) source += width;
        destination += width;
    }
    return {HleStatus::Handled, uint64_t(count) * (fast ? 1u : 2u)};
}

HleResult BiosHle::waitInterrupt(std::array<uint32_t,16>& r, memory::MemoryBus& bus,
                                 memory::AccessKind access, interrupts::IrqController& irq,
                                 interrupts::CpuId cpu, bool vblank) {
    const uint32_t discard = vblank ? 1u : r[0];
    const uint32_t mask = vblank ? 1u : r[1];
    irq.writeIme(cpu, 1);
    uint32_t flags = 0;
    const uint32_t address = irqCheckAddress(cpu);
    if (!bus.read32(address, flags, access)) {
        // Preserve direct HLE callers that provide a partial bus without the BIOS flag RAM.
        if (discard) irq.writeIf(cpu, mask);
        return !discard && (irq.readIf(cpu) & mask) != 0
            ? HleResult{HleStatus::Handled, 0} : HleResult{HleStatus::Waiting, 0};
    }
    if (discard) {
        flags &= ~mask;
        irq.writeIf(cpu, mask);
        if (!bus.write32(address, flags, access)) return {HleStatus::InvalidMemory, 0};
    } else if ((flags & mask) != 0) {
        flags &= ~mask;
        if (!bus.write32(address, flags, access)) return {HleStatus::InvalidMemory, 0};
        return {HleStatus::Handled, 0};
    }
    return {HleStatus::Waiting, 0};
}

HleResult BiosHle::pollInterruptWait(uint32_t mask, interrupts::IrqController& irq, interrupts::CpuId cpu) {
    return (irq.readIf(cpu) & mask) != 0 ? HleResult{HleStatus::Handled, 0}
                                         : HleResult{HleStatus::Waiting, 0};
}

HleResult BiosHle::execute(uint8_t swi, std::array<uint32_t,16>& r,
                           memory::MemoryBus& bus, memory::AccessKind access,
                           interrupts::IrqController& irq) {
    const auto cpu = cpuFor(access);
    switch (swi) {
    case 0x03: { // WaitByLoop: deterministic estimate, not BIOS-cycle emulation.
        if (r[0] == 0 || r[0] > 0x7FFFFFFFu) return {HleStatus::InvalidArgument, 0};
        return {HleStatus::Handled, uint64_t(r[0]) * 2u};
    }
    case 0x04: return waitInterrupt(r, bus, access, irq, cpu, false);
    case 0x05: return waitInterrupt(r, bus, access, irq, cpu, true);
    case 0x06:
        return irq.pendingEnabled(cpu) ? HleResult{HleStatus::Handled, 0}
                                       : HleResult{HleStatus::Waiting, 0};
    case 0x07: // NDS7 Sleep. Power-state/lid wake behavior is not modeled; resume deterministically.
        return cpu == interrupts::CpuId::Arm7
            ? HleResult{HleStatus::Handled, 0}
            : HleResult{HleStatus::Unimplemented, 0};
    case 0x08: { // NDS7 SoundBias; absent from the NDS9 BIOS.
        if (cpu != interrupts::CpuId::Arm7) return {HleStatus::Unimplemented, 0};
        uint16_t current = 0;
        if (!bus.read16(0x04000504u, current, access)) return {HleStatus::InvalidMemory, 0};
        const uint16_t target = r[0] == 0 ? 0u : 0x0200u;
        const uint16_t next = uint16_t((current & 0xFC00u) | target);
        if (!bus.write16(0x04000504u, next, access)) return {HleStatus::InvalidMemory, 0};
        const uint64_t oldBias = current & 0x03FFu;
        const uint64_t distance = oldBias > target ? oldBias - target : target - oldBias;
        // r1 is the deterministic delay count per bias step. The final register
        // value is applied immediately; guest scheduler time accounts for the delay.
        // delay uses the same units as SWI 0x03 (two ARM7 cycles per unit).
        return {HleStatus::Handled, std::min<uint64_t>(distance * uint64_t(r[1]) * 2u, UINT32_MAX)};
    }
    case 0x09: {
        const int32_t numerator = static_cast<int32_t>(r[0]);
        const int32_t denominator = static_cast<int32_t>(r[1]);
        if (denominator == 0) return {HleStatus::DivideByZero, 0};
        int32_t quotient = 0, remainder = 0;
        if (numerator == std::numeric_limits<int32_t>::min() && denominator == -1) {
            quotient = std::numeric_limits<int32_t>::min();
            remainder = 0;
        } else {
            quotient = numerator / denominator;
            remainder = numerator % denominator;
        }
        r[0] = static_cast<uint32_t>(quotient);
        r[1] = static_cast<uint32_t>(remainder);
        r[3] = quotient < 0 ? 0u - static_cast<uint32_t>(quotient)
                            : static_cast<uint32_t>(quotient);
        return {HleStatus::Handled, 0};
    }
    case 0x0B: return cpuSet(r, bus, access, false);
    case 0x0C: return cpuSet(r, bus, access, true);
    case 0x0D:
        r[0] = integerSqrt(r[0]);
        return {HleStatus::Handled, 0};
    case 0x11: { // LZ77UnCompReadNormalWrite8bit (NDS/GBA SWI 11h)
        uint32_t header=0;
        if((r[0]&3u)!=0||!bus.read32(r[0],header,access))
            return {HleStatus::InvalidMemory,0};
        if((header&0xFFu)!=0x10u)return {HleStatus::InvalidArgument,0};
        const uint32_t outputSize=header>>8;
        if(outputSize==0||outputSize>0x01000000u)return {HleStatus::InvalidArgument,0};
        uint32_t source=r[0]+4u,produced=0;
        while(produced<outputSize){
            uint8_t flags=0;
            if(!bus.read8(source++,flags,access))return {HleStatus::InvalidMemory,0};
            for(unsigned bit=0;bit<8&&produced<outputSize;++bit){
                if((flags&(0x80u>>bit))==0){
                    uint8_t value=0;if(!bus.read8(source++,value,access)||!bus.write8(r[1]+produced++,value,access))
                        return {HleStatus::InvalidMemory,0};
                }else{
                    uint8_t hi=0,lo=0;
                    if(!bus.read8(source++,hi,access)||!bus.read8(source++,lo,access))
                        return {HleStatus::InvalidMemory,0};
                    const uint32_t length=(hi>>4)+3u;
                    const uint32_t displacement=(((uint32_t(hi)&15u)<<8)|lo)+1u;
                    if(displacement>produced)return {HleStatus::InvalidArgument,0};
                    for(uint32_t n=0;n<length&&produced<outputSize;++n){
                        uint8_t value=0;
                        if(!bus.read8(r[1]+produced-displacement,value,access)||
                           !bus.write8(r[1]+produced,value,access))
                            return {HleStatus::InvalidMemory,0};
                        ++produced;
                    }
                }
            }
        }
        return {HleStatus::Handled,uint64_t(outputSize)};
    }
    case 0x10: { // BitUnPack (NDS/GBA SWI 10h)
        uint16_t sourceBytes=0;uint8_t sourceBits=0,destinationBits=0;uint32_t info=0;
        if(!bus.read16(r[2],sourceBytes,access)||
           !bus.read8(r[2]+2,sourceBits,access)||
           !bus.read8(r[2]+3,destinationBits,access)||
           !bus.read32(r[2]+4,info,access))
            return {HleStatus::InvalidMemory,0};
        const auto validWidth=[](unsigned w){return w==1||w==2||w==4||w==8||w==16||w==32;};
        if(!(sourceBits==1||sourceBits==2||sourceBits==4||sourceBits==8)||
           !validWidth(destinationBits)||sourceBits>destinationBits||
           (r[1]&3u)!=0)
            return {HleStatus::InvalidArgument,0};
        const uint32_t units=uint32_t(sourceBytes)*8u/sourceBits;
        const uint32_t perWord=32u/destinationBits;
        if(units==0||units%perWord!=0)
            return {HleStatus::InvalidArgument,0};
        const uint32_t sourceMask=(1u<<sourceBits)-1u;
        const uint32_t destinationMask=destinationBits==32?0xFFFFFFFFu:((1u<<destinationBits)-1u);
        const uint32_t offset=info&0x7FFFFFFFu;
        const bool offsetZero=(info&0x80000000u)!=0;
        uint32_t outputWord=0;unsigned outputShift=0;uint32_t written=0;
        for(uint32_t bit=0;bit<uint32_t(sourceBytes)*8u;bit+=sourceBits){
            uint8_t packed=0;
            if(!bus.read8(r[0]+bit/8u,packed,access))return {HleStatus::InvalidMemory,0};
            const uint32_t unit=(packed>>(bit%8u))&sourceMask;
            const uint64_t expanded=uint64_t(unit)+((unit!=0||offsetZero)?offset:0u);
            if(expanded>destinationMask)return {HleStatus::InvalidArgument,0};
            outputWord|=uint32_t(expanded)<<outputShift;
            outputShift+=destinationBits;
            if(outputShift==32){
                if(!bus.write32(r[1]+written,outputWord,access))return {HleStatus::InvalidMemory,0};
                written+=4;outputWord=0;outputShift=0;
            }
        }
        return {HleStatus::Handled,uint64_t(units)};
    }
    case 0x1F: { // NDS7 CustomHalt; NDS9 SWI 1F is CustomPost.
        if (cpu != interrupts::CpuId::Arm7) return {HleStatus::Unimplemented, 0};
        const uint8_t mode = uint8_t(r[2]) & 0xC0u;
        if (mode == 0x80u) // HALTCNT=80h: Halt until any enabled IF bit is pending.
            return irq.pendingEnabled(cpu) != 0
                ? HleResult{HleStatus::Handled, 0}
                : HleResult{HleStatus::Waiting, 0};
        if (mode == 0xC0u) // HALTCNT=C0h: Sleep; power/lid wake sources are not modeled.
            return {HleStatus::Handled, 0};
        return {HleStatus::Unimplemented, 0}; // Reserved HALTCNT modes are not faked.
    }
    default: return {HleStatus::Unimplemented, 0};
    }
}

} // namespace dsdou::bios
