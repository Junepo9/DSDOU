#include <catch2/catch_test_macros.hpp>
#include "p7/p7_components.h"
#include "emulator.h"
#include "smoke_test.h"
#include "loader/homebrew_loader.h"
#include "memory/ds_memory_map.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
using namespace dsdou::p7;

std::vector<uint8_t> makeNitroFixture() {
    // Hand-built synthetic NDS image: root contains "data", which contains "test.bin".
    std::vector<uint8_t> image(0x9000, 0);
    const uint32_t fntOffset = 0x200, fntSize = 0x24;
    const uint32_t fatOffset = 0x240, fatSize = 8;
    const uint32_t dataOffset = 0x8000;
    auto put16=[&](size_t p,uint16_t v){image[p]=uint8_t(v);image[p+1]=uint8_t(v>>8);};
    auto put32=[&](size_t p,uint32_t v){for(unsigned i=0;i<4;++i)image[p+i]=uint8_t(v>>(i*8));};
    put32(0x40,fntOffset); put32(0x44,fntSize);
    put32(0x48,fatOffset); put32(0x4C,fatSize);
    put32(0x50,0x260); put32(0x54,0x20);
    // Directory F000: "data" -> F001. Directory F001: "test.bin" -> file ID 0.
    put32(fntOffset+0,0x10); put16(fntOffset+4,0); put16(fntOffset+6,2);
    put32(fntOffset+8,0x18); put16(fntOffset+12,0); put16(fntOffset+14,0xF000);
    image[fntOffset+0x10]=0x84;
    std::copy_n("data",4,image.begin()+fntOffset+0x11);
    put16(fntOffset+0x15,0xF001); image[fntOffset+0x17]=0;
    image[fntOffset+0x18]=0x08;
    std::copy_n("test.bin",8,image.begin()+fntOffset+0x19);
    image[fntOffset+0x21]=0;
    put32(fatOffset,dataOffset); put32(fatOffset+4,dataOffset+4);
    image[dataOffset]=0x11; image[dataOffset+1]=0x22;
    image[dataOffset+2]=0x33; image[dataOffset+3]=0x44;
    // One ARM9 overlay record: ID 7, file ID 0, RAM address 0x02001000.
    put32(0x260,7); put32(0x264,0x02001000); put32(0x268,4);
    put32(0x27C,0);
    return image;
}

uint64_t fnv1a(const std::vector<int16_t>& samples) {
    uint64_t h=1469598103934665603ull;
    for(int16_t s:samples){const uint16_t u=static_cast<uint16_t>(s);h^=uint8_t(u);h*=1099511628211ull;h^=uint8_t(u>>8);h*=1099511628211ull;}
    return h;
}
}

TEST_CASE("P7 cartridge ROMCTRL command/data phases and bounds", "[p7][cartridge]") {
    std::vector<uint8_t> rom(0xA000,0xFF);
    for(size_t i=0;i<0x200;++i)rom[i]=uint8_t(i);
    for(size_t i=0x8000;i<0xA000;++i)rom[i]=uint8_t(i>>4);
    Cartridge cart;
    REQUIRE(cart.load(rom));
    REQUIRE(cart.writeRomCtrl(0x80000000u | (1u<<24) | (1u<<31)));
    const std::array<uint8_t,8> readHeader{{0,0,0,0,0,0,0,0}};
    REQUIRE(cart.writeCommand(readHeader));
    uint32_t word=0;
    REQUIRE(cart.readData32(word));
    REQUIRE(word==0x03020100u);
    REQUIRE(cart.writeRomCtrl(0x80000000u | (1u<<24) | (1u<<31)));
    const std::array<uint8_t,8> readMain{{0xB7,0,0,0x80,0,0,0,0}};
    REQUIRE(cart.writeCommand(readMain));
    REQUIRE(cart.readData32(word));
    REQUIRE(word==(uint32_t(rom[0x8000]) | (uint32_t(rom[0x8001])<<8) |
                    (uint32_t(rom[0x8002])<<16) | (uint32_t(rom[0x8003])<<24)));
    const std::array<uint8_t,8> invalid{{0x12,0,0,0,0,0,0,0}};
    REQUIRE_FALSE(cart.writeCommand(invalid));
    REQUIRE_FALSE(cart.seekRom(0xA000));
    REQUIRE_FALSE(cart.seekRom(0xFFFFFFFFu));
    REQUIRE_FALSE(cart.load(std::vector<uint8_t>{0x01,0x02,0x03}));
}

TEST_CASE("P7 synthetic NitroROM FNT FAT path lookup and overlay bounds", "[p7][nitrofs]") {
    const auto image=makeNitroFixture();
    NitroRom fs;
    REQUIRE(fs.open(image));
    const auto file=fs.readFile("/data/test.bin");
    REQUIRE(file.has_value());
    REQUIRE(file->size()==4);
    REQUIRE((*file)[0]==0x11);
    REQUIRE((*file)[3]==0x44);
    const auto overlay=fs.loadOverlay(7);
    REQUIRE(overlay.has_value());
    REQUIRE(overlay->ramAddress==0x02001000u);
    REQUIRE(overlay->ramSize==4u);
    REQUIRE(overlay->bytes==*file);
    dsdou::loader::HomebrewMachine machine;
    REQUIRE(machine.nitroRom.open(image));
    REQUIRE(machine.loadOverlay(7));
    uint32_t overlayWord=0;
    REQUIRE(machine.arm9Bus().read32(0x02001000u,overlayWord,dsdou::memory::CpuArm9));
    REQUIRE(overlayWord==0x44332211u);
    REQUIRE_FALSE(fs.readFile("/data/missing.bin").has_value());
    auto bad=image;
    bad[0x240]=0xFF; bad[0x241]=0xFF; bad[0x242]=0xFF; bad[0x243]=0xFF;
    NitroRom invalid;
    REQUIRE_FALSE(invalid.open(bad));
    auto badOverlay=image; badOverlay[0x268]=2; badOverlay[0x269]=0; badOverlay[0x26A]=0; badOverlay[0x26B]=0;
    NitroRom invalidOverlay; REQUIRE_FALSE(invalidOverlay.open(badOverlay));
    auto badBss=image; badBss[0x26C]=2; badBss[0x26D]=0; badBss[0x26E]=0; badBss[0x26F]=0;
    NitroRom invalidBss; REQUIRE_FALSE(invalidBss.open(badBss));
}

TEST_CASE("P7 backup SPI WREN WRDI status read/write and durable round-trip", "[p7][backup]") {
    const auto root=std::filesystem::temp_directory_path()/"dsdou-p7-backup-test";
    std::filesystem::remove_all(root);
    const auto save=root/"files/dsdou/saves/synthetic-rom.sav";
    BackupMemory backup(BackupType::Flash, 0x10000, save);
    REQUIRE(backup.valid());
    REQUIRE(backup.transfer(0x06)==0xFF); // WREN
    REQUIRE((backup.status()&2u)!=0);
    REQUIRE(backup.commitTransaction());
    REQUIRE(backup.transfer(0x02)==0xFF); // WRITE + 16-bit address
    backup.transfer(0x00); backup.transfer(0x20);
    backup.transfer(0xA5); backup.transfer(0x5A);
    REQUIRE(backup.commitTransaction());
    REQUIRE((backup.status()&2u)==0);
    REQUIRE(backup.transfer(0x05)==0xFF); // RDSR
    REQUIRE((backup.transfer(0x00)&2u)==0);
    REQUIRE(backup.commitTransaction());
    REQUIRE(backup.read(0x20)==0xA5);
    REQUIRE(backup.read(0x21)==0x5A);
    REQUIRE(backup.transfer(0x03)==0xFF); // READ
    backup.transfer(0x00); backup.transfer(0x20);
    REQUIRE(backup.transfer(0x00)==0xA5);
    REQUIRE(backup.transfer(0x00)==0x5A);
    REQUIRE(backup.commitTransaction());
    REQUIRE(backup.flush());
    BackupMemory restored(BackupType::Flash,0x10000,save);
    REQUIRE(restored.valid());
    REQUIRE(restored.load());
    REQUIRE(restored.read(0x20)==0xA5);
    restored.setWriteProtected(true);
    REQUIRE(restored.transfer(0x06)==0xFF);
    REQUIRE(restored.commitTransaction());
    REQUIRE(restored.transfer(0x02)==0xFF);
    restored.transfer(0); restored.transfer(0x20); restored.transfer(0x11);
    REQUIRE(restored.commitTransaction());
    REQUIRE(restored.read(0x20)==0xA5);
    BackupMemory writeDisable(BackupType::Eeprom,8192,save);
    REQUIRE(writeDisable.transfer(0x06)==0xFF);
    REQUIRE(writeDisable.commitTransaction());
    REQUIRE((writeDisable.status()&2u)!=0);
    REQUIRE(writeDisable.transfer(0x04)==0xFF); // WRDI
    REQUIRE(writeDisable.commitTransaction());
    REQUIRE((writeDisable.status()&2u)==0);
    BackupMemory statusRegister(BackupType::Eeprom,8192,save);
    REQUIRE(statusRegister.transfer(0x06)==0xFF);
    REQUIRE(statusRegister.commitTransaction());
    REQUIRE(statusRegister.transfer(0x01)==0xFF); // WRSR
    statusRegister.transfer(0x0C);
    REQUIRE(statusRegister.commitTransaction());
    REQUIRE((statusRegister.status()&0x0Cu)==0x0Cu);
    REQUIRE(statusRegister.transfer(0x06)==0xFF);
    REQUIRE(statusRegister.commitTransaction());
    REQUIRE(statusRegister.transfer(0x01)==0xFF);
    statusRegister.transfer(0x00);
    REQUIRE(statusRegister.commitTransaction());
    REQUIRE((statusRegister.status()&0x0Cu)==0);
    REQUIRE_FALSE(BackupMemory(BackupType::Flash,0x18000,save).valid());
    REQUIRE_FALSE(BackupMemory(BackupType::Sram,8192,save).valid());
    std::filesystem::remove_all(root);
}

TEST_CASE("P7 SPU PCM8 PCM16 loop stop and deterministic stereo output", "[p7][spu]") {
    std::array<uint8_t,64> samples{};
    for(size_t i=0;i<samples.size();++i)samples[i]=uint8_t(i*7u);
    Spu spu([&](uint32_t address,uint8_t&value){if(address>=0x02000000u&&address-0x02000000u<samples.size()){value=samples[address-0x02000000u];return true;}return false;});
    REQUIRE(spu.writeRegister(0x04000500,2,0x807Fu));
    REQUIRE(spu.writeRegister(0x04000404,4,0x02000000u));
    REQUIRE(spu.writeRegister(0x04000408,2,0xFF00u));
    REQUIRE(spu.writeRegister(0x0400040A,2,1));
    REQUIRE(spu.writeRegister(0x0400040C,4,4));
    REQUIRE(spu.writeRegister(0x04000400,4,0x8800007Fu));
    spu.advanceSchedulerTicks(4096);
    const auto first=spu.takeStereoSamples();
    REQUIRE_FALSE(first.empty());
    REQUIRE((first.size()%2)==0);
    REQUIRE(spu.channelActive(0));
    REQUIRE(spu.writeRegister(0x04000400,4,0));
    REQUIRE_FALSE(spu.channelActive(0));
    REQUIRE(spu.writeRegister(0x04000404,4,0x02000000u));
    REQUIRE(spu.writeRegister(0x04000408,2,0xFE00u));
    REQUIRE(spu.writeRegister(0x0400040C,4,4));
    REQUIRE(spu.writeRegister(0x04000400,4,0xA000007Fu)); // PCM16, one-shot
    spu.advanceSchedulerTicks(4096);
    const auto second=spu.takeStereoSamples();
    REQUIRE_FALSE(second.empty());
    Spu repeat([&](uint32_t address,uint8_t&value){if(address>=0x02000000u&&address-0x02000000u<samples.size()){value=samples[address-0x02000000u];return true;}return false;});
    repeat.writeRegister(0x04000500,2,0x807Fu);
    repeat.writeRegister(0x04000404,4,0x02000000u);
    repeat.writeRegister(0x04000408,2,0xFF00u);
    repeat.writeRegister(0x0400040A,2,1);
    repeat.writeRegister(0x0400040C,4,4);
    repeat.writeRegister(0x04000400,4,0x8800007Fu);
    repeat.advanceSchedulerTicks(4096);
    REQUIRE(fnv1a(first)==fnv1a(repeat.takeStereoSamples()));
}

TEST_CASE("P7 ARM7 sound registers are mapped and driven by scheduler ticks", "[p7][spu][mmio]") {
    dsdou::memory::DsMemoryMap map;
    auto& bus=map.arm7Bus();
    for(uint32_t i=0;i<32;++i)REQUIRE(bus.write8(0x02000000u+i,uint8_t(i*5u),dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x04000500,0x807F,dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(0x04000404,0x02000000u,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x04000408,0xFF00,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x0400040A,0,dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(0x0400040C,4,dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(0x04000400,0x8800007Fu,dsdou::memory::CpuArm7));
    map.spu().advanceSchedulerTicks(4096);
    REQUIRE(map.spu().channelActive(0));
    const auto samples=map.spu().takeStereoSamples();
    REQUIRE(samples.size()>=2);
    REQUIRE(std::any_of(samples.begin(),samples.end(),[](int16_t v){return v!=0;}));
}

TEST_CASE("P7 cartridge ROMCTRL and CARD_DATA are reachable through ARM9 MMIO", "[p7][cartridge][mmio]") {
    dsdou::memory::DsMemoryMap map;
    std::vector<uint8_t> rom(0x9000,0xA5);
    for(size_t i=0;i<0x200;++i)rom[i]=uint8_t(i);
    REQUIRE(map.loadCartridgeImage(rom.data(),rom.size()));
    auto& bus=map.arm9Bus();
    uint32_t mapped=0;
    REQUIRE(bus.read32(0x08000000,mapped,dsdou::memory::CpuArm9));
    REQUIRE(mapped==0xFE09FE08u); // GBA Slot-2 is absent; DS Slot-1 data is read below through CARD_DATA.
    REQUIRE(bus.write32(0x08000000,0x12345678u,dsdou::memory::CpuArm9));
    REQUIRE(bus.write32(0x040001A4,0x81000000u,dsdou::memory::CpuArm9)); // ROMCTRL first.
    CHECK_FALSE(map.cardCommandDispatched());
    REQUIRE(bus.write32(0x040001A8,0,dsdou::memory::CpuArm9));
    CHECK_FALSE(map.cardCommandDispatched()); // First half is staged, not dispatched prematurely.
    CHECK(map.cardCommandWrittenMask()==0x0Fu);
    REQUIRE(bus.write32(0x040001AC,0,dsdou::memory::CpuArm9));
    CHECK(map.cardCommandDispatched());
    CHECK(map.cardCommandWrittenMask()==0xFFu);
    uint32_t data=0;
    REQUIRE(bus.read32(0x04100010,data,dsdou::memory::CpuArm9));
    REQUIRE(data==0x03020100u);
}

TEST_CASE("P7 failed image replacement leaves the running emulator machine intact", "[p7][loader][transaction]") {
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    const auto image=dsdou::testdata::makeSyntheticHomebrewImage();
    REQUIRE(emulator.startImage(image.data(),image.size()));
    REQUIRE(emulator.isRunning());
    const auto pc=emulator.debugArm9Pc();
    auto invalid=image;
    invalid[0x20]=0x00; invalid[0x21]=0xF0; invalid[0x22]=0xFF; invalid[0x23]=0xFF;
    REQUIRE_FALSE(emulator.startImage(invalid.data(),invalid.size()));
    REQUIRE(emulator.isRunning());
    REQUIRE(emulator.debugArm9Pc()==pc);
}

TEST_CASE("P7 AUXSPI MMIO writes backup bytes through WREN and WRITE", "[p7][backup][mmio]") {
    dsdou::memory::DsMemoryMap map;
    std::vector<uint8_t> rom(0x9000,0x42);
    REQUIRE(map.loadCartridgeImage(rom.data(),rom.size()));
    auto& bus=map.arm7Bus();
    constexpr uint16_t selectedHold=0xA040;
    constexpr uint16_t selectedRelease=0xA000;
    REQUIRE(bus.write16(0x040001A0,selectedHold,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x06,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x040001A0,selectedRelease,dsdou::memory::CpuArm7));
    REQUIRE((map.backup().status()&2u)!=0);
    REQUIRE(bus.write16(0x040001A0,selectedHold,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x02,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x00,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x20,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0xA5,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x040001A0,selectedRelease,dsdou::memory::CpuArm7));
    REQUIRE(map.backup().read(0x20)==0xA5);
}

TEST_CASE("P7 integrated synthetic cartridge, NitroROM, backup and SPU path", "[p7][integration]") {
    REQUIRE(dsdou::runP7IntegrationSmoke());
}

TEST_CASE("P7 SPU reports ADPCM as explicitly unimplemented", "[p7][spu][unsupported]") {
    std::array<uint8_t,32> bytes{};
    Spu spu([&](uint32_t address,uint8_t&value){if(address>=0x02000000u&&address-0x02000000u<bytes.size()){value=bytes[address-0x02000000u];return true;}return false;});
    REQUIRE(spu.writeRegister(0x04000500,2,0x807F));
    REQUIRE(spu.writeRegister(0x04000404,4,0x02000000u));
    REQUIRE(spu.writeRegister(0x04000408,2,0xFF00u));
    REQUIRE(spu.writeRegister(0x0400040C,4,4));
    REQUIRE(spu.writeRegister(0x04000400,4,0xC000007Fu));
    spu.advanceSchedulerTicks(4096);
    REQUIRE(spu.unimplemented());
    REQUIRE_FALSE(spu.channelActive(0));
}

TEST_CASE("P7 backup save directory is configurable for app-private files storage", "[p7][backup][path]") {
    const auto root=std::filesystem::temp_directory_path()/"dsdou-p7-map-save";
    std::filesystem::remove_all(root);
    dsdou::memory::DsMemoryMap map;
    map.setSaveDirectory(root/"files/dsdou/saves");
    std::vector<uint8_t> rom(0x9000,0x37);
    REQUIRE(map.loadCartridgeImage(rom.data(),rom.size()));
    auto& bus=map.arm7Bus();
    REQUIRE(bus.write16(0x040001A0,0xA040u,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x06,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x040001A0,0xA000u,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x040001A0,0xA040u,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x02,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x20,dsdou::memory::CpuArm7));
    REQUIRE(bus.write8(0x040001A2,0x5A,dsdou::memory::CpuArm7));
    REQUIRE(bus.write16(0x040001A0,0xA000u,dsdou::memory::CpuArm7));
    REQUIRE(map.flushBackup());
    bool found=false;
    for(const auto& entry:std::filesystem::directory_iterator(root/"files/dsdou/saves"))
        if(entry.path().extension()==".sav")found=true;
    REQUIRE(found);
    std::filesystem::remove_all(root);
}


TEST_CASE("ROM cartridge backing accepts images larger than the historical 16 MiB window", "[rom][compat][size]") {
    dsdou::memory::DsMemoryMap map;
    std::vector<uint8_t> rom(0x01000000u + 0x1000u, 0x5A);
    rom[rom.size() - 4] = 0x12;
    rom[rom.size() - 3] = 0x34;
    rom[rom.size() - 2] = 0x56;
    rom[rom.size() - 1] = 0x78;
    REQUIRE(map.loadCartridgeImage(rom.data(), rom.size()));
    REQUIRE(map.cartridge().writeRomCtrl(0x87000000u));
    REQUIRE(map.cartridge().seekRom(static_cast<uint32_t>(rom.size() - 4)));
    uint32_t value = 0;
    REQUIRE(map.cartridge().readData32(value));
    CHECK(value == 0x78563412u);
}

TEST_CASE("ROM cartridge reads pad truncated tail bytes with erased bus value", "[rom][compat][trimmed]") {
    dsdou::p7::Cartridge cart;
    std::vector<uint8_t> rom(0x9001, 0x5A);
    REQUIRE(cart.load(rom));
    REQUIRE(cart.writeRomCtrl(0x87000000u));
    REQUIRE(cart.seekRom(static_cast<uint32_t>(rom.size() - 2)));
    uint32_t value = 0;
    REQUIRE(cart.readData32(value));
    CHECK(value == 0xFFFF5A5Au);
}
