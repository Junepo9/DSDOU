#include "synthetic_homebrew.h"
#include <algorithm>
#include <stdexcept>

namespace dsdou::testdata {
namespace {
void put16(std::vector<uint8_t>& b,std::size_t o,uint16_t v){b[o]=uint8_t(v);b[o+1]=uint8_t(v>>8);}
void put32(std::vector<uint8_t>& b,std::size_t o,uint32_t v){for(unsigned i=0;i<4;++i)b[o+i]=uint8_t(v>>(i*8));}
uint16_t crc16(const uint8_t* p,std::size_t n){
 uint16_t crc=0xFFFF;
 for(std::size_t i=0;i<n;++i){crc^=p[i];for(int bit=0;bit<8;++bit)crc=(crc&1)?uint16_t((crc>>1)^0xA001):uint16_t(crc>>1);}
 return crc;
}
}
std::vector<uint8_t> makeSyntheticHomebrewImage(){
 // This is synthetic metadata and hand-encoded ARM instructions only.
 // Logo bytes are generated to satisfy the documented checksum field; they are
 // not a Nintendo logo and this image is not intended for retail firmware boot.
 std::vector<uint8_t> image(0x8008,0);
 const char title[]="DSDOU TEST";std::copy(title,title+sizeof(title)-1,image.begin());
 const char game[]="TST0";std::copy(game,game+4,image.begin()+0x0C);
 image[0x10]='0';image[0x11]='0';image[0x12]=0;
 put32(image,0x20,0x4000);put32(image,0x24,0x02000000);put32(image,0x28,0x02000000);put32(image,0x2C,40);
 put32(image,0x30,0x8000);put32(image,0x34,0x03800000);put32(image,0x38,0x03800000);put32(image,0x3C,8);
 put32(image,0x40,0x200);put32(image,0x44,0x20);put32(image,0x48,0x220);put32(image,0x4C,0x20);
 put32(image,0x50,0x240);put32(image,0x54,8);put32(image,0x58,0x248);put32(image,0x5C,8);
 put32(image,0x80,uint32_t(image.size()));put32(image,0x84,0x4000);
 bool found=false;
 for(uint32_t patch=0;patch<=0xFFFF;++patch){
  image[0x15A]=uint8_t(patch);image[0x15B]=uint8_t(patch>>8);
  if(crc16(image.data()+0xC0,0x9C)==0xCF56){found=true;break;}
 }
 if(!found)throw std::runtime_error("synthetic logo checksum patch not found");
 put16(image,0x15C,0xCF56);put16(image,0x15E,crc16(image.data(),0x15E));
 const uint32_t arm9[]={
  0xE3A00007, // MOV r0,#7
  0xE3A01005, // MOV r1,#5
  0xE3A03402, // MOV r3,#0x02000000
  0xE2833C01, // ADD r3,r3,#0x100
  0xE0802001, // ADD r2,r0,r1
  0xE5832000, // STR r2,[r3]
  0xE5934000, // LDR r4,[r3]
  0xE354000C, // CMP r4,#12
  0xE3A05042, // MOV r5,#0x42
  0xEAFFFFFE  // B .
 };
 for(std::size_t i=0;i<10;++i)put32(image,0x4000+i*4,arm9[i]);
 put32(image,0x8000,0xE3A00003);put32(image,0x8004,0xEAFFFFFE);
 return image;
}

std::vector<uint8_t> makeSyntheticP5HomebrewImage(){
 auto image=makeSyntheticHomebrewImage();
 image.resize(0x8120,0);
 put32(image,0x2C,0x120);
 put32(image,0x80,uint32_t(image.size()));
 std::vector<uint32_t> code;
 auto ldr=[&](unsigned rd,unsigned literalWord){
  const uint32_t instructionIndex=uint32_t(code.size());
  const uint32_t literalAddress=literalWord*4;
  const uint32_t pcAddress=instructionIndex*4+8;
  code.push_back(0xE59F0000u|(rd<<12)|(literalAddress-pcAddress));
 };
 auto movImm=[&](unsigned rd,uint32_t value){code.push_back(0xE3A00000u|(rd<<12)|(value&0xFFu));};
 auto swi=[&](uint8_t number){code.push_back(0xEF000000u|(uint32_t(number)<<16));};
 auto str=[&](unsigned rd,unsigned rn){code.push_back(0xE5800000u|(rn<<16)|(rd<<12));};
 auto strb=[&](unsigned rd,unsigned rn){code.push_back(0xE5C00000u|(rn<<16)|(rd<<12));};
 // Enable physical bank A as Engine A BG VRAM before touching the BG window.
 ldr(0,55);movImm(1,0x81);strb(1,0);
 // Palette[1] = red (BGR555), BG0CNT = charbase 1, screen map entry = tile 0.
 ldr(0,40);ldr(1,41);movImm(2,1);swi(0x0B);
 ldr(0,42);ldr(1,43);movImm(2,1);swi(0x0B);
 ldr(0,44);ldr(1,45);movImm(2,1);swi(0x0B);
 // Copy eight words of a synthetic all-color-1 4bpp tile.
 ldr(0,46);ldr(1,47);ldr(2,48);swi(0x0B);
 // Enable Engine A graphics mode and BG0.
 ldr(0,49);ldr(1,50);str(1,0);
 // Enable VBlank IRQ source, ARM9 IE bit 0, and IME.
 ldr(0,51);ldr(1,52);movImm(2,1);swi(0x0B);
 ldr(0,53);movImm(1,1);str(1,0);
 ldr(0,54);movImm(1,1);str(1,0);
 // Wait for VBlank, then remain in a deterministic branch loop.
 swi(0x05);
 code.push_back(0xEAFFFFFEu);
 for(std::size_t i=0;i<code.size();++i)put32(image,0x4000+i*4,code[i]);
 const uint32_t literals[16]={
  0x020000E0,0x05000002,0x020000E2,0x04000008,0x020000E4,
  0x06000000,0x020000E8,0x06004000,(1u<<26)|8u,0x04000000,
  (1u<<16)|(1u<<8),0x020000E6,0x04000004,0x04000210,0x04000208,0x04000240
 };
 for(unsigned i=0;i<16;++i)put32(image,0x4000+(40+i)*4,literals[i]);
 put16(image,0x4000+0xE0,0x001F);
 put16(image,0x4000+0xE2,0x0004);
 put16(image,0x4000+0xE4,0x0000);
 put16(image,0x4000+0xE6,0x0008);
 for(unsigned i=0;i<8;++i)put32(image,0x4000+0xE8+i*4,0x11111111u);
 put16(image,0x15E,crc16(image.data(),0x15E));
 return image;
}

}

namespace dsdou::testdata {
std::vector<uint8_t> makeSyntheticP6HomebrewImage(){
 auto image=makeSyntheticHomebrewImage();
 image.resize(0x8600,0);
 put32(image,0x2C,0x600);
 put32(image,0x80,uint32_t(image.size()));
 std::vector<uint32_t> code;
 auto ldr=[&](unsigned rd,unsigned literalIndex){
  const uint32_t instructionIndex=uint32_t(code.size());
  const uint32_t literalAddress=(140u+literalIndex)*4u;
  const uint32_t pcAddress=instructionIndex*4u+8u;
  code.push_back(0xE59F0000u|(rd<<12)|(literalAddress-pcAddress));
 };
 auto movImm=[&](unsigned rd,uint32_t value){code.push_back(0xE3A00000u|(rd<<12)|(value&0xFFu));};
 auto swi=[&](uint8_t number){code.push_back(0xEF000000u|(uint32_t(number)<<16));};
 auto str=[&](unsigned rd,unsigned rn){code.push_back(0xE5800000u|(rn<<16)|(rd<<12));};
 auto strb=[&](unsigned rd,unsigned rn){code.push_back(0xE5C00000u|(rn<<16)|(rd<<12));};
 auto ldrb=[&](unsigned rd,unsigned rn){code.push_back(0xE5D00000u|(rn<<16)|(rd<<12));};
 auto copyHalf=[&](unsigned src,unsigned dst){ldr(0,src);ldr(1,dst);movImm(2,1);swi(0x0B);};
 auto copyWords=[&](unsigned src,unsigned dst){ldr(0,src);ldr(1,dst);ldr(2,10);swi(0x0B);};
 ldr(0,0);movImm(1,0x81);strb(1,0); // bank A -> Engine A BG
 ldr(0,1);movImm(1,0x84);strb(1,0); // bank C -> Engine B BG
 copyHalf(2,3);copyHalf(4,5);copyHalf(6,7);copyWords(8,9); // Engine A BG0
 copyHalf(11,12);copyHalf(13,14);copyHalf(15,16);copyWords(17,18); // Engine A BG1
 copyHalf(19,20);copyHalf(21,22);copyHalf(23,24);copyWords(25,26); // Engine B BG0
 ldr(0,27);ldr(1,28);str(1,0);
 ldr(0,29);ldr(1,30);str(1,0);
 copyHalf(31,32); // DISPSTAT VBlank IRQ enable
 ldr(0,33);movImm(1,1);str(1,0); // IE
 ldr(0,34);movImm(1,1);str(1,0); // IME
 ldr(0,35);ldrb(1,0);ldr(0,36);str(1,0); // KEYINPUT low byte -> main RAM
 swi(0x05);
 code.push_back(0xEAFFFFFEu);
 for(std::size_t i=0;i<code.size();++i)put32(image,0x4000+i*4,code[i]);
 const uint32_t literals[37]={
  0x04000240,0x04000242,
  0x02000300,0x05000002,0x02000302,0x04000008,0x02000304,0x06000000,
  0x02000310,0x06004000,(1u<<26)|8u,
  0x02000308,0x05000004,0x0200030A,0x0400000A,0x0200030C,0x06000800,
  0x02000330,0x06008000,0x0200030E,0x05000402,
  0x02000372,0x04001008,0x02000370,0x06200000,0x02000350,0x06204000,
  0x04000000,0x00010300,0x04001000,0x00010100,
  0x02000306,0x04000004,0x04000210,0x04000208,0x04000130,0x02000100
 };
 for(unsigned i=0;i<37;++i)put32(image,0x4000+(140u+i)*4u,literals[i]);
 put16(image,0x4300,0x001F);put16(image,0x4302,0x0005);put16(image,0x4304,0);
 put16(image,0x4306,0x0008);put16(image,0x4308,0x03E0);put16(image,0x430A,0x0108);
 put16(image,0x430C,0);put16(image,0x430E,0x7C00);
 for(unsigned i=0;i<8;++i){
  put32(image,0x4310+i*4,0x11111111u);
  put32(image,0x4330+i*4,0x22222222u);
  put32(image,0x4350+i*4,0x11111111u);
 }
 put16(image,0x4370,0);put16(image,0x4372,0x0004);
 put16(image,0x15E,crc16(image.data(),0x15E));
 return image;
}
}

namespace dsdou::testdata {
std::vector<uint8_t> makeSyntheticP7HomebrewImage(){
 auto image=makeSyntheticHomebrewImage();
 image.resize(0x9000,0);
 put32(image,0x40,0x200);put32(image,0x44,0x12);
 put32(image,0x48,0x240);put32(image,0x4C,8);
 put32(image,0x50,0x260);put32(image,0x54,0x20);
 put32(image,0x58,0x280);put32(image,0x5C,0x20);
 put32(image,0x80,uint32_t(image.size()));
 // Root FNT directory has one file: /test.bin, file ID 0.
 put32(image,0x200,8);put16(image,0x204,0);put16(image,0x206,1);
 image[0x208]=8;std::copy_n("test.bin",8,image.begin()+0x209);image[0x211]=0;
 // One FAT entry points to synthetic payload bytes.
 put32(image,0x240,0x8800);put32(image,0x244,0x8804);
 image[0x8800]=0x11;image[0x8801]=0x22;image[0x8802]=0x33;image[0x8803]=0x44;
 // Overlay ID 7 loads the same file to main RAM and clears four BSS bytes.
 put32(image,0x260,7);put32(image,0x264,0x02001000);put32(image,0x268,8);
 put32(image,0x26C,4);put32(image,0x270,0);put32(image,0x274,0);
 put32(image,0x278,0);put32(image,0x27C,0);
 // ARM7 overlay ID 8 uses the same synthetic payload in private WRAM.
 put32(image,0x280,8);put32(image,0x284,0x03800020);put32(image,0x288,8);
 put32(image,0x28C,4);put32(image,0x290,0);put32(image,0x294,0);
 put32(image,0x298,0);put32(image,0x29C,0);
 put16(image,0x15E,crc16(image.data(),0x15E));
 return image;
}
}

namespace dsdou::testdata {
std::vector<uint8_t> makeSyntheticP9HomebrewImage(){
 auto image=makeSyntheticP7HomebrewImage();
 const char title[]="DSDOU P9 TEST";
 std::fill(image.begin(),image.begin()+0x0C,0);
 std::copy(title,title+sizeof(title)-1,image.begin());
 const char gameCode[]="P9G0";
 std::copy(gameCode,gameCode+4,image.begin()+0x0C);
 put16(image,0x15E,crc16(image.data(),0x15E));
 return image;
}

}
