#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

// P7 red-phase contract tests. These intentionally fail until the corresponding
// cartridge, NitroROM, backup-memory, and SPU interfaces are implemented.
TEST_CASE("P7 cartridge ROMCTRL command/data phases and bounds", "[p7][cartridge]") {
    FAIL("P7 cartridge protocol is not implemented: ROMCTRL/CARD_CMD/CARD_DATA/AUXSPI");
}
TEST_CASE("P7 synthetic NitroROM FNT FAT and overlay loading", "[p7][nitrofs]") {
    FAIL("P7 NitroROM filesystem and overlay loader are not implemented");
}
TEST_CASE("P7 backup SPI save round-trip and persistence", "[p7][backup]") {
    FAIL("P7 backup SRAM/Flash/EEPROM SPI and persistent save store are not implemented");
}
TEST_CASE("P7 SPU PCM8 PCM16 deterministic stereo mixer", "[p7][spu]") {
    FAIL("P7 ARM7 sound registers and deterministic PCM mixer are not implemented");
}
