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
TEST_CASE("unsupported instruction preserves raw opcode"){
 using namespace memory;auto ram=std::make_shared<RamRegion>(16);MemoryBus b(AlignmentPolicy::Allow);REQUIRE(b.map(0,ram));REQUIRE(b.write32(0,0xEF000001,CpuArm9));cpu::Arm9State c;c.r[15]=0;auto r=cpu::interp::stepArm(c,b);REQUIRE(r.status==cpu::interp::StepStatus::Unimplemented);REQUIRE(r.raw==0xEF000001);
}
TEST_CASE("Thumb decoder explicitly reports deferred"){
 auto d=cpu::interp::decodeThumb(0x2001);REQUIRE_FALSE(d.implemented);REQUIRE(d.raw==0x2001);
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
