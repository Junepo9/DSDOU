#include "dma_controller.h"
#include <utility>

namespace dsdou::peripherals {

DmaController::DmaController(interrupts::CpuId cpu, memory::MemoryBus& bus,
                             CompletionCallback onCompletion)
    : cpu_(cpu), bus_(bus), onCompletion_(std::move(onCompletion)) {}

void DmaController::writeSource(unsigned channel, uint32_t address) {
    if (channel < channels_.size()) channels_[channel].source = address;
}
void DmaController::writeDestination(unsigned channel, uint32_t address) {
    if (channel < channels_.size()) channels_[channel].destination = address;
}
void DmaController::writeControl(unsigned channel, uint32_t value) {
    if (channel >= channels_.size()) return;
    channels_[channel].control = value;
    if ((value & 0x80000000u) && startTiming(value) == 0u) transfer(channel);
}
uint32_t DmaController::readSource(unsigned channel) const {
    return channel < channels_.size() ? channels_[channel].source : 0;
}
uint32_t DmaController::readDestination(unsigned channel) const {
    return channel < channels_.size() ? channels_[channel].destination : 0;
}
uint32_t DmaController::readControl(unsigned channel) const {
    return channel < channels_.size() ? channels_[channel].control : 0;
}

unsigned DmaController::startTiming(uint32_t control) const {
    return cpu_ == interrupts::CpuId::Arm9 ? ((control >> 27) & 7u)
                                           : ((control >> 28) & 3u);
}

bool DmaController::eventMatches(uint32_t control, DmaStartEvent event) const {
    const unsigned timing = startTiming(control);
    if (timing == 1u) return event == DmaStartEvent::VBlank;
    if (cpu_ == interrupts::CpuId::Arm9) {
        if (timing == 2u) return event == DmaStartEvent::HBlank;
        if (timing == 5u) return event == DmaStartEvent::Cartridge;
    } else if (timing == 2u) {
        return event == DmaStartEvent::Cartridge;
    }
    return false;
}

void DmaController::trigger(DmaStartEvent event) {
    for (unsigned i = 0; i < channels_.size(); ++i) {
        const auto control = channels_[i].control;
        if ((control & 0x80000000u) && eventMatches(control, event)) transfer(i);
    }
}

bool DmaController::transfer(unsigned channel) {
    auto& ch = channels_[channel];
    const uint32_t control = ch.control;
    const unsigned width = (control & (1u << 26)) ? 4u : 2u;
    const unsigned sourceMode = (control >> 23) & 3u;
    const unsigned destinationMode = (control >> 21) & 3u;
    const uint32_t countMask = cpu_ == interrupts::CpuId::Arm9 ? 0x001FFFFFu : 0x0000FFFFu;
    uint32_t count = control & countMask;
    if (count == 0) count = cpu_ == interrupts::CpuId::Arm9 ? 0x00200000u : 0x00010000u;
    const memory::AccessKind access = cpu_ == interrupts::CpuId::Arm9
        ? memory::DmaArm9 : memory::DmaArm7;

    if (sourceMode == 3u || (ch.source & (width - 1u)) ||
        (ch.destination & (width - 1u))) {
        ++failed_;
        ch.control &= ~0x80000000u;
        return false;
    }

    uint32_t source = ch.source;
    uint32_t destination = ch.destination;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t value = 0;
        const bool readOk = width == 4 ? bus_.read32(source, value, access)
                                       : [&] {
                                           uint16_t half = 0;
                                           const bool ok = bus_.read16(source, half, access);
                                           value = half;
                                           return ok;
                                         }();
        if (!readOk) {
            ++failed_;
            ch.control &= ~0x80000000u;
            return false;
        }
        const bool writeOk = width == 4 ? bus_.write32(destination, value, access)
                                        : bus_.write16(destination, static_cast<uint16_t>(value), access);
        if (!writeOk) {
            ++failed_;
            ch.control &= ~0x80000000u;
            return false;
        }
        if (sourceMode == 0u) source += width;
        else if (sourceMode == 1u) source -= width;
        if (destinationMode == 0u || destinationMode == 3u) destination += width;
        else if (destinationMode == 1u) destination -= width;
    }

    ch.source = source;
    ch.destination = destination;
    ch.control &= ~0x80000000u;
    ++completed_;
    if ((control & (1u << 30)) && onCompletion_) onCompletion_(channel);
    return true;
}

} // namespace dsdou::peripherals
