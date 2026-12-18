#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace dsdou::interrupts {

enum class CpuId : uint8_t { Arm9 = 0, Arm7 = 1 };

class IrqController {
public:
    static constexpr uint32_t ImeAddress = 0x04000208;
    static constexpr uint32_t IeAddress  = 0x04000210;
    static constexpr uint32_t IfAddress  = 0x04000214;

    void writeIme(CpuId cpu, uint32_t value);
    void writeIe(CpuId cpu, uint32_t value);
    void writeIf(CpuId cpu, uint32_t value);
    void raise(CpuId cpu, uint32_t mask);

    uint32_t readIme(CpuId cpu) const;
    uint32_t readIe(CpuId cpu) const;
    uint32_t readIf(CpuId cpu) const;
    uint32_t pendingEnabled(CpuId cpu) const;
    bool irqAsserted(CpuId cpu) const;
    bool dispatchIfUnmasked(CpuId cpu, bool cpsrIrqMasked, const std::function<void()>& enter);

private:
    struct Registers {
        uint32_t ime = 0;
        uint32_t ie = 0;
        uint32_t flags = 0;
    };
    std::array<Registers, 2> registers_{};
    static std::size_t index(CpuId cpu);
};

} // namespace dsdou::interrupts
