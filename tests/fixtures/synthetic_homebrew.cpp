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
}
