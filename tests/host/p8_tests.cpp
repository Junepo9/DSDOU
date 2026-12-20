#include <catch2/catch_test_macros.hpp>
#include "cpu/arm9/arm9_state.h"
#include "smoke_test.h"
#include "loader/homebrew_loader.h"
#include "memory/ds_memory_map.h"
#include "p7/p7_components.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <filesystem>
#include <algorithm>
#include "cpu/arm7/arm7_state.h"
#include "cpu/interpreter/interpreter.h"
#include "bios/bios_hle.h"
#include "memory/region.h"
#include "memory/memory_bus.h"
#include "interrupts/irq_controller.h"
#include <array>
#include <memory>

using namespace dsdou;
namespace {
struct CpuFixture {
    std::shared_ptr<memory::RamRegion> ram=std::make_shared<memory::RamRegion>(0x400);
    memory::MemoryBus bus{memory::AlignmentPolicy::Allow};
    CpuFixture(){ REQUIRE(bus.map(0x02000000,ram)); }
    void arm(uint32_t address,uint32_t op){REQUIRE(bus.write32(address,op,memory::CpuArm9));}
    void thumb(uint32_t address,uint16_t op){REQUIRE(bus.write16(address,op,memory::CpuArm9));}
};
constexpr uint32_t cp15Selector(unsigned opc1,unsigned crn,unsigned crm,unsigned opc2){
 return (opc1<<16)|(crn<<12)|(crm<<4)|opc2;
}
}

TEST_CASE("P8 ARM9 multiply and multiply-accumulate execute with correct results","[p8][arm][multiply]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=7;c.r[2]=9;f.arm(0x02000000,0xE0000291); // MUL r0,r1,r2
 auto mul=cpu::interp::stepArm(c,f.bus,memory::CpuArm9);
 REQUIRE(mul.status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==63);
 c.r[1]=7;c.r[2]=9;c.r[3]=5;
 f.arm(0x02000004,0xE0233192); // MLA r3,r2,r1,r3
 auto mla=cpu::interp::stepArm(c,f.bus,memory::CpuArm9);
 REQUIRE(mla.status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[3]==68);
}

TEST_CASE("P8 ARM9 LDM STM multiple transfers preserve ordering and writeback","[p8][arm][multiple]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[0]=0x02000100;c.r[1]=0x11223344;c.r[2]=0x55667788;
 f.arm(0x02000000,0xE8A00006); // STMIA r0!,{r1,r2}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x02000108);
 uint32_t a=0,b=0;REQUIRE(f.bus.read32(0x02000100,a,memory::CpuArm9));REQUIRE(f.bus.read32(0x02000104,b,memory::CpuArm9));
 REQUIRE(a==0x11223344);REQUIRE(b==0x55667788);
 c.r[3]=0x02000100;f.arm(0x02000004,0xE8B30030); // LDMIA r3!,{r4,r5}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[4]==a);REQUIRE(c.r[5]==b);REQUIRE(c.r[3]==0x02000108);
}

TEST_CASE("P8 CP15 ARM9 control and ID registers have deterministic readback","[p8][cp15]"){
 cpu::Arm9State c;uint32_t value=0;
 REQUIRE(c.readCp15(cp15Selector(0,0,0,0),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==0x41059461u);
 REQUIRE(c.readCp15(cp15Selector(0,0,0,1),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==0x0F0D2112u);
 REQUIRE(c.readCp15(cp15Selector(0,0,0,2),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==0x00140180u);
 const uint32_t control=0x00053078u;
 REQUIRE(c.writeCp15(cp15Selector(0,1,0,0),control)==cpu::CpuControlStatus::Ok);
 REQUIRE(c.readCp15(cp15Selector(0,1,0,0),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==(control&0x0005F078u));
 cpu::Arm7State arm7;
 REQUIRE(arm7.readCp15(cp15Selector(0,0,0,0),value)==cpu::CpuControlStatus::NotPresent);
}

TEST_CASE("P8 all architectural exceptions bank state, vector, masks, and return","[p8][exceptions]"){
 struct Case{cpu::ExceptionKind kind;cpu::ProcessorMode mode;uint32_t vector;uint32_t entryPc;uint32_t lrOffset;uint32_t resumeOffset;bool fiqMask;};
 const Case cases[]={
  {cpu::ExceptionKind::UndefinedInstruction,cpu::ProcessorMode::Undefined,0x04,0x02000100,4,4,false},
  {cpu::ExceptionKind::SoftwareInterrupt,cpu::ProcessorMode::Supervisor,0x08,0x02000100,4,4,false},
  {cpu::ExceptionKind::PrefetchAbort,cpu::ProcessorMode::Abort,0x0C,0x02000100,4,0,false},
  {cpu::ExceptionKind::DataAbort,cpu::ProcessorMode::Abort,0x10,0x02000100,8,0,false},
  {cpu::ExceptionKind::Irq,cpu::ProcessorMode::Irq,0x18,0x02000104,4,0,false},
  {cpu::ExceptionKind::Fiq,cpu::ProcessorMode::Fiq,0x1C,0x02000104,4,0,true}};
 for(const auto& item:cases){
  cpu::Arm7State c;c.resetForHomebrew(0x02000100);c.cpsr.setFlag(1u<<7,false);c.cpsr.setFlag(1u<<6,false);
  c.r[15]=item.entryPc;const uint32_t old=c.getCpsr();REQUIRE(c.enterException(item.kind)==cpu::ExceptionEntryStatus::Entered);
  REQUIRE(c.cpsr.mode()==item.mode);REQUIRE(c.r[15]==item.vector);REQUIRE(c.r[14]==item.entryPc+item.lrOffset);
  REQUIRE((c.getCpsr()&(1u<<7))!=0);REQUIRE(((c.getCpsr()>>6)&1u)==(item.fiqMask?1u:0u));
  uint32_t saved=0;
  switch(item.mode){case cpu::ProcessorMode::Undefined:saved=c.banked.spsr_und;break;case cpu::ProcessorMode::Supervisor:saved=c.banked.spsr_svc;break;case cpu::ProcessorMode::Abort:saved=c.banked.spsr_abt;break;case cpu::ProcessorMode::Irq:saved=c.banked.spsr_irq;break;case cpu::ProcessorMode::Fiq:saved=c.banked.spsr_fiq;break;default:break;}
  REQUIRE(saved==old);
  REQUIRE(c.returnFromException(item.kind)==cpu::ExceptionReturnStatus::Returned);
  REQUIRE(c.getCpsr()==old);REQUIRE(c.currentPc()==item.entryPc+item.resumeOffset);
 }
}

TEST_CASE("P8 BIOS BitUnPack expands packed source units with offset and zero flag","[p8][bios]"){
 auto ram=std::make_shared<memory::RamRegion>(0x400);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
 REQUIRE(bus.map(0x02000000,ram));
 REQUIRE(bus.write8(0x02000000,0xE4,memory::CpuArm9)); // 2-bit units: 0,1,2,3
 REQUIRE(bus.write8(0x02000001,0xE4,memory::CpuArm9));
 REQUIRE(bus.write16(0x02000010,2,memory::CpuArm9)); // two source bytes
 REQUIRE(bus.write8(0x02000012,2,memory::CpuArm9)); // source width 2
 REQUIRE(bus.write8(0x02000013,4,memory::CpuArm9)); // dest width 4
 REQUIRE(bus.write32(0x02000014,0x80000005u,memory::CpuArm9)); // offset=5, also zero
 std::array<uint32_t,16> r{};r[0]=0x02000000;r[1]=0x02000020;r[2]=0x02000010;
 interrupts::IrqController irq;
 REQUIRE(bios::BiosHle::execute(0x10,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
 uint32_t out=0;REQUIRE(bus.read32(0x02000020,out,memory::CpuArm9));
 REQUIRE(out==0x87658765u);
}

TEST_CASE("P8 unsupported ARMv5TE operations remain explicit on ARM7","[p8][arm7][feature-gate]"){
 CpuFixture f;cpu::Arm7State c;c.resetForHomebrew(0x02000000);
 // CLZ r0,r1 is ARMv5+, not part of ARM7TDMI ARMv4T.
 c.r[1]=1;f.arm(0x02000000,0xE16F0F11);
 const auto result=cpu::interp::stepArm(c,f.bus,memory::CpuArm7);
 REQUIRE(result.status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 ARM MRS MSR and SWP preserve architectural register semantics","[p8][arm][psr][swap]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.cpsr.setFlag(1u<<31,true);
 f.arm(0x02000000,0xE10F0000); // MRS r0,CPSR
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==c.getCpsr());
 c.r[1]=0xC0000000u;
 f.arm(0x02000004,0xE128F001); // MSR CPSR_f,r1
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.cpsr.n());REQUIRE(c.cpsr.z());REQUIRE_FALSE(c.cpsr.c());REQUIRE_FALSE(c.cpsr.v());
 c.r[2]=0x02000100;c.r[1]=0xCAFEBABE;
 REQUIRE(f.bus.write32(0x02000100,0x12345678,memory::CpuArm9));
 f.arm(0x02000008,0xE1020091); // SWP r0,r1,[r2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x12345678);uint32_t value=0;
 REQUIRE(f.bus.read32(0x02000100,value,memory::CpuArm9));REQUIRE(value==0xCAFEBABE);
}

TEST_CASE("P8 ARM CP15 MRC and MCR execute through the interpreter","[p8][cp15][arm]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 f.arm(0x02000000,0xEE100F10); // MRC p15,0,r0,c0,c0,0
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x41059461u);
 c.r[1]=0x00053078u;f.arm(0x02000004,0xEE011F10); // MCR p15,0,r1,c1,c0,0
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 f.arm(0x02000008,0xEE111F10); // MRC p15,0,r1,c1,c0,0
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[1]==0x00053078u);
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);
 REQUIRE(f.bus.write32(0x02000000,0xEE100F10,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 Thumb PUSH POP SP adjustment and LDMIA STMIA execute","[p8][thumb][stack][multiple]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.setThumbMode(true);c.r[13]=0x02000100;c.r[0]=0x11;c.r[1]=0x22;c.r[14]=0x02000020;
 f.thumb(0x02000000,0xB503); // PUSH {r0,r1,lr}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[13]==0x020000F4);
 c.r[0]=0;c.r[1]=0;c.r[14]=0;
 f.thumb(0x02000002,0xBD03); // POP {r0,r1,pc}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE(c.r[0]==0x11);REQUIRE(c.r[1]==0x22);REQUIRE(c.currentPc()==0x02000020);
 c.setThumbMode(true);c.r[13]=0x02000100;
 f.thumb(0x02000020,0xB001);REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[13]==0x02000104);
 f.thumb(0x02000022,0xB081);REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[13]==0x02000100);
 c.r[2]=0x02000140;c.r[0]=0xAABBCCDD;c.r[1]=0x11223344;
 f.thumb(0x02000024,0xC203); // STMIA r2!,{r0,r1}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[2]==0x02000148);c.r[0]=0;c.r[1]=0;
 c.r[2]=0x02000140;f.thumb(0x02000026,0xCA03); // LDMIA r2!,{r0,r1}
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xAABBCCDD);REQUIRE(c.r[1]==0x11223344);REQUIRE(c.r[2]==0x02000148);
}

TEST_CASE("P8 ARM9 CLZ and saturating Q arithmetic are ARMv5TE-only","[p8][arm9][armv5te]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=1;f.arm(0x02000000,0xE16F0F11); // CLZ r0,r1
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==31);
 c.r[1]=0x7FFFFFFF;c.r[2]=1;f.arm(0x02000004,0xE1020051); // QADD r0,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x7FFFFFFF);REQUIRE((c.getCpsr()&(1u<<27))!=0);
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);arm7.r[1]=1;
 REQUIRE(f.bus.write32(0x02000000,0xE16F0F11,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 ARM halfword signed transfers and ARM9 doubleword transfer subset","[p8][arm][halfword]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=0x02000100;
 REQUIRE(f.bus.write16(0x02000102,0x80FE,memory::CpuArm9));
 f.arm(0x02000000,0xE1D100B2); // LDRH r0,[r1,#2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x80FE);
 f.arm(0x02000004,0xE1D100D2); // LDRSB r0,[r1,#2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xFFFFFFFEu);
 c.r[1]=0x02000108;REQUIRE(f.bus.write32(0x02000108,0x11223344,memory::CpuArm9));REQUIRE(f.bus.write32(0x0200010C,0x55667788,memory::CpuArm9));
 f.arm(0x02000008,0xE1C100D0); // LDRD r0,r1,[r1] (Rn alias invalid)
 c.r[1]=0x02000108;
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Unimplemented);
 c.r[15]=0x0200000C;c.r[2]=0x02000108;f.arm(0x0200000C,0xE1C200D0); // LDRD r0,r1,[r2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x11223344);REQUIRE(c.r[1]==0x55667788);
}

TEST_CASE("P8 ARM9 CP15 selects high exception vectors and exposes TCM regions","[p8][cp15][exceptions]"){
 cpu::Arm9State c;c.resetForHomebrew(0x02000000);uint32_t value=0;
 REQUIRE(c.readCp15(cp15Selector(0,1,0,0),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==0x78u);
 REQUIRE(c.writeCp15(cp15Selector(0,1,0,0),0x2078u)==cpu::CpuControlStatus::Ok);
 REQUIRE(c.enterException(cpu::ExceptionKind::Fiq)==cpu::ExceptionEntryStatus::Entered);
 REQUIRE(c.currentPc()==0xFFFF001Cu);
 REQUIRE(c.returnFromException(cpu::ExceptionKind::Fiq)==cpu::ExceptionReturnStatus::Returned);
 REQUIRE(c.writeCp15(cp15Selector(0,9,1,0),0x027C001Bu)==cpu::CpuControlStatus::Ok);
 REQUIRE(c.readCp15(cp15Selector(0,9,1,0),value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==0x027C001Bu);
}

TEST_CASE("P8 interpreter converts invalid instruction and data accesses to abort exceptions","[p8][exceptions][memory]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 REQUIRE(c.writeCp15(cp15Selector(0,1,0,0),0x2078u)==cpu::CpuControlStatus::Ok);
 c.r[1]=0x03000000;f.arm(0x02000000,0xE5910000); // LDR r0,[r1] from unmapped region
 const auto data=cpu::interp::stepArm(c,f.bus,memory::CpuArm9);
 REQUIRE(data.status==cpu::interp::StepStatus::Abort);
 REQUIRE(c.cpsr.mode()==cpu::ProcessorMode::Abort);REQUIRE(c.currentPc()==0xFFFF0010u);
 REQUIRE(c.r[14]==0x02000008u);
 cpu::Arm9State fetch;fetch.resetForHomebrew(0x03000000);REQUIRE(fetch.writeCp15(cp15Selector(0,1,0,0),0x2078u)==cpu::CpuControlStatus::Ok);
 const auto prefetch=cpu::interp::stepArm(fetch,f.bus,memory::CpuArm9);
 REQUIRE(prefetch.status==cpu::interp::StepStatus::Abort);
 REQUIRE(fetch.cpsr.mode()==cpu::ProcessorMode::Abort);REQUIRE(fetch.currentPc()==0xFFFF000Cu);
 REQUIRE(fetch.r[14]==0x03000004u);
}

TEST_CASE("P8 BIOS LZ77 WRAM decompression expands overlapping backreferences","[p8][bios][lz77]"){
 auto ram=std::make_shared<memory::RamRegion>(0x400);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
 REQUIRE(bus.map(0x02000000,ram));
 REQUIRE(bus.write32(0x02000000,0x00000610,memory::CpuArm9));
 REQUIRE(bus.write8(0x02000004,0x20,memory::CpuArm9));
 REQUIRE(bus.write8(0x02000005,'A',memory::CpuArm9));
 REQUIRE(bus.write8(0x02000006,'B',memory::CpuArm9));
 REQUIRE(bus.write8(0x02000007,0x10,memory::CpuArm9));
 REQUIRE(bus.write8(0x02000008,0x01,memory::CpuArm9));
 std::array<uint32_t,16> r{};r[0]=0x02000000;r[1]=0x02000040;
 interrupts::IrqController irq;
 REQUIRE(bios::BiosHle::execute(0x11,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
 const char expected[]="ABABAB";for(unsigned i=0;i<6;++i){uint8_t v=0;REQUIRE(bus.read8(0x02000040+i,v,memory::CpuArm9));REQUIRE(v==uint8_t(expected[i]));}
}

TEST_CASE("P8 synthetic NitroROM ARM7 overlay loads into private WRAM and clears BSS","[p8][nitrofs][arm7]"){
 const auto image=testdata::makeSyntheticP7HomebrewImage();loader::HomebrewMachine machine;
 REQUIRE(loader::loadHomebrewImage(image.data(),image.size(),machine));
 REQUIRE(machine.nitroRom.loadArm7Overlay(8).has_value());
 REQUIRE(machine.loadArm7Overlay(8));
 uint32_t code=0,bss=1;
 REQUIRE(machine.arm7Bus().read32(0x03800020,code,memory::CpuArm7));
 REQUIRE(machine.arm7Bus().read32(0x03800024,bss,memory::CpuArm7));
 REQUIRE(code==0x44332211u);REQUIRE(bss==0u);
}

TEST_CASE("P8 card-ready event services ARM9 cartridge DMA from CARD_DATA port","[p8][dma][cartridge]"){
 memory::DsMemoryMap map;std::vector<uint8_t> rom(0x9000,0);
 rom[0x8800]=0x11;rom[0x8801]=0x22;rom[0x8802]=0x33;rom[0x8803]=0x44;
 rom[0x8804]=0x55;rom[0x8805]=0x66;rom[0x8806]=0x77;rom[0x8807]=0x88;
 REQUIRE(map.loadCartridgeImage(rom.data(),rom.size()));
 map.arm9Dma().writeSource(3,0x04100010);map.arm9Dma().writeDestination(3,0x02000100);
 map.arm9Dma().writeControl(3,0x80000000u|(5u<<27)|(1u<<26)|(2u<<23)|2u);
 auto& bus=map.arm9Bus();
 REQUIRE(bus.write32(0x040001A4,0x81000000u,memory::CpuArm9));
 REQUIRE(bus.write32(0x040001A8,0x880000B7u,memory::CpuArm9));
 REQUIRE(bus.write32(0x040001AC,0,memory::CpuArm9));
 uint32_t first=0,second=0;
 REQUIRE(bus.read32(0x02000100,first,memory::CpuArm9));
 REQUIRE(bus.read32(0x02000104,second,memory::CpuArm9));
 REQUIRE(first==0x44332211u);REQUIRE(second==0x88776655u);
 REQUIRE(map.arm9Dma().completedTransfers()==1);
}

TEST_CASE("P8 save-device detection chooses Flash SRAM and EEPROM profiles and persists metadata","[p8][backup][detection]"){
 auto marker=[](const char*text){std::vector<uint8_t> image(128,0);std::copy(text,text+std::char_traits<char>::length(text),image.begin()+16);return image;};
 const auto flash=marker("FLASH1M_V");auto fp=p7::detectBackupProfile(flash.data(),flash.size());
 REQUIRE(fp.markerMatched);REQUIRE(fp.type==p7::BackupType::Flash);REQUIRE(fp.size==131072);
 const auto sram=marker("SRAM_V");auto sp=p7::detectBackupProfile(sram.data(),sram.size());
 REQUIRE(sp.markerMatched);REQUIRE(sp.type==p7::BackupType::Sram);REQUIRE(sp.size==32768);
 const auto eeprom=marker("EEPROM_512_V");auto ep=p7::detectBackupProfile(eeprom.data(),eeprom.size());
 REQUIRE(ep.markerMatched);REQUIRE(ep.type==p7::BackupType::Eeprom);REQUIRE(ep.size==512);
 const auto root=std::filesystem::temp_directory_path()/"dsdou-p8-save-detect";
 std::filesystem::remove_all(root);memory::DsMemoryMap map;map.setSaveDirectory(root);
 std::vector<uint8_t> image(0x9000,0);std::copy("FLASH1M_V","FLASH1M_V"+9,image.begin()+0x100);
 REQUIRE(map.loadCartridgeImage(image.data(),image.size()));
 REQUIRE(map.backup().type()==p7::BackupType::Flash);REQUIRE(map.backup().size()==131072);
 bool metadata=false;for(const auto&entry:std::filesystem::directory_iterator(root))if(entry.path().extension()==".meta")metadata=true;
 REQUIRE(metadata);std::filesystem::remove_all(root);
}

TEST_CASE("P8 ARM barrel shifter handles register shift 32 and immediate RRX carry","[p8][arm][shifter]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=1;c.r[2]=32;f.arm(0x02000000,0xE1B00211); // MOVS r0,r1,LSL r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0);REQUIRE(c.cpsr.z());REQUIRE(c.cpsr.c());
 c.r[1]=2;c.cpsr.setFlag(1u<<29,true);f.arm(0x02000004,0xE1B00061); // MOVS r0,r1,RRX
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x80000001u);REQUIRE_FALSE(c.cpsr.c());
 c.r[1]=0x80000000u;f.arm(0x02000008,0xE1B00021); // MOVS r0,r1,LSR #32 (encoded zero)
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0);REQUIRE(c.cpsr.c());
 c.r[1]=0x80000001u;f.arm(0x0200000C,0xE1B00041); // MOVS r0,r1,ASR #32 (encoded zero)
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xFFFFFFFFu);REQUIRE(c.cpsr.c());
}

TEST_CASE("P8 ARM single transfers support shifted register address offsets","[p8][arm][load-store]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=0x02000100;c.r[2]=2;
 REQUIRE(f.bus.write32(0x02000108,0xDEADBEEFu,memory::CpuArm9));
 f.arm(0x02000000,0xE7910102); // LDR r0,[r1,r2,LSL #2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xDEADBEEFu);
 c.r[3]=0x02000120;c.r[4]=3;c.r[5]=0xAABBCCDD;
 f.arm(0x02000004,0xE7835104); // STR r5,[r3,r4,LSL #2]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 uint32_t stored=0;REQUIRE(f.bus.read32(0x0200012C,stored,memory::CpuArm9));REQUIRE(stored==0xAABBCCDD);
}

TEST_CASE("P8 synthetic end-to-end CPU cartridge DMA overlay save and BIOS smoke","[p8][integration]"){
 REQUIRE(runP8IntegrationSmoke());
}

TEST_CASE("P8 ARMv5 BLX immediate and register forms exchange state and link","[p8][arm][interworking]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 f.arm(0x02000000,0xFA000000u); // BLX immediate to ARM PC+8
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE(c.cpsr.t());REQUIRE(c.r[14]==0x02000004u);REQUIRE(c.currentPc()==0x02000008u);
 c.setThumbMode(false);c.r[15]=0x02000010;c.r[1]=0x02000021u;
 f.arm(0x02000010,0xE12FFF31u); // BLX r1
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE(c.cpsr.t());REQUIRE(c.currentPc()==0x02000020u);REQUIRE(c.r[14]==0x02000014u);
 c.setThumbMode(false);c.r[15]=0x02000030;c.r[1]=0x02000040u;
 f.arm(0x02000030,0xE12FFF31u);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE_FALSE(c.cpsr.t());REQUIRE(c.currentPc()==0x02000040u);
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);
 REQUIRE(f.bus.write32(0x02000000,0xE12FFF31u,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 LDM STM user-bank forms and LDM exception return restore SPSR","[p8][arm][multiple][banking]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[0]=0x02000100;c.r[8]=0x11111111;c.banked.user_sp_lr[0]=0x02000200;
 f.arm(0x02000000,0xE8E02100); // STMIA r0!,{r8,r13}^
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 uint32_t r8=0,sp=0;REQUIRE(f.bus.read32(0x02000100,r8,memory::CpuArm9));REQUIRE(f.bus.read32(0x02000104,sp,memory::CpuArm9));
 REQUIRE(r8==0x11111111);REQUIRE(sp==0x02000200);
 REQUIRE(f.bus.write32(0x02000100,0x22222222,memory::CpuArm9));REQUIRE(f.bus.write32(0x02000104,0x02000300,memory::CpuArm9));
 c.r[0]=0x02000100;f.arm(0x02000004,0xE8F02100); // LDMIA r0!,{r8,r13}^
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[8]==0x22222222);REQUIRE(c.banked.user_sp_lr[0]==0x02000300);
 const uint32_t saved=c.getCpsr();c.setMode(cpu::ProcessorMode::Irq);c.banked.spsr_irq=saved;
 c.r[0]=0x02000120;REQUIRE(f.bus.write32(0x02000120,0xABCDEF01,memory::CpuArm9));
 REQUIRE(f.bus.write32(0x02000124,0x02000080,memory::CpuArm9));
 f.arm(0x02000008,0xE8F08002); // LDMIA r0!,{r1,pc}^
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE(c.cpsr.mode()==cpu::ProcessorMode::Supervisor);REQUIRE(c.r[1]==0xABCDEF01);
 REQUIRE(c.currentPc()==0x02000080);REQUIRE(c.r[0]==0x02000128);
}

TEST_CASE("P8 ARM7 cartridge-slot DMA timing 2 reads CARD_DATA into main RAM","[p8][dma][arm7]"){
 memory::DsMemoryMap map;std::vector<uint8_t> rom(0x9000,0);
 rom[0x8800]=0x12;rom[0x8801]=0x34;rom[0x8802]=0x56;rom[0x8803]=0x78;
 REQUIRE(map.loadCartridgeImage(rom.data(),rom.size()));
 map.arm7Dma().writeSource(3,0x04100010);map.arm7Dma().writeDestination(3,0x02000100);
 map.arm7Dma().writeControl(3,0x80000000u|(2u<<28)|(1u<<26)|(2u<<23)|1u);
 auto& bus=map.arm7Bus();
 REQUIRE(bus.write32(0x040001A4,0x81000000u,memory::CpuArm7));
 REQUIRE(bus.write32(0x040001A8,0x880000B7u,memory::CpuArm7));
 REQUIRE(bus.write32(0x040001AC,0,memory::CpuArm7));
 uint32_t value=0;REQUIRE(bus.read32(0x02000100,value,memory::CpuArm7));
 REQUIRE(value==0x78563412u);REQUIRE(map.arm7Dma().completedTransfers()==1);
}

TEST_CASE("P8 ARM9 CLZ and QADD family execute while ARM7 rejects v5TE-only encodings","[p8][arm9][arm7][dsp]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=0;c.r[15]=0x02000000;f.arm(0x02000000,0xE16F0F11u); // CLZ r0,r1
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==32);
 c.r[1]=0x00F00000;c.r[15]=0x02000004;f.arm(0x02000004,0xE16F0F11u);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==8);
 c.r[1]=0x7FFFFFFF;c.r[2]=1;c.r[15]=0x02000008;f.arm(0x02000008,0xE1020051u); // QADD r0,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x7FFFFFFFu);REQUIRE(c.cpsr.value&(1u<<27));
 c.r[1]=1;c.r[2]=0x80000000u;c.r[15]=0x0200000C;f.arm(0x0200000C,0xE1220051u); // QSUB r0,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==0x7FFFFFFFu);
 c.r[1]=0;c.r[2]=0x60000000u;c.r[15]=0x02000010;f.arm(0x02000010,0xE1420051u); // QDADD r0,r0,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==0x7FFFFFFFu);
 c.r[1]=0xFFFFFFFFu;c.r[2]=0x7FFFFFFFu;c.r[15]=0x02000014;f.arm(0x02000014,0xE1620051u); // QDSUB r0,r0,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==0x80000000u);
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);
 REQUIRE(f.bus.write32(0x02000000,0xE16F0F11u,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 ARM9 signed halfword DSP multiply family and sticky Q overflow","[p8][arm9][dsp]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=0xFFFEu;c.r[2]=3;c.r[3]=10;c.r[15]=0x02000000;
 f.arm(0x02000000,0xE1003281u); // SMLAxy r0,r1,r2,r3
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[0]==4);
 c.r[1]=0x00020000u;c.r[2]=3;c.r[3]=5;c.r[15]=0x02000004;
 f.arm(0x02000004,0xE1243281u); // SMLAWy r4,r1,r2,r3
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[4]==11);
 c.r[15]=0x02000008;f.arm(0x02000008,0xE12402A1u); // SMULWy r4,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[4]==6);
 c.r[1]=2;c.r[2]=3;c.r[4]=1;c.r[6]=5;c.r[15]=0x0200000C;
 f.arm(0x0200000C,0xE1446281u); // SMLALxy r6,r4,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[6]==11);REQUIRE(c.r[4]==1);
 c.r[1]=0xFFFEu;c.r[2]=3;c.r[15]=0x02000010;
 f.arm(0x02000010,0xE1640281u); // SMULxy r4,r1,r2
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[4]==uint32_t(-6));
 c.r[1]=1;c.r[2]=1;c.r[3]=0x7FFFFFFFu;c.r[15]=0x02000014;
 f.arm(0x02000014,0xE1003281u);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0x80000000u);REQUIRE(c.cpsr.value&(1u<<27));
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);
 REQUIRE(f.bus.write32(0x02000000,0xE1003281u,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Unimplemented);
}

TEST_CASE("P8 ARM9 LDR-to-PC performs interworking while ARM7 retains ARM state","[p8][arm][interworking]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 c.r[1]=0x02000100;REQUIRE(f.bus.write32(0x02000100,0x02000021,memory::CpuArm9));
 f.arm(0x02000000,0xE591F000u); // LDR pc,[r1]
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Branch);
 REQUIRE(c.cpsr.t());REQUIRE(c.currentPc()==0x02000020);
 cpu::Arm7State arm7;arm7.resetForHomebrew(0x02000000);arm7.r[1]=0x02000100;
 REQUIRE(f.bus.write32(0x02000100,0x02000021,memory::CpuArm7));
 REQUIRE(f.bus.write32(0x02000000,0xE591F000u,memory::CpuArm7));
 REQUIRE(cpu::interp::stepArm(arm7,f.bus,memory::CpuArm7).status==cpu::interp::StepStatus::Branch);
 REQUIRE_FALSE(arm7.cpsr.t());REQUIRE(arm7.currentPc()==0x02000020);
}

TEST_CASE("P8 clean-room exception vector pages are mapped for ARM9 low/high and ARM7 low vectors","[p8][exceptions][memory]"){
 memory::DsMemoryMap map;uint32_t value=0;
 REQUIRE(map.arm9Bus().read32(0x00000018,value,memory::CpuArm9));REQUIRE(value==0xEAFFFFFEu);
 REQUIRE(map.arm9Bus().read32(0xFFFF0018,value,memory::CpuArm9));REQUIRE(value==0xEAFFFFFEu);
 REQUIRE(map.arm7Bus().read32(0x00000018,value,memory::CpuArm7));REQUIRE(value==0xEAFFFFFEu);
}


TEST_CASE("P12 ARM9 CP15 c2 data and instruction cacheability support MCR/MRC readback","[p12][cp15]"){
 CpuFixture f;cpu::Arm9State c;c.resetForHomebrew(0x02000000);
 f.arm(0x02000000,0xEE021F10); // MCR p15,0,r1,c2,c0,0
 f.arm(0x02000004,0xEE022F30); // MCR p15,0,r2,c2,c0,1
 f.arm(0x02000008,0xEE120F10); // MRC p15,0,r0,c2,c0,0
 f.arm(0x0200000C,0xEE123F30); // MRC p15,0,r3,c2,c0,1
 c.r[1]=0xA5u;c.r[2]=0x5Au;
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[0]==0xA5u);
 REQUIRE(cpu::interp::stepArm(c,f.bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0x5Au);
}


TEST_CASE("P8 CP15 c7 accepts only implemented cache-maintenance hooks","[p8][cp15][cache]"){
 cpu::Arm9State c;
 REQUIRE(c.writeCp15(cp15Selector(0,7,5,0),0)==cpu::CpuControlStatus::Ok); // invalidate entire instruction cache hook
 REQUIRE(c.writeCp15(cp15Selector(0,7,1,0),0)==cpu::CpuControlStatus::NotImplemented); // reserved selector
 REQUIRE(c.writeCp15(cp15Selector(0,7,0,4),0)==cpu::CpuControlStatus::NotImplemented); // WFI requires scheduler integration
}
