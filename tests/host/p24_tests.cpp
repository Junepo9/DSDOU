#include <catch2/catch_test_macros.hpp>
#include "emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "memory/ds_memory_map.h"
#include "loader/homebrew_loader.h"
#include <cstdint>
#include <string>
#include <vector>
namespace {
void put16(std::vector<uint8_t>& b,std::size_t o,uint16_t v){b[o]=uint8_t(v);b[o+1]=uint8_t(v>>8);}
void put32(std::vector<uint8_t>& b,std::size_t o,uint32_t v){for(unsigned i=0;i<4;++i)b[o+i]=uint8_t(v>>(i*8));}
uint16_t crc16(const uint8_t* p,std::size_t n){uint16_t crc=0xFFFF;for(std::size_t i=0;i<n;++i){crc^=p[i];for(unsigned bit=0;bit<8;++bit)crc=(crc&1u)?uint16_t((crc>>1)^0xA001u):uint16_t(crc>>1);}return crc;}
void finishHeader(std::vector<uint8_t>& image){put32(image,0x80,uint32_t(image.size()));put16(image,0x15E,crc16(image.data(),0x15E));}
std::vector<uint8_t> makeSlot2PollImage(uint32_t address,uint32_t counter=0x00080000u,uint16_t exitBranch=0xD002u){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();image.resize(0x80A0,0);put32(image,0x24,0x02010F20u);put32(image,0x28,0x02010F20u);put32(image,0x2C,0x90);
 // Explicit odd Thumb LR proves the fast path does not reject the caller's T bit.
 const uint32_t armCode[]={0xE3A00001u,0xE59F1010u,0xE59F2010u,0xE59F3010u,0xE59FE010u,0xE12FFF13u,0xE1A00000u,address,counter,0x02010F61u,0x02010F55u};
 for(std::size_t i=0;i<sizeof(armCode)/sizeof(armCode[0]);++i)put32(image,0x4000+i*4u,armCode[i]);
 const uint16_t thumbCode[]={0x3A01u,0x2A00u,exitBranch,0x880Bu,0x4203u,0xD0F9u,0x2066u,0x4901u,0x6008u,0xE7FEu};
 for(std::size_t i=0;i<sizeof(thumbCode)/sizeof(thumbCode[0]);++i)put16(image,0x4040+i*2u,thumbCode[i]);
 put32(image,0x4054,0x02000100u);
 if(exitBranch==0xD017u){
  // D017 exits at loopStart+0x36, matching Anguna's longer branch displacement.
  put16(image,0x4076,0x2066u);put16(image,0x4078,0x4901u);put16(image,0x407A,0x6008u);put16(image,0x407C,0xE7FEu);
  put32(image,0x4080,0x02000100u);
 }
 finishHeader(image);return image;
}

std::vector<uint8_t> makeSlot2CountUpImage(uint32_t address=0x09800000u,uint32_t limit=0x4E20u,uint32_t counter=0x22D9u,uint16_t tst=0x4223u){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();image.resize(0x8100,0);
 put32(image,0x24,0x0200FC00u);put32(image,0x28,0x0200FC00u);put32(image,0x2C,0x100u);
 const uint32_t armCode[]={0xE59F0014u,0xE59F1014u,0xE59F2014u,0xE59F3014u,0xE59F4014u,0xE59FE014u,0xE12FFF13u,
  limit,address,counter,0x0200FC5Du,0x00000040u,0x0200FCC7u};
 for(std::size_t i=0;i<sizeof(armCode)/sizeof(armCode[0]);++i)put32(image,0x4000+i*4u,armCode[i]);
 const uint16_t thumbCode[]={0x3201u,0x4282u,0xD002u,0x880Bu,tst,0xD0F9u,0x2066u,0x4901u,0x6008u,0xE7FEu};
 for(std::size_t i=0;i<sizeof(thumbCode)/sizeof(thumbCode[0]);++i)put16(image,0x405C+i*2u,thumbCode[i]);
 put32(image,0x4070,0x02000100u);finishHeader(image);return image;
}
std::vector<uint8_t> makeSoundBiasImage(uint32_t delay){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();image.resize(0x8060,0);put32(image,0x2C,4);put32(image,0x4000,0xEAFFFFFEu);put32(image,0x3C,0x60);
 const uint32_t arm7Code[]={0xE3A0101Fu,0xE129F001u,0xE3A00000u,0xE59F100Cu,0xE59F200Cu,0xE59FE00Cu,0xE12FFF12u,0xE1A00000u,delay,0x03800041u,0x03800051u};
 for(std::size_t i=0;i<sizeof(arm7Code)/sizeof(arm7Code[0]);++i)put32(image,0x8000+i*4u,arm7Code[i]);
 put16(image,0x8040,0xDF08u);put16(image,0x8042,0x4770u);
 put16(image,0x8050,0x2066u);put16(image,0x8052,0x4901u);put16(image,0x8054,0x6008u);put16(image,0x8056,0xE7FEu);put32(image,0x8058,0x02000100u);
 finishHeader(image);return image;
}
}
TEST_CASE("P24 no-cartridge SuperCard probes fast-forward only the verified timeout loop","[p24][slot2][poll]"){
 SECTION("SuperCard SD command port preserves the documented open-bus value"){
  auto image=makeSlot2PollImage(0x09800000u);dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
  const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
  CHECK(marker==0x66u);CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_FAST_FORWARD[0]=trigger=post_ldrh address=0x09800000 open_bus=0xFE08")!=std::string::npos);CHECK(diagnostics.find("skipped_iterations=524286")!=std::string::npos);
  emulator.stop();emulator.shutdown();
 }
 SECTION("SuperCard CF LBA1 probe preserves the documented open-bus value"){
  auto image=makeSlot2PollImage(0x09060000u);dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
  const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
  CHECK(marker==0x66u);CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_FAST_FORWARD[0]=trigger=post_ldrh address=0x09060000 open_bus=0xFE08")!=std::string::npos);CHECK(diagnostics.find("skipped_iterations=524286")!=std::string::npos);
  emulator.stop();emulator.shutdown();
 }
}
TEST_CASE("P24 ARM7 resumes Thumb execution after the timed SoundBias HLE","[p24][arm7][soundbias]"){
 auto image=makeSoundBiasImage(4096u);dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
 const auto during=emulator.debugDiagnostics();INFO(during);
 CHECK(during.find("ARM7_SOUND_BIAS=pc=0x03800040 resume_pc=0x03800042 r0=0x00000000 r1=0x00001000 bias_before=0x0200 bias_after=0x0000 guest_cycles=4194304")!=std::string::npos);
 uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));CHECK(marker==0u);REQUIRE(emulator.runFrame()>0);
 const auto after=emulator.debugDiagnostics();INFO(after);REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));CHECK(marker==0x66u);
 CHECK(after.find("ARM7_SOUND_BIAS_RESUME=pc=0x03800042 opcode=0x00004770")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}

TEST_CASE("P25 Slot-2 fast-forward triggers immediately after the observed LDRH for every ROM-window probe","[p25][slot2][poll]"){
 auto image=makeSlot2PollImage(0x099C0000u,0x000724B0u);
 dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
 const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);
 uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
 CHECK(marker==0x66u);
 CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_FAST_FORWARD[0]=trigger=post_ldrh address=0x099C0000 open_bus=0xFE08")!=std::string::npos);
 CHECK(diagnostics.find("loop_pc=0x02010F60 lr=0x02010F55 lr_aligned=0x02010F54 skipped_iterations=468142")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}

TEST_CASE("P26 Slot-2 fast-forward accepts Anguna's D017 exit branch and odd Thumb LR","[p26][slot2][poll]"){
 auto image=makeSlot2PollImage(0x09800000u,0x00080000u,0xD017u);
 dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
 const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);
 uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
 CHECK(marker==0x66u);
 CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_FAST_FORWARD[0]=trigger=post_ldrh address=0x09800000 open_bus=0xFE08")!=std::string::npos);
 CHECK(diagnostics.find("lr=0x02010F55 lr_aligned=0x02010F54")!=std::string::npos);
 CHECK(diagnostics.find("skipped_iterations=524286")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}
TEST_CASE("P26 Slot-2 predicate records the exact rejected exit-branch condition","[p26][slot2][diagnostics]"){
 auto image=makeSlot2PollImage(0x09800000u,0x00080000u,0xD0FCu);
 dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
 const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);
 CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_REJECT count=")!=std::string::npos);
 CHECK(diagnostics.find("reason=exit_branch_not_forward")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}

TEST_CASE("P27 Slot-2 count-up polling fast-forwards every SuperCard probe", "[p27][slot2][poll]"){
 const uint32_t addresses[]={0x09800000u,0x09060000u,0x099C0000u};
 for(const uint32_t address:addresses){
  auto image=makeSlot2CountUpImage(address,0x4E20u,0x22D9u,0x4223u);
  dsdou::Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.runFrame()>0);
  const auto diagnostics=emulator.debugDiagnostics();INFO(diagnostics);
  uint32_t marker=0;REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
  CHECK(marker==0x66u);
  CHECK(diagnostics.find("ARM9_SLOT2_NO_CART_FAST_FORWARD count=1")!=std::string::npos);
  CHECK(diagnostics.find("loop_pc=0x0200FC5C")!=std::string::npos);
  CHECK(diagnostics.find("address=0x"+std::string(address==0x09800000u?"09800000":address==0x09060000u?"09060000":"099C0000")+" open_bus=0xFE08")!=std::string::npos);
  CHECK(diagnostics.find("lr=0x0200FCC7 lr_aligned=0x0200FCC6")!=std::string::npos);
  CHECK(diagnostics.find("pattern=count_up mask_register=r4")!=std::string::npos);
  emulator.stop();emulator.shutdown();
 }
}



TEST_CASE("P28 ARM7 and ARM9 IPCSYNC support byte halfword and word accesses", "[p28][ipc][mmio]") {
 dsdou::memory::DsMemoryMap map;
 uint32_t word=0;
 uint16_t half=0;
 uint8_t byte=0;
 // ARM7 drives sync nibble 5 and enables inbound sync IRQ.
 REQUIRE(map.arm7Bus().write32(0x04000180u,0x00004500u,dsdou::memory::CpuArm7));
 REQUIRE(map.arm7Bus().read32(0x04000180u,word,dsdou::memory::CpuArm7));
 CHECK((word&0xFFFFu)==0x4500u);
 REQUIRE(map.arm7Bus().read16(0x04000180u,half,dsdou::memory::CpuArm7));
 CHECK(half==0x4500u);
 REQUIRE(map.arm7Bus().read8(0x04000180u,byte,dsdou::memory::CpuArm7));
 CHECK(byte==0u);
 REQUIRE(map.arm9Bus().read32(0x04000180u,word,dsdou::memory::CpuArm9));
 CHECK((word&0xFu)==5u);
 // ARM9 writes its own value, visible in ARM7's remote-input nibble.
 REQUIRE(map.arm9Bus().write16(0x04000180u,0x00006300u,dsdou::memory::CpuArm9));
 REQUIRE(map.arm7Bus().read16(0x04000180u,half,dsdou::memory::CpuArm7));
 CHECK((half&0xFu)==3u);
 REQUIRE(map.arm7Bus().write8(0x04000181u,0x42u,dsdou::memory::CpuArm7));
 REQUIRE(map.arm7Bus().read16(0x04000180u,half,dsdou::memory::CpuArm7));
 CHECK((half&0x0F00u)==0x0200u);
}

TEST_CASE("P28 DSi unit-code images get independent 16 MiB main RAM while DS images keep 4 MiB mirrors", "[p28][memory][dsi]") {
 auto dsiImage=dsdou::testdata::makeSyntheticHomebrewImage();
 dsiImage[0x12]=2u;
 dsdou::loader::HomebrewMachine dsi;
 const auto loaded=dsdou::loader::loadHomebrewImage(dsiImage.data(),dsiImage.size(),dsi);
 REQUIRE(loaded);
 uint32_t value=0;
 CHECK(dsi.arm9MainRam->size==0x01000000u);
 REQUIRE(dsi.arm9Bus().write32(0x0203F000u,0x11112222u,dsdou::memory::CpuArm9));
 REQUIRE(dsi.arm9Bus().write32(0x02FF0000u,0x33334444u,dsdou::memory::CpuArm9));
 REQUIRE(dsi.arm9Bus().read32(0x0203F000u,value,dsdou::memory::CpuArm9));
 CHECK(value==0x11112222u);
 REQUIRE(dsi.arm7Bus().write32(0x02FF0000u,0x55556666u,dsdou::memory::CpuArm7));
 REQUIRE(dsi.arm7Bus().read32(0x02FF0000u,value,dsdou::memory::CpuArm7));
 CHECK(value==0x55556666u);

 auto dsImage=dsdou::testdata::makeSyntheticHomebrewImage();
 dsdou::loader::HomebrewMachine ds;
 const auto dsLoaded=dsdou::loader::loadHomebrewImage(dsImage.data(),dsImage.size(),ds);
 REQUIRE(dsLoaded);
 CHECK(ds.arm9MainRam->size==0x00400000u);
 REQUIRE(ds.arm9Bus().write32(0x0203F000u,0xAABBCCDDu,dsdou::memory::CpuArm9));
 REQUIRE(ds.arm9Bus().read32(0x0243F000u,value,dsdou::memory::CpuArm9));
 CHECK(value==0xAABBCCDDu);
}


TEST_CASE("P28 ARM7 IE IME and IF registers retain byte halfword and word access", "[p28][irq][mmio]") {
 dsdou::memory::DsMemoryMap map;
 uint32_t word=0;
 uint16_t half=0;
 uint8_t byte=0;
 REQUIRE(map.arm7Bus().write8(0x04000208u,1u,dsdou::memory::CpuArm7));
 REQUIRE(map.arm7Bus().read32(0x04000208u,word,dsdou::memory::CpuArm7));
 CHECK(word==1u);
 REQUIRE(map.arm7Bus().write16(0x04000210u,0x1234u,dsdou::memory::CpuArm7));
 REQUIRE(map.arm7Bus().read32(0x04000210u,word,dsdou::memory::CpuArm7));
 CHECK(word==0x1234u);
 map.irqController().raise(dsdou::interrupts::CpuId::Arm7,0x00000001u);
 REQUIRE(map.arm7Bus().read16(0x04000214u,half,dsdou::memory::CpuArm7));
 CHECK(half==0x0001u);
 REQUIRE(map.arm7Bus().read8(0x04000214u,byte,dsdou::memory::CpuArm7));
 CHECK(byte==1u);
 REQUIRE(map.arm7Bus().write32(0x04000214u,0x00000001u,dsdou::memory::CpuArm7));
 REQUIRE(map.arm7Bus().read32(0x04000214u,word,dsdou::memory::CpuArm7));
 CHECK(word==0u);
}

TEST_CASE("P28 CP15 c9 DTCM relocation aliases the configured DSi high-memory window", "[p28][cp15][memory]") {
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 image[0x12]=2u;
 dsdou::loader::HomebrewMachine machine;
 REQUIRE(dsdou::loader::loadHomebrewImage(image.data(),image.size(),machine));
 machine.memoryMap->setArm9TcmRegions(0x02FFF01Au,0x00000020u);
 REQUIRE(machine.arm9Bus().write32(0x02FFF000u,0xDEADBEEFu,dsdou::memory::CpuArm9));
 uint32_t value=0;
 REQUIRE(machine.memoryMap->dtcm()->read(0u,4,dsdou::memory::CpuArm9,value));
 CHECK(value==0xDEADBEEFu);
 REQUIRE(machine.arm9Bus().write32(0x02FFEF00u,0x12345678u,dsdou::memory::CpuArm9));
 REQUIRE(machine.arm9Bus().read32(0x02FFEF00u,value,dsdou::memory::CpuArm9));
 CHECK(value==0x12345678u);
}

TEST_CASE("P28 disabling diagnostics leaves guest execution and Slot-2 timeout fast-forward active", "[p28][diagnostics][slot2]") {
 auto image=makeSlot2PollImage(0x09800000u,0x00080000u,0xD017u);
 dsdou::Emulator emulator;
 REQUIRE(emulator.init());
 emulator.setDiagnosticsEnabled(false);
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()>0);
 uint32_t marker=0;
 REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,marker));
 CHECK(marker==0x66u);
 const auto disabled=emulator.debugDiagnostics();
 CHECK(disabled.find("DIAGNOSTICS_ENABLED=false")!=std::string::npos);
 CHECK(disabled.find("ARM9_INSTRUCTION_TRACE count=0")!=std::string::npos);
 CHECK(disabled.find("ARM9_SLOT2_NO_CART_FAST_FORWARD count=0")!=std::string::npos);
 emulator.setDiagnosticsEnabled(true);
 REQUIRE(emulator.runFrame()>0);
 const auto enabled=emulator.debugDiagnostics();
 CHECK(enabled.find("DIAGNOSTICS_ENABLED=true")!=std::string::npos);
 CHECK(enabled.find("ARM9_INSTRUCTION_TRACE count=0\n")==std::string::npos);
 emulator.stop();
 emulator.shutdown();
}


TEST_CASE("P28 high ARM9 main-RAM load range selects DSi 16 MiB mapping even with DS unit code", "[p28][memory][dsi]") {
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 const uint32_t high=0x02FF0000u;
 for(unsigned i=0;i<4;++i){image[0x24+i]=uint8_t(high>>(i*8));image[0x28+i]=uint8_t(high>>(i*8));}
 dsdou::loader::HomebrewMachine machine;
 const auto loaded=dsdou::loader::loadHomebrewImage(image.data(),image.size(),machine);
 REQUIRE(loaded);
 CHECK(machine.header.unitCode==0u);
 CHECK(machine.memoryMap->dsiMainRamCompatibility());
 uint32_t value=0;
 REQUIRE(machine.arm9Bus().write32(0x02FF0000u,0xBEEFF00Du,dsdou::memory::CpuArm9));
 REQUIRE(machine.arm9Bus().read32(0x02FF0000u,value,dsdou::memory::CpuArm9));
 CHECK(value==0xBEEFF00Du);
}


TEST_CASE("P28 ARM9 startup stack move dynamically enables DSi RAM before subsequent accesses", "[p28][memory][dsi][startup]") {
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 const uint32_t code[]={0xE59F100Cu,0xE1A0D001u,0xE3A02042u,0xE58D2000u,0xEAFFFFFEu,0x02FFF000u};
 for(unsigned n=0;n<sizeof(code)/sizeof(code[0]);++n)
  for(unsigned byte=0;byte<4;++byte)
   image[0x4000u+n*4u+byte]=uint8_t(code[n]>>(byte*8));
 dsdou::Emulator emulator;
 REQUIRE(emulator.init());
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()>0);
 const std::string diagnostics=emulator.debugDiagnostics();
 CHECK(diagnostics.find("ROM_UNIT_CODE=0 MAIN_RAM_MODE=DSI_16_MIB")!=std::string::npos);
 uint32_t stackMarker=0;
 REQUIRE(emulator.debugReadArm9Memory32(0x02FFF000u,stackMarker));
 CHECK(stackMarker==0x42u);
 emulator.stop();
 emulator.shutdown();
}
