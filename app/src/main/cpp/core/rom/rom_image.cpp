#include "rom_image.h"
#include "nds_header.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <zlib.h>
namespace dsdou::rom {
namespace {
constexpr std::size_t kMaximumRomBytes=512ull*1024ull*1024ull;
uint16_t le16(const uint8_t*p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
uint32_t le32(const uint8_t*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
bool range(std::size_t o,std::size_t n,std::size_t size){return o<=size&&n<=size-o;}
bool magic(const std::vector<uint8_t>&b,std::initializer_list<uint8_t>sig){return b.size()>=sig.size()&&std::equal(sig.begin(),sig.end(),b.begin());}
class Sha256{
 static constexpr std::array<uint32_t,64> k{{
  0x428A2F98u,0x71374491u,0xB5C0FBCFu,0xE9B5DBA5u,0x3956C25Bu,0x59F111F1u,0x923F82A4u,0xAB1C5ED5u,
  0xD807AA98u,0x12835B01u,0x243185BEu,0x550C7DC3u,0x72BE5D74u,0x80DEB1FEu,0x9BDC06A7u,0xC19BF174u,
  0xE49B69C1u,0xEFBE4786u,0x0FC19DC6u,0x240CA1CCu,0x2DE92C6Fu,0x4A7484AAu,0x5CB0A9DCu,0x76F988DAu,
  0x983E5152u,0xA831C66Du,0xB00327C8u,0xBF597FC7u,0xC6E00BF3u,0xD5A79147u,0x06CA6351u,0x14292967u,
  0x27B70A85u,0x2E1B2138u,0x4D2C6DFCu,0x53380D13u,0x650A7354u,0x766A0ABBu,0x81C2C92Eu,0x92722C85u,
  0xA2BFE8A1u,0xA81A664Bu,0xC24B8B70u,0xC76C51A3u,0xD192E819u,0xD6990624u,0xF40E3585u,0x106AA070u,
  0x19A4C116u,0x1E376C08u,0x2748774Cu,0x34B0BCB5u,0x391C0CB3u,0x4ED8AA4Au,0x5B9CCA4Fu,0x682E6FF3u,
  0x748F82EEu,0x78A5636Fu,0x84C87814u,0x8CC70208u,0x90BEFFFAu,0xA4506CEBu,0xBEF9A3F7u,0xC67178F2u}};
 std::array<uint32_t,8> h_{{0x6A09E667u,0xBB67AE85u,0x3C6EF372u,0xA54FF53Au,0x510E527Fu,0x9B05688Cu,0x1F83D9ABu,0x5BE0CD19u}};
 std::array<uint8_t,64> buffer_{};std::size_t used_=0;uint64_t bits_=0;
 static uint32_t rotr(uint32_t x,unsigned n){return(x>>n)|(x<<(32-n));}
 void transform(const uint8_t*p){
  uint32_t w[64]{};
  for(unsigned i=0;i<16;++i)w[i]=(uint32_t(p[4*i])<<24)|(uint32_t(p[4*i+1])<<16)|(uint32_t(p[4*i+2])<<8)|p[4*i+3];
  for(unsigned i=16;i<64;++i){uint32_t a=rotr(w[i-15],7)^rotr(w[i-15],18)^(w[i-15]>>3),b=rotr(w[i-2],17)^rotr(w[i-2],19)^(w[i-2]>>10);w[i]=w[i-16]+a+w[i-7]+b;}
  uint32_t a=h_[0],b=h_[1],c=h_[2],d=h_[3],e=h_[4],f=h_[5],g=h_[6],h=h_[7];
  for(unsigned i=0;i<64;++i){uint32_t s1=rotr(e,6)^rotr(e,11)^rotr(e,25),ch=(e&f)^(~e&g),t1=h+s1+ch+k[i]+w[i],s0=rotr(a,2)^rotr(a,13)^rotr(a,22),maj=(a&b)^(a&c)^(b&c),t2=s0+maj;h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;}
  h_[0]+=a;h_[1]+=b;h_[2]+=c;h_[3]+=d;h_[4]+=e;h_[5]+=f;h_[6]+=g;h_[7]+=h;
 }
public:
 void update(const uint8_t*p,std::size_t n){bits_+=uint64_t(n)*8u;while(n){std::size_t take=std::min(n,64-used_);std::copy_n(p,take,buffer_.begin()+used_);p+=take;n-=take;used_+=take;if(used_==64){transform(buffer_.data());used_=0;}}}
 std::array<uint8_t,32> finish(){uint64_t bits=bits_;buffer_[used_++]=0x80;if(used_>56){std::fill(buffer_.begin()+used_,buffer_.end(),0);transform(buffer_.data());used_=0;}std::fill(buffer_.begin()+used_,buffer_.begin()+56,0);for(unsigned i=0;i<8;++i)buffer_[63-i]=uint8_t(bits>>(8*i));transform(buffer_.data());std::array<uint8_t,32> out{};for(unsigned i=0;i<8;++i)for(unsigned j=0;j<4;++j)out[i*4+j]=uint8_t(h_[i]>>(24-8*j));return out;}
};
bool inflateBytes(const uint8_t*input,std::size_t size,int windowBits,std::vector<uint8_t>&out,std::string&error){
 if(size>std::numeric_limits<uInt>::max()){error="Compressed input exceeds zlib's stream limit.";return false;}
 z_stream s{};if(inflateInit2(&s,windowBits)!=Z_OK){error="Could not initialize zlib decompression.";return false;}
 s.next_in=const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input));s.avail_in=uInt(size);
 std::array<uint8_t,65536> chunk{};int status=Z_OK;out.clear();
 while(status==Z_OK){s.next_out=chunk.data();s.avail_out=uInt(chunk.size());status=inflate(&s,Z_NO_FLUSH);std::size_t made=chunk.size()-s.avail_out;if(made>kMaximumRomBytes-out.size()){inflateEnd(&s);error="Decompressed ROM exceeds the 512 MiB safety limit.";return false;}out.insert(out.end(),chunk.begin(),chunk.begin()+made);if(status==Z_BUF_ERROR&&s.avail_in==0)break;}
 inflateEnd(&s);if(status!=Z_STREAM_END){error="Compressed ROM is truncated, corrupt, or unsupported.";return false;}return true;
}
struct ZipEntry{std::string name;uint16_t flags=0,method=0;uint32_t crc=0,compressed=0,uncompressed=0,local=0;};
bool extractZip(const std::vector<uint8_t>&z,std::vector<uint8_t>&image,std::string&error){
 if(z.size()<22){error="ZIP archive is truncated.";return false;}
 const std::size_t start=z.size()>65557?z.size()-65557:0;std::size_t eocd=std::string::npos;
 for(std::size_t p=z.size()-22+1;p-->start;)if(le32(z.data()+p)==0x06054B50u){eocd=p;break;}
 if(eocd==std::string::npos){error="ZIP end-of-central-directory record not found.";return false;}
 uint16_t disk=le16(z.data()+eocd+4),cdDisk=le16(z.data()+eocd+6),onDisk=le16(z.data()+eocd+8),count=le16(z.data()+eocd+10),comment=le16(z.data()+eocd+20);
 uint32_t cdSize=le32(z.data()+eocd+12),cdOffset=le32(z.data()+eocd+16);
 if(disk||cdDisk||onDisk!=count||count==0xFFFFu||cdSize==0xFFFFFFFFu||cdOffset==0xFFFFFFFFu||!range(eocd,22u+comment,z.size())||!range(cdOffset,cdSize,eocd)){error="Multi-disk and ZIP64 archives are unsupported; use a standard ZIP archive.";return false;}
 std::vector<ZipEntry> entries;std::size_t p=cdOffset;
 for(unsigned i=0;i<count;++i){
  if(!range(p,46,z.size())||le32(z.data()+p)!=0x02014B50u){error="ZIP central directory is malformed.";return false;}
  ZipEntry e;e.flags=le16(z.data()+p+8);e.method=le16(z.data()+p+10);e.crc=le32(z.data()+p+16);e.compressed=le32(z.data()+p+20);e.uncompressed=le32(z.data()+p+24);
  uint16_t nl=le16(z.data()+p+28),el=le16(z.data()+p+30),cl=le16(z.data()+p+32);e.local=le32(z.data()+p+42);
  std::size_t record=46u+nl+el+cl;if(!range(p,record,z.size())){error="ZIP entry exceeds archive bounds.";return false;}
  e.name.assign(reinterpret_cast<const char*>(z.data()+p+46),nl);p+=record;
  std::string lower=e.name;std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return char(std::tolower(c));});
  if(lower.size()>=4&&lower.compare(lower.size()-4,4,".nds")==0&&e.uncompressed&&e.uncompressed<=kMaximumRomBytes)entries.push_back(std::move(e));
 }
 std::sort(entries.begin(),entries.end(),[](const ZipEntry&a,const ZipEntry&b){return a.uncompressed>b.uncompressed;});
 if(entries.empty()){error="ZIP archive contains no bounded .nds entry.";return false;}
 std::string reason="ZIP archive contains no valid NDS candidate.";
 for(const auto&e:entries){
  if(e.flags&1u){reason="ZIP entry is encrypted; import a legally decrypted .nds file.";continue;}
  if(!e.compressed||e.compressed>kMaximumRomBytes){reason="ZIP entry exceeds the 512 MiB extraction limit.";continue;}
  if(!range(e.local,30,z.size())||le32(z.data()+e.local)!=0x04034B50u){reason="ZIP local file header is invalid.";continue;}
  uint16_t nl=le16(z.data()+e.local+26),el=le16(z.data()+e.local+28);std::size_t data=std::size_t(e.local)+30u+nl+el;
  if(!range(data,e.compressed,z.size())){reason="ZIP compressed entry exceeds archive bounds.";continue;}
  std::vector<uint8_t> candidate;
  if(e.method==0){if(e.compressed!=e.uncompressed){reason="Stored ZIP entry sizes disagree.";continue;}candidate.assign(z.begin()+data,z.begin()+data+e.compressed);}
  else if(e.method==8){if(!inflateBytes(z.data()+data,e.compressed,-MAX_WBITS,candidate,reason))continue;}
  else{reason="ZIP compression method unsupported; use Stored or Deflate entries.";continue;}
  if(candidate.size()!=e.uncompressed||uint32_t(::crc32(0,reinterpret_cast<const Bytef*>(candidate.data()),uInt(candidate.size())))!=e.crc){reason="ZIP entry size or CRC-32 validation failed.";continue;}
  if(!parseNdsHeader(candidate.data(),candidate.size())){reason="Largest ZIP .nds entry has invalid NDS header or required ARM bounds.";continue;}
  image=std::move(candidate);return true;
 }
 error=reason;return false;
}
bool readInput(const std::filesystem::path&path,std::vector<uint8_t>&data,std::string&error){
 std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in){error="Could not open ROM image: "+path.string();return false;}
 auto end=in.tellg();if(end<=0){error="ROM image is empty or unreadable.";return false;}
 if(uint64_t(end)>kMaximumRomBytes){error="Raw or compressed ROM input exceeds 512 MiB.";return false;}
 data.resize(std::size_t(end));in.seekg(0);if(!in.read(reinterpret_cast<char*>(data.data()),std::streamsize(data.size()))){error="Could not read the complete ROM image.";return false;}return true;
}
bool writeCanonical(const std::filesystem::path&path,const std::vector<uint8_t>&data,std::string&error){
 std::error_code ec;std::filesystem::create_directories(path.parent_path(),ec);if(ec){error="Could not create canonical ROM directory: "+ec.message();return false;}
 auto temp=path;temp+=".tmp";
 {std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out){error="Could not create temporary canonical ROM file.";return false;}out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));out.flush();if(!out){out.close();std::filesystem::remove(temp,ec);error="Could not finish canonical ROM write.";return false;}}
 ec.clear();if(std::filesystem::exists(path,ec)&&!ec){std::filesystem::remove(temp,ec);return true;}
 ec.clear();std::filesystem::rename(temp,path,ec);if(ec){std::filesystem::remove(temp,ec);error="Could not atomically finalize canonical ROM file.";return false;}return true;
}
}
std::string sha256Hex(const uint8_t*data,std::size_t size){if(!data&&size)return {};Sha256 sha;if(size)sha.update(data,size);auto d=sha.finish();std::ostringstream out;out<<std::hex<<std::setfill('0');for(uint8_t b:d)out<<std::setw(2)<<unsigned(b);return out.str();}
EncryptionInfo inspectEncryption(const uint8_t*image,std::size_t size){
 EncryptionInfo info;if(!image||size<kNdsHeaderBytes)return info;
 uint32_t arm9=le32(image+0x20);info.secureAreaPresent=arm9>=0x4000u&&arm9<0x8000u;info.dsiUnitCode=(image[0x12]&2u)!=0;info.key2TransportRelevant=info.secureAreaPresent||info.dsiUnitCode;
 if(info.secureAreaPresent&&range(arm9,8,size)){
  static constexpr uint8_t plain[8]={'e','n','c','r','y','O','b','j'},destroyed[8]={0xFF,0xDE,0xFF,0xE7,0xFF,0xDE,0xFF,0xE7};
  info.secureAreaIdPlaintext=std::equal(plain,plain+8,image+arm9);info.secureAreaIdDestroyed=std::equal(destroyed,destroyed+8,image+arm9);info.secureAreaZeroFillBypass=range(arm9,0x800,size)&&std::all_of(image+arm9,image+arm9+0x800,[](uint8_t b){return b==0;});info.secureAreaBypassEntrySafe=uint64_t(le32(image+0x24))>=uint64_t(le32(image+0x28))+0x800u;info.key1MayBeRequired=!info.secureAreaIdPlaintext&&!info.secureAreaIdDestroyed&&!info.secureAreaZeroFillBypass;
 }
 if(info.dsiUnitCode&&size>=0x230){info.dsiModcryptAdvertised=(image[0x1C]&2u)!=0;if(info.dsiModcryptAdvertised){uint32_t a1=le32(image+0x220),s1=le32(image+0x224),a2=le32(image+0x228),s2=le32(image+0x22C);info.modcryptRangesValid=(!s1||(a1>=kNdsHeaderBytes&&range(a1,s1,size)))&&(!s2||(a2>=kNdsHeaderBytes&&range(a2,s2,size)));}}
 return info;
}
bool loadRomFile(const std::filesystem::path&source,const std::filesystem::path&romDirectory,RomImage&result,std::string&error){
 error.clear();std::vector<uint8_t>input,normalized;if(!readInput(source,input,error))return false;
 if(magic(input,{0x50,0x4B,0x03,0x04})||magic(input,{0x50,0x4B,0x05,0x06})){if(!extractZip(input,normalized,error))return false;}
 else if(magic(input,{0x1F,0x8B})){if(!inflateBytes(input.data(),input.size(),MAX_WBITS+16,normalized,error))return false;}
 else if(magic(input,{0xFD,0x37,0x7A,0x58,0x5A,0x00})){error="XZ-compressed ROM detected. XZ decoder is not bundled; import a normalized .nds.";return false;}
 else if(magic(input,{0x42,0x5A,0x68})){error="BZIP2-compressed ROM detected. BZIP2 decoder is not bundled; import a normalized .nds.";return false;}
 else if(magic(input,{0x37,0x7A,0xBC,0xAF,0x27,0x1C})){error="7z archive detected. Extract its lawful .nds entry before import.";return false;}
 else if(magic(input,{0x52,0x61,0x72,0x21,0x1A,0x07})){error="RAR archive detected. Extract its lawful .nds entry before import.";return false;}
 else normalized=std::move(input);
 const auto parsed=parseNdsHeader(normalized.data(),normalized.size());if(!parsed){error="No usable NDS image: "+parsed.message;return false;}
 RomImage candidate;candidate.bytes=std::move(normalized);candidate.sha256=sha256Hex(candidate.bytes.data(),candidate.bytes.size());if(candidate.sha256.empty()){error="Could not compute canonical ROM SHA-256 identity.";return false;}
 candidate.canonicalPath=romDirectory/(candidate.sha256+".nds");candidate.diagnostics=parsed.message;
 const auto e=inspectEncryption(candidate.bytes.data(),candidate.bytes.size());
 if(e.secureAreaPresent){if(e.secureAreaIdPlaintext)candidate.diagnostics+="Secure Area ID is plaintext; no KEY1 ID decryption is required. ";else if(e.secureAreaIdDestroyed)candidate.diagnostics+="Secure Area ID has the BIOS-processed marker. ";else if(e.secureAreaZeroFillBypass)candidate.diagnostics+=e.secureAreaBypassEntrySafe?"Secure Area uses the all-zero 0x800-byte homebrew BIOS-safe bypass and ARM9 entry is beyond that prefix. ":"Secure Area is zero-filled, but ARM9 entry overlaps the BIOS-destroyed 0x800-byte prefix. ";else if(e.key1MayBeRequired)candidate.diagnostics+="Secure Area ID is not plaintext; retail KEY1 may be required. No decryption/bypass performed; use a legally decrypted/normalized image. ";}
 if(e.key2TransportRelevant)candidate.diagnostics+="KEY2 is a per-session cartridge transfer stream; static ROM bytes cannot prove session negotiation. ";
 if(e.dsiModcryptAdvertised)candidate.diagnostics+=e.modcryptRangesValid?"DSi Modcrypt metadata is bounded; AES-CTR decryption is not implemented. ":"DSi Modcrypt metadata has invalid bounds; no decryption attempted. ";
 if(!writeCanonical(candidate.canonicalPath,candidate.bytes,error))return false;result=std::move(candidate);return true;
}
}
