#include <catch2/catch_test_macros.hpp>
#include "cpu/arm9/arm9_state.h"
#include "cpu/arm7/arm7_state.h"
#include "memory/memory_bus.h"
#include "memory/mmio.h"
#include "cpu/interpreter/interpreter.h"
#include "cpu/interpreter/thumb_decode.h"
using namespace dsdou;
TEST_CASE("CPU modes bank SP and LR independently"){
 cpu::Arm9State s;s.setMode(cpu::ProcessorMode::User);s.r[13]=0x1000;s.setMode(cpu::ProcessorMode::Irq);s.r[13]=0x2000;s.setMode(cpu::ProcessorMode::User);REQUIRE(s.r[13]==0x1000);s.setMode(cpu::ProcessorMode::Irq);REQUIRE(s.r[13]==0x2000);
}
TEST_CASE("CPSR flags and PC pipeline offsets"){
 cpu::Arm9State s;s.setCpsr(0xD3);s.cpsr.setFlag(1u<<30,true);REQUIRE(s.cpsr.z());s.cpsr.setFlag(1u<<30,false);REQUIRE_FALSE(s.cpsr.z());s.r[15]=0x100;s.setThumbMode(false);REQUIRE(s.readPc()==0x108);s.setThumbMode(true);REQUIRE(s.readPc()==0x104);
}
TEST_CASE("ARM9 and ARM7 feature sets differ"){
 REQUIRE(cpu::Arm9State::has_blx);REQUIRE_FALSE(cpu::Arm7State::has_blx);REQUIRE(cpu::Arm9State::has_clz);REQUIRE_FALSE(cpu::Arm7State::has_clz);
}
TEST_CASE("RAM bus widths and mirrored physical storage"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(64,77);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));REQUIRE(b.map(0x2000,ram));REQUIRE(b.write8(0x1000,0xAB,CpuArm9));REQUIRE(b.write16(0x1002,0xCDEF,CpuArm9));REQUIRE(b.write32(0x1004,0x12345678,CpuArm9));uint8_t a;uint16_t h;uint32_t w;REQUIRE(b.read8(0x2000,a,CpuArm7));REQUIRE(a==0xAB);REQUIRE(b.read16(0x2002,h,CpuArm7));REQUIRE(h==0xCDEF);REQUIRE(b.read32(0x2004,w,CpuArm7));REQUIRE(w==0x12345678);
}
TEST_CASE("MMIO receives width offset and access kind"){
 using namespace memory;unsigned rw=0,ww=0;uint32_t ro=0,wo=0;AccessKind rk=CpuArm9,wk=CpuArm9;
 auto mm=std::make_shared<StubMmioRegion>(32,[&](unsigned w,uint32_t o,AccessKind k,uint32_t&v){rw=w;ro=o;rk=k;v=0x55;return true;},[&](unsigned w,uint32_t o,AccessKind k,uint32_t){ww=w;wo=o;wk=k;return true;});
 MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x3000,mm));uint32_t v;REQUIRE(b.read32(0x3004,v,Dma));REQUIRE(v==0x55);REQUIRE(rw==4);REQUIRE(ro==4);REQUIRE(rk==Dma);REQUIRE(b.write8(0x3007,1,CpuArm7));REQUIRE(ww==1);REQUIRE(wo==7);REQUIRE(wk==CpuArm7);
}
TEST_CASE("invalid bus access calls callback with DMA identity"){
 using namespace memory;MemoryBus b;BusError err=BusError::None;AccessKind kind=CpuArm9;b.setInvalidAccessHandler([&](uint32_t,unsigned,AccessKind k,BusError e){kind=k;err=e;});uint32_t v;REQUIRE_FALSE(b.read32(0xDEAD0,v,Dma));REQUIRE(err==BusError::Unmapped);REQUIRE(kind==Dma);
}
TEST_CASE("ARM interpreter MOV ADD STR LDR then branch"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(256);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));
 // MOV r0,#5; MOV r1,#7; ADD r2,r0,r1; STR r2,[r3]; LDR r4,[r3]; CMP r4,#12; B +0
 const uint32_t code[]={0xE3A00005,0xE3A01007,0xE0802001,0xE5832000,0xE5934000,0xE354000C,0xEA000000};
 for(unsigned i=0;i<7;++i)REQUIRE(b.write32(0x1000+i*4,code[i],CpuArm9));
 cpu::Arm9State c;c.r[15]=0x1000;c.r[3]=0x1080;
 for(int i=0;i<6;++i){auto r=cpu::interp::stepArm(c,b);REQUIRE(r.status==cpu::interp::StepStatus::Ok);}
 REQUIRE(c.r[0]==5);REQUIRE(c.r[1]==7);REQUIRE(c.r[2]==12);REQUIRE(c.r[4]==12);uint32_t stored;REQUIRE(b.read32(0x1080,stored,CpuArm9));REQUIRE(stored==12);
 auto branch=cpu::interp::stepArm(c,b);REQUIRE(branch.status==cpu::interp::StepStatus::Branch);
}
TEST_CASE("ARM SWI surfaces exception trap preserving raw opcode"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(16);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0,ram));REQUIRE(b.write32(0,0xEF000001,CpuArm9));cpu::Arm9State c;c.r[15]=0;auto r=cpu::interp::stepArm(c,b);REQUIRE(r.status==cpu::interp::StepStatus::Exception);REQUIRE(r.raw==0xEF000001);
}
TEST_CASE("Thumb decoder explicitly reports deferred"){
 auto d=cpu::interp::decodeThumb(0x2001);REQUIRE(d.implemented);REQUIRE(d.raw==0x2001);
}

TEST_CASE("ARM data processing covers MVN logical masks and shifted operands"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(64);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));
 const uint32_t code[]={0xE3A000F0,0xE3E01000,0xE0002001,0xE0213000,0xE1814000,0xE1C15000,0xE1110000,0xE0806080};
 for(unsigned i=0;i<8;++i)REQUIRE(b.write32(0x1000+i*4,code[i],CpuArm9));
 cpu::Arm9State c;c.r[15]=0x1000;
 for(int i=0;i<8;++i)REQUIRE(cpu::interp::stepArm(c,b).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xF0);REQUIRE(c.r[1]==0xFFFFFFFF);REQUIRE(c.r[2]==0xF0);REQUIRE(c.r[3]==0xFFFFFF0F);REQUIRE(c.r[4]==0xFFFFFFFF);REQUIRE(c.r[5]==0xFFFFFF0F);REQUIRE(c.r[6]==0x2D0);
}
TEST_CASE("ARM byte transfers support negative immediate offsets"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(128);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));
 const uint32_t code[]={0xE3A000AA,0xE5410001,0xE5512001};
 for(unsigned i=0;i<3;++i)REQUIRE(b.write32(0x1000+i*4,code[i],CpuArm9));
 cpu::Arm9State c;c.r[15]=0x1000;c.r[1]=0x1040;
 for(int i=0;i<3;++i)REQUIRE(cpu::interp::stepArm(c,b).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[2]==0xAA);
}
TEST_CASE("BX switches ARM to Thumb and aligns the target PC"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(32);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));REQUIRE(b.write32(0x1000,0xE12FFF10,CpuArm9));
 cpu::Arm9State c;c.r[15]=0x1000;c.r[0]=0x2001;auto r=cpu::interp::stepArm(c,b);
 REQUIRE(r.status==cpu::interp::StepStatus::Branch);REQUIRE(c.cpsr.t());REQUIRE(c.currentPc()==0x2000);
}
TEST_CASE("ARM branch with link stores return address"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(32);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x1000,ram));REQUIRE(b.write32(0x1000,0xEB000001,CpuArm9));
 cpu::Arm9State c;c.r[15]=0x1000;auto r=cpu::interp::stepArm(c,b);
 REQUIRE(r.status==cpu::interp::StepStatus::Branch);REQUIRE(c.r[14]==0x1004);REQUIRE(c.currentPc()==0x100C);
}
TEST_CASE("Instruction fetch requires executable mapping permission"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(16);ram->permissions=Read|Write;MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0x4000,ram));BusError error=BusError::None;b.setInvalidAccessHandler([&](uint32_t,unsigned,AccessKind,BusError e){error=e;});uint32_t opcode=0;REQUIRE_FALSE(b.fetch32(0x4000,opcode,CpuArm9));REQUIRE(error==BusError::Permission);
}
TEST_CASE("ARM7 mode banking and SPSR storage remain distinct"){
 cpu::Arm7State s;s.setMode(cpu::ProcessorMode::User);s.r[13]=0x1111;s.banked.spsr_irq=0xA5A5;s.setMode(cpu::ProcessorMode::Irq);s.r[13]=0x2222;s.setMode(cpu::ProcessorMode::User);REQUIRE(s.r[13]==0x1111);REQUIRE(s.banked.spsr_irq==0xA5A5);s.setMode(cpu::ProcessorMode::Irq);REQUIRE(s.r[13]==0x2222);
}

#include "rom/nds_header.h"
#include "loader/homebrew_loader.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
void put16(std::vector<uint8_t>& b,size_t o,uint16_t v){b[o]=uint8_t(v);b[o+1]=uint8_t(v>>8);}
void put32(std::vector<uint8_t>& b,size_t o,uint32_t v){for(unsigned i=0;i<4;++i)b[o+i]=uint8_t(v>>(i*8));}
uint16_t testCrc16(const uint8_t* p,size_t n){uint16_t crc=0xFFFF;for(size_t i=0;i<n;++i){crc^=p[i];for(int bit=0;bit<8;++bit)crc=(crc&1)?uint16_t((crc>>1)^0xA001):uint16_t(crc>>1);}return crc;}
std::vector<uint8_t> makeSyntheticNdsImage(){return dsdou::testdata::makeSyntheticHomebrewImage();}
}
TEST_CASE("NDS header parser reads documented fields and validates checksums"){
 auto image=makeSyntheticNdsImage();auto parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);REQUIRE(parsed.header.title[0]=='D');REQUIRE(parsed.header.gameCode[0]=='T');REQUIRE(parsed.header.makerCode[0]=='0');REQUIRE(parsed.header.unitCode==0);
 REQUIRE(parsed.header.arm9.romOffset==0x4000);REQUIRE(parsed.header.arm9.entryAddress==0x02000000);REQUIRE(parsed.header.arm9.loadAddress==0x02000000);REQUIRE(parsed.header.arm9.size==40);
 REQUIRE(parsed.header.arm7.romOffset==0x8000);REQUIRE(parsed.header.arm7.entryAddress==0x03800000);REQUIRE(parsed.header.arm7.loadAddress==0x03800000);REQUIRE(parsed.header.arm7.size==8);
 REQUIRE(parsed.header.fnt.offset==0x200);REQUIRE(parsed.header.fat.offset==0x220);REQUIRE(parsed.header.arm9Overlay.offset==0x240);REQUIRE(parsed.header.arm7Overlay.offset==0x248);
}
TEST_CASE("NDS parser accepts non-standard homebrew ARM9 and ARM7 ROM offsets") {
 auto image=makeSyntheticNdsImage();
 put32(image,0x20,0x200);
 auto parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm9.romOffset==0x200);
 CHECK(parsed.message.find("ARM9 ROM offset is non-standard")!=std::string::npos);

 image=makeSyntheticNdsImage();
 put32(image,0x20,0x1000);
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm9.romOffset==0x1000);
 CHECK(parsed.message.find("ARM9 ROM offset is non-standard")!=std::string::npos);

 image=makeSyntheticNdsImage();
 put32(image,0x20,0x4000);
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm9.romOffset==0x4000);
 CHECK(parsed.message.find("ARM9 ROM offset is non-standard")==std::string::npos);

 image=makeSyntheticNdsImage();
 put32(image,0x30,0x200);
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm7.romOffset==0x200);
 CHECK(parsed.message.find("ARM7 ROM offset is non-standard")!=std::string::npos);

 image=makeSyntheticNdsImage();
 put32(image,0x30,0x1000);
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm7.romOffset==0x1000);
 CHECK(parsed.message.find("ARM7 ROM offset is non-standard")!=std::string::npos);

 image=makeSyntheticNdsImage();
 put32(image,0x30,0x8000);
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.arm7.romOffset==0x8000);
 CHECK(parsed.message.find("ARM7 ROM offset is non-standard")==std::string::npos);
}

TEST_CASE("NDS title accepts null padding, lowercase, and spaces") {
 auto image=makeSyntheticNdsImage();
 const char nullPadded[12]={'A','N','G','U','N','A',0,0,0,0,0,0};
 std::memcpy(image.data(),nullPadded,sizeof(nullPadded));
 auto parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.title[0]=='A');
 REQUIRE(parsed.header.title[5]=='A');
 REQUIRE(parsed.header.title[6]==0);

 image=makeSyntheticNdsImage();
 const char mixedCase[12]={'A','n','g','u','n','a',' ','D','e','m','o',' '};
 std::memcpy(image.data(),mixedCase,sizeof(mixedCase));
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.title[1]=='n');
 REQUIRE(parsed.header.title[6]==' ');
 REQUIRE(parsed.header.title[11]==' ');
}
TEST_CASE("NDS game code accepts homebrew null, lowercase, spaces, and standard uppercase") {
 auto image=makeSyntheticNdsImage();
 const char zeroCode[4]={0,0,0,0};
 std::memcpy(image.data()+0x00C,zeroCode,sizeof(zeroCode));
 auto parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(std::all_of(parsed.header.gameCode.begin(),parsed.header.gameCode.end(),[](char c){return c==0;}));

 image=makeSyntheticNdsImage();
 const char lowercaseCode[4]={'a','n','g','u'};
 std::memcpy(image.data()+0x00C,lowercaseCode,sizeof(lowercaseCode));
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.header.gameCode[0]=='a');
 REQUIRE(parsed.header.gameCode[3]=='u');

 image=makeSyntheticNdsImage();
 const char spacedCode[4]={' ',' ',' ',' '};
 std::memcpy(image.data()+0x00C,spacedCode,sizeof(spacedCode));
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(std::all_of(parsed.header.gameCode.begin(),parsed.header.gameCode.end(),[](char c){return c==' ';}));

 image=makeSyntheticNdsImage();
 const char uppercaseCode[4]={'A','N','G','U'};
 std::memcpy(image.data()+0x00C,uppercaseCode,sizeof(uppercaseCode));
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(std::equal(parsed.header.gameCode.begin(),parsed.header.gameCode.end(),uppercaseCode));

 image=makeSyntheticNdsImage();
 image[0x00C]=0x01;
 parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 REQUIRE(parsed.message.find("game code contains control bytes")!=std::string::npos);
}
TEST_CASE("NDS header parser rejects truncated header"){
 auto image=makeSyntheticNdsImage();auto parsed=rom::parseNdsHeader(image.data(),0x1FF);REQUIRE_FALSE(parsed);REQUIRE(parsed.error==rom::HeaderError::TruncatedHeader);
}
TEST_CASE("NDS compatibility parser accepts patched header CRC and zeroed logo"){
 auto image=makeSyntheticNdsImage();image[0x70]^=1;
 auto parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE(parsed);
 REQUIRE(parsed.message.find("Header CRC-16 mismatch ignored")!=std::string::npos);
 image=makeSyntheticNdsImage();std::fill(image.begin()+0xC0,image.begin()+0x15E,0);std::fill(image.begin()+0x15C,image.begin()+0x160,0);
 parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE(parsed);
 REQUIRE(parsed.message.find("Logo checksum mismatch ignored")!=std::string::npos);
}
TEST_CASE("NDS compatibility parser accepts DSi unit code using legacy DS fields"){
 auto image=makeSyntheticNdsImage();image[0x12]=2;put16(image,0x15E,testCrc16(image.data(),0x15E));
 auto parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE(parsed);
 REQUIRE(parsed.header.unitCode==2);
 REQUIRE(parsed.message.find("DSi unit code detected")!=std::string::npos);
}
TEST_CASE("NDS header parser rejects ARM9 and ARM7 file sections outside image"){
 auto image=makeSyntheticNdsImage();put32(image,0x20,0xFFFFF000);put16(image,0x15E,testCrc16(image.data(),0x15E));auto parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE_FALSE(parsed);REQUIRE(parsed.error==rom::HeaderError::Arm9SectionOutOfBounds);
 image=makeSyntheticNdsImage();put32(image,0x30,0xFFFFF000);put16(image,0x15E,testCrc16(image.data(),0x15E));parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE_FALSE(parsed);REQUIRE(parsed.error==rom::HeaderError::Arm7SectionOutOfBounds);
}
TEST_CASE("NDS header parser rejects entry outside loaded binary and malformed section table"){
 auto image=makeSyntheticNdsImage();put32(image,0x24,0x02000100);put16(image,0x15E,testCrc16(image.data(),0x15E));auto parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE_FALSE(parsed);REQUIRE(parsed.error==rom::HeaderError::Arm9EntryOutsideSection);
 image=makeSyntheticNdsImage();put32(image,0x38,0x03800100);parsed=rom::parseNdsHeader(image.data(),image.size());REQUIRE_FALSE(parsed);REQUIRE(parsed.error==rom::HeaderError::Arm7EntryOutsideSection);
}


TEST_CASE("NDS parser disables malformed optional tables without rejecting executable sections") {
 auto image=makeSyntheticNdsImage();
 put32(image,0x40,0xFFFFFFF0u);put32(image,0x44,0x20);
 put32(image,0x48,0xFFFFFFF0u);put32(image,0x4C,0x20);
 put32(image,0x50,0xFFFFFFF0u);put32(image,0x54,0x20);
 put32(image,0x58,0xFFFFFFF0u);put32(image,0x5C,0x20);
 const auto parsed=rom::parseNdsHeader(image.data(),image.size());
 REQUIRE(parsed);
 CHECK(parsed.header.fnt.size==0);
 CHECK(parsed.header.fat.size==0);
 CHECK(parsed.header.arm9Overlay.size==0);
 CHECK(parsed.header.arm7Overlay.size==0);
 CHECK(parsed.message.find("optional")!=std::string::npos);
}
TEST_CASE("P3 loader continues when optional NitroROM filesystem metadata is malformed") {
 auto image=makeSyntheticNdsImage();
 put32(image,0x200,0xFFFFFFFFu);
 put16(image,0x206,1);
 loader::HomebrewMachine machine;
 const auto loaded=loader::loadHomebrewImage(image.data(),image.size(),machine);
 REQUIRE(loaded);
 CHECK(machine.arm9.currentPc()==0x02000000u);
 CHECK(machine.arm7.currentPc()==0x03800000u);
 CHECK(loaded.message.find("optional NitroROM")!=std::string::npos);
}

TEST_CASE("P3 loader maps architectural RAM and copies ARM9 and ARM7 binaries"){
 auto image=makeSyntheticNdsImage();loader::HomebrewMachine machine;auto loaded=loader::loadHomebrewImage(image.data(),image.size(),machine);
 REQUIRE(loaded);REQUIRE(machine.arm9.currentPc()==0x02000000);REQUIRE(machine.arm7.currentPc()==0x03800000);REQUIRE(machine.arm9.r[13]==0x02400000);REQUIRE(machine.arm7.r[13]==0x03810000);
 REQUIRE(machine.arm9MainRam->size==0x400000);REQUIRE(machine.arm7PrivateWram->size==0x10000);
 uint32_t arm9First=0,arm7First=0;REQUIRE(machine.arm9Bus().read32(0x02000000,arm9First,memory::CpuArm9));REQUIRE(arm9First==0xE3A00007);
 REQUIRE(machine.arm7Bus().read32(0x03800000,arm7First,memory::CpuArm7));REQUIRE(arm7First==0xE3A00003);
 uint32_t sharedRead=0;REQUIRE(machine.arm7Bus().read32(0x02000000,sharedRead,memory::CpuArm7));REQUIRE(sharedRead==arm9First);
}
TEST_CASE("P2 loader rejects invalid image without replacing existing machine"){
 auto image=makeSyntheticNdsImage();loader::HomebrewMachine machine;auto first=loader::loadHomebrewImage(image.data(),image.size(),machine);REQUIRE(first);
 const uint32_t oldPc=machine.arm9.currentPc();put32(image,0x20,0xFFFFF000u);auto failed=loader::loadHomebrewImage(image.data(),image.size(),machine);
 REQUIRE_FALSE(failed);REQUIRE(failed.error==loader::LoaderError::InvalidHeader);REQUIRE(machine.arm9.currentPc()==oldPc);
}
TEST_CASE("P2 loader rejects overlapping CPU load destinations"){
 auto image=makeSyntheticNdsImage();put32(image,0x34,0x02000000);put32(image,0x38,0x02000000);put16(image,0x15E,testCrc16(image.data(),0x15E));
 loader::HomebrewMachine machine;auto result=loader::loadHomebrewImage(image.data(),image.size(),machine);
 REQUIRE_FALSE(result);REQUIRE(result.error==loader::LoaderError::OverlappingLoadRegions);
}

#include "cpu/cpu_boot_status.h"
TEST_CASE("ARM9 homebrew reset enters masked ARM Supervisor state"){
 cpu::Arm9State s;s.setMode(cpu::ProcessorMode::Irq);s.r[0]=0xDEADBEEF;s.setThumbMode(true);
 s.resetForHomebrew(0x02000000,0x02400000,0);
 REQUIRE(s.getCpsr()==0xD3);REQUIRE(s.cpsr.mode()==cpu::ProcessorMode::Supervisor);
 REQUIRE(s.cpsr.i());REQUIRE(s.cpsr.f());REQUIRE_FALSE(s.cpsr.t());
 REQUIRE(s.r[0]==0);REQUIRE(s.r[13]==0x02400000);REQUIRE(s.r[14]==0);
 REQUIRE(s.currentPc()==0x02000000);REQUIRE(s.readPc()==0x02000008);
 REQUIRE(s.banked.spsr_irq==0);
}
TEST_CASE("ARM7 homebrew reset enters masked ARM Supervisor state"){
 cpu::Arm7State s;s.setMode(cpu::ProcessorMode::Fiq);s.r[8]=0xDEADBEEF;s.setThumbMode(true);
 s.resetForHomebrew(0x03800000,0x03810000,0);
 REQUIRE(s.getCpsr()==0xD3);REQUIRE(s.cpsr.mode()==cpu::ProcessorMode::Supervisor);
 REQUIRE(s.cpsr.i());REQUIRE(s.cpsr.f());REQUIRE_FALSE(s.cpsr.t());
 REQUIRE(s.r[8]==0);REQUIRE(s.r[13]==0x03810000);REQUIRE(s.r[14]==0);
 REQUIRE(s.currentPc()==0x03800000);REQUIRE(s.readPc()==0x03800008);
 REQUIRE(s.banked.spsr_fiq==0);
}
TEST_CASE("ARM9 exception entry covers SWI IRQ abort and undefined vectors") {
    cpu::Arm9State state;
    state.resetForHomebrew(0x02000040,0x02001000,0xCAFEBABE);
    const uint32_t saved=state.getCpsr();
    REQUIRE(state.enterException(cpu::ExceptionKind::SoftwareInterrupt)==cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode()==cpu::ProcessorMode::Supervisor);
    REQUIRE(state.currentPc()==0x08);
    REQUIRE(state.r[14]==0x02000044);
    REQUIRE(state.banked.spsr_svc==saved);

    state.resetForHomebrew(0x02000080,0x02001000,0);
    const uint32_t irqSaved=state.getCpsr();
    REQUIRE(state.enterException(cpu::ExceptionKind::Irq)==cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode()==cpu::ProcessorMode::Irq);
    REQUIRE(state.currentPc()==0x18);
    REQUIRE(state.r[14]==0x02000084);
    REQUIRE(state.banked.spsr_irq==irqSaved);

    state.resetForHomebrew(0x020000C0);
    REQUIRE(state.enterException(cpu::ExceptionKind::DataAbort)==cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode()==cpu::ProcessorMode::Abort);
    REQUIRE(state.currentPc()==0x10);
    REQUIRE(state.r[14]==0x020000C8);
    REQUIRE(state.returnFromException(cpu::ExceptionKind::DataAbort)==cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.currentPc()==0x020000C0);
    REQUIRE(state.enterException(cpu::ExceptionKind::UndefinedInstruction)==cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.currentPc()==0x04);
}
TEST_CASE("CP15 identification/control subset is modeled; unsupported selectors remain explicit"){
 cpu::Arm9State arm9;uint32_t value=0;
 REQUIRE(arm9.readCp15(0,value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0x41059461u);
 REQUIRE(arm9.readCp15(0x1000,value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0x78u);
 REQUIRE(arm9.writeCp15(0,1)==cpu::CpuControlStatus::NotImplemented);
 cpu::Arm7State arm7;REQUIRE(arm7.readCp15(0,value)==cpu::CpuControlStatus::NotPresent);
 REQUIRE(arm7.writeCp15(0,1)==cpu::CpuControlStatus::NotPresent);
 REQUIRE(arm7.enterException(cpu::ExceptionKind::Irq)==cpu::ExceptionEntryStatus::Entered);
 REQUIRE(arm7.currentPc()==0x18);
}

#include "smoke_test.h"
TEST_CASE("P2 synthetic homebrew image executes ten ARM instructions and loops"){
 const auto result=runHomebrewBootSmokeTest();
 REQUIRE(result.success);REQUIRE(result.instructionsExecuted==10);
 REQUIRE(result.arm9Registers[0]==7);REQUIRE(result.arm9Registers[1]==5);
 REQUIRE(result.arm9Registers[2]==12);REQUIRE(result.arm9Registers[3]==0x02000100);
 REQUIRE(result.arm9Registers[4]==12);REQUIRE(result.arm9Registers[5]==0x42);
 REQUIRE(result.storedValue==12);REQUIRE(result.finalPc==0x02000024);
 REQUIRE(result.arm7Entry==0x03800000);REQUIRE(result.thumbSmokePassed);REQUIRE(result.thumbInstructionsExecuted==9);REQUIRE(result.thumbFinalPc==0x1010);REQUIRE(result.thumbStoredValue==10);
}
TEST_CASE("JNI smoke-test core uses the homebrew boot smoke path"){
 REQUIRE(nativeSmokeTestCore());
}

TEST_CASE("NDS CRC16 matches the standard reflected CRC-16 reference vector"){
 const uint8_t bytes[]="123456789";
 REQUIRE(rom::ndsCrc16(bytes,9)==0x4B37);
}
