#pragma once
#include <cstdint>
namespace dsdou::cpu {
enum class CpuControlStatus : uint8_t { Ok, NotPresent, NotImplemented };
enum class ExceptionKind : uint8_t { UndefinedInstruction, SoftwareInterrupt, PrefetchAbort, DataAbort, Irq, Fiq };
enum class ExceptionEntryStatus : uint8_t { Entered, NotImplemented };
enum class ExceptionReturnStatus : uint8_t { Returned, InvalidMode, NotImplemented };
} // namespace dsdou::cpu
