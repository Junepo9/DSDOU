#include "thumb_decode.h"
namespace dsdou::cpu::interp {
ThumbDecoded decodeThumb(uint16_t x){
 bool ok=(x&0xFF00)==0xDF00; // SWI is surfaced as an exception trap; HLE is external.
 if((x&0xE000)==0x2000)ok=true;                         // MOV/CMP/ADD/SUB immediate
 else if((x&0xF800)==0x1800)ok=true;                    // ADD/SUB register or 3-bit immediate
 else if((x&0xE000)==0x0000)ok=true;                    // LSL/LSR/ASR immediate
 else if((x&0xFC00)==0x4000){const unsigned alu=(x>>6)&15;ok=alu==0||alu==1||alu==2||alu==3||alu==4||alu==8||alu==10||alu==12||alu==13||alu==14||alu==15;} // supported register ALU subset
 else if((x&0xFC00)==0x4400)ok=true;                    // high-register ADD/CMP/MOV/BX/BLX
 else if((x&0xF000)==0x5000)ok=true;                    // register-offset load/store
 else if((x&0xE000)==0x6000)ok=true;                    // immediate word/byte load/store
 else if((x&0xF000)==0x8000)ok=true;                    // immediate halfword load/store
 else if((x&0xF000)==0x9000)ok=true;                    // SP-relative load/store
 else if((x&0xF800)==0x4800)ok=true;                    // PC-relative LDR
 else if((x&0xF000)==0xD000&&((x>>8)&15)<14)ok=true;     // conditional branch
 else if((x&0xF000)==0xB000)ok=true;                    // ADD/SUB SP\n else if((x&0xF600)==0xB400)ok=true;                    // PUSH/POP\n else if((x&0xF000)==0xA000)ok=true;                    // PC/SP-relative address\n else if((x&0xF000)==0xC000)ok=true;                    // LDMIA/STMIA\n else if((x&0xF800)==0xF000)ok=true;                    // BL/BLX prefix\n else if((x&0xF800)==0xF800||(x&0xF800)==0xE800)ok=true; // BL/BLX suffix\n else if((x&0xF800)==0xE000)ok=true;                    // unconditional branch
 return {x,ok};
}
}
