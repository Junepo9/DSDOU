#include "irq_controller.h"

namespace dsdou::interrupts {

std::size_t IrqController::index(CpuId cpu) {
    return cpu == CpuId::Arm7 ? 1u : 0u;
}

void IrqController::writeIme(CpuId cpu, uint32_t value) {
    registers_[index(cpu)].ime = value & 1u;
}

void IrqController::writeIe(CpuId cpu, uint32_t value) {
    registers_[index(cpu)].ie = value;
}

void IrqController::writeIf(CpuId cpu, uint32_t value) {
    // DS IF is write-one-to-acknowledge: zeros preserve pending requests.
    registers_[index(cpu)].flags &= ~value;
}

void IrqController::raise(CpuId cpu, uint32_t mask) {
    registers_[index(cpu)].flags |= mask;
}

uint32_t IrqController::readIme(CpuId cpu) const {
    return registers_[index(cpu)].ime;
}

uint32_t IrqController::readIe(CpuId cpu) const {
    return registers_[index(cpu)].ie;
}

uint32_t IrqController::readIf(CpuId cpu) const {
    return registers_[index(cpu)].flags;
}

uint32_t IrqController::pendingEnabled(CpuId cpu) const {
    const auto& regs = registers_[index(cpu)];
    return regs.ie & regs.flags;
}

bool IrqController::dispatchIfUnmasked(CpuId cpu, bool cpsrIrqMasked, const std::function<void()>& enter) {
    if (cpsrIrqMasked || !irqAsserted(cpu) || !enter) return false;
    enter();
    return true;
}

bool IrqController::irqAsserted(CpuId cpu) const {
    const auto& regs = registers_[index(cpu)];
    return (regs.ime & 1u) != 0 && (regs.ie & regs.flags) != 0;
}

} // namespace dsdou::interrupts
