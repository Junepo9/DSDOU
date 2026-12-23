#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dsdou::p7 {
namespace detail {
inline uint16_t u16(const std::vector<uint8_t>&b,size_t p){return uint16_t(b[p])|uint16_t(b[p+1])<<8;}
inline uint32_t u32(const std::vector<uint8_t>&b,size_t p){return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);}
inline bool range(size_t off,size_t len,size_t n){return off<=n&&len<=n-off;}
}

class Cartridge {
public:
 bool load(const std::vector<uint8_t>& image,bool allowRawSecureRead=false){
  if(image.size()<0x200)return fail("cartridge image is shorter than its header");
  rom_=image;cursor_=0;remaining_=0;romctrl_=0;commandReady_=false;allowRawSecureRead_=allowRawSecureRead;error_.clear();return true;
 }
 bool writeRomCtrl(uint32_t value){
  romctrl_=value;
  const unsigned sizeCode=(value>>24)&7u;
  remaining_=sizeCode==0?0u:(sizeCode==7?4u:(0x100u<<sizeCode));
  if(value&(1u<<31)){cursor_=0; commandReady_=true;}
  return true;
 }
 bool writeCommand(const std::array<uint8_t,8>& cmd){
  error_.clear();
  if(rom_.empty())return fail("no cartridge image loaded");
  if(!(romctrl_&(1u<<31))&&!commandReady_)return fail("ROMCTRL start bit is not set");
  commandReady_=false;
  if(cmd[0]==0){cursor_=0; if(remaining_==0)remaining_=0x200; return true;}
  if(cmd[0]==0x20){
   if(!allowRawSecureRead_)return fail("encrypted retail KEY1 Secure Area reads are unsupported");
   const uint32_t block=(uint32_t(cmd[0]&0x0Fu)<<12)|(uint32_t(cmd[1])<<4)|(uint32_t(cmd[2])>>4);
   cursor_=std::size_t(block)<<12;
   if(remaining_==0)remaining_=0x1000u;
   return true;
  }
  if(cmd[0]==0xB7){
   const uint32_t address=(uint32_t(cmd[1])<<24)|(uint32_t(cmd[2])<<16)|(uint32_t(cmd[3])<<8)|cmd[4];
   if(address<0x8000)return fail("encrypted retail Secure Area/Key1 access is unsupported");
   cursor_=address;if(remaining_==0)remaining_=0x200;return true;
  }
  return fail("unsupported cartridge command (KEY1/KEY2 and retail encryption are not implemented)");
 }
 bool peekRom32(std::size_t address,uint32_t& value)const{
  if(address>rom_.size()||4u>rom_.size()-address)return false;
  value=uint32_t(rom_[address])|(uint32_t(rom_[address+1])<<8)|(uint32_t(rom_[address+2])<<16)|(uint32_t(rom_[address+3])<<24);
  return true;
 }
 bool readData32(uint32_t& value){
  if(remaining_<4)return fail("cartridge data read exceeds the active transfer length");
  value=0xFFFFFFFFu;
  for(unsigned byte=0;byte<4;++byte){
   if(cursor_+byte<rom_.size()){
    const uint32_t mask=0xFFu<<(byte*8);
    value=(value&~mask)|(uint32_t(rom_[cursor_+byte])<<(byte*8));
   }
  }
  cursor_+=4;remaining_-=4;return true;
 }
 bool seekRom(uint32_t address){if(uint64_t(address)>=rom_.size())return fail("cartridge address is out of range");cursor_=address;return true;}
 uint32_t romCtrl()const{return romctrl_;}
 const std::string& error()const{return error_;}
private:
 std::vector<uint8_t> rom_;size_t cursor_=0,remaining_=0;uint32_t romctrl_=0;bool commandReady_=false,allowRawSecureRead_=false;std::string error_;
 bool fail(const char*m){error_=m;return false;}
};

struct OverlayImage {uint32_t id=0,ramAddress=0,ramSize=0,bssSize=0;std::vector<uint8_t> bytes;};
class NitroRom {
public:
 bool open(std::vector<uint8_t> image){
  files_.clear();overlays_.clear();arm7Overlays_.clear();directoryChildren_.clear();directoryFiles_.clear();image_=std::move(image);
  if(image_.size()<0x200)return false;
  const uint32_t fo=detail::u32(image_,0x40),fs=detail::u32(image_,0x44);
  const uint32_t ao=detail::u32(image_,0x48),as=detail::u32(image_,0x4C);
  const uint32_t oo=detail::u32(image_,0x50),os=detail::u32(image_,0x54);
  const uint32_t a7o=detail::u32(image_,0x58),a7s=detail::u32(image_,0x5C);
  if(!detail::range(fo,fs,image_.size())||!detail::range(ao,as,image_.size())||as%8||fs<8)return false;
  if((os&&(!detail::range(oo,os,image_.size())||os%32))||(a7s&&(!detail::range(a7o,a7s,image_.size())||a7s%32)))return false;
  const uint32_t dirs=detail::u16(image_,fo+6);
  if(dirs==0||dirs>4096||!detail::range(fo,uint64_t(dirs)*8,fo+fs))return false;
  const size_t fatCount=as/8;
  for(uint32_t i=0;i<dirs;++i){
   const size_t p=fo+size_t(i)*8;
   const uint32_t sub=detail::u32(image_,p);const uint16_t first=detail::u16(image_,p+4);
   if(sub>=fs)return false;
   size_t q=fo+sub;uint32_t fileId=first;size_t guard=0;
   while(q<fo+fs&&guard++<fs){
    const uint8_t type=image_[q++];if(type==0)break;
    const unsigned n=type&0x7Fu;if(n==0||!detail::range(q,n,fo+fs))return false;
    std::string name(reinterpret_cast<const char*>(image_.data()+q),n);q+=n;
    if(name.find_first_of("\\/?:\"<>*|")!=std::string::npos)return false;
    if(type&0x80u){
     if(!detail::range(q,2,fo+fs))return false;
     const uint16_t child=detail::u16(image_,q);q+=2;
     if(child<0xF000||child>=0xF000+dirs)return false;
     directoryChildren_[uint16_t(0xF000+i)].push_back({name,child});
    }else{
     if(fileId>=fatCount)return false;
     directoryFiles_[uint16_t(0xF000+i)].push_back({name,fileId++});
    }
   }
   if(q>fo+fs)return false;
  }
  std::map<uint16_t,std::string> paths;
  if(!walk(0xF000,"",paths,0))return false;
  for(const auto&entry:paths)files_[entry.second]=entry.first;
  auto parseOverlays=[&](uint32_t table,uint32_t tableSize,std::map<uint32_t,OverlayImage>& destination){
   for(uint32_t p=table;p<table+tableSize;p+=32){
    const uint32_t id=detail::u32(image_,p),ram=detail::u32(image_,p+4),size=detail::u32(image_,p+8),bss=detail::u32(image_,p+12),fid=detail::u32(image_,p+24);
    if(fid>=fatCount||size==0||uint64_t(ram)+size>0x100000000ull)return false;
    const size_t fp=ao+size_t(fid)*8;const uint32_t start=detail::u32(image_,fp),end=detail::u32(image_,fp+4);
    if(start<0x8000||end<start||!detail::range(start,end-start,image_.size())||end-start>size||bss>size||uint64_t(end-start)+bss!=size)return false;
    if(destination.count(id))return false;
    destination[id]={id,ram,size,bss,std::vector<uint8_t>(image_.begin()+start,image_.begin()+end)};
   }
   return true;
  };
  if(!parseOverlays(oo,os,overlays_)||!parseOverlays(a7o,a7s,arm7Overlays_))return false;
  return true;
 }
 std::optional<std::vector<uint8_t>> readFile(const std::string& path)const{
  auto it=files_.find(normalize(path));if(it==files_.end())return std::nullopt;
  const size_t fo=detail::u32(image_,0x48),id=it->second;
  const size_t p=fo+id*8;if(!detail::range(p,8,image_.size()))return std::nullopt;
  const uint32_t start=detail::u32(image_,p),end=detail::u32(image_,p+4);
  if(start<0x8000||end<start||!detail::range(start,end-start,image_.size()))return std::nullopt;
  return std::vector<uint8_t>(image_.begin()+start,image_.begin()+end);
 }
 std::optional<OverlayImage> loadOverlay(uint32_t id)const{auto it=overlays_.find(id);return it==overlays_.end()?std::nullopt:std::optional<OverlayImage>(it->second);}
 std::optional<OverlayImage> loadArm7Overlay(uint32_t id)const{auto it=arm7Overlays_.find(id);return it==arm7Overlays_.end()?std::nullopt:std::optional<OverlayImage>(it->second);}
private:
 std::vector<uint8_t> image_;
 std::map<uint16_t,std::vector<std::pair<std::string,uint16_t>>> directoryChildren_;
 std::map<uint16_t,std::vector<std::pair<std::string,uint32_t>>> directoryFiles_;
 std::map<std::string,uint32_t> files_;std::map<uint32_t,OverlayImage> overlays_,arm7Overlays_;
 static std::string normalize(std::string p){if(p.empty()||p[0]!='/')p="/"+p;while(p.size()>1&&p.back()=='/')p.pop_back();return p;}
 bool walk(uint16_t id,const std::string& prefix,std::map<uint16_t,std::string>& out,unsigned depth){
  if(depth>32)return false;
  for(const auto&f:directoryFiles_[id])out[uint16_t(f.second)]=prefix+"/"+f.first;
  for(const auto&d:directoryChildren_[id])if(!walk(d.second,prefix+"/"+d.first,out,depth+1))return false;
  return true;
 }
};

enum class BackupType:uint8_t{Eeprom,Sram,Flash};
struct BackupProfile{BackupType type=BackupType::Eeprom;size_t size=8192;bool markerMatched=false;};
inline BackupProfile detectBackupProfile(const uint8_t*image,size_t size){
 auto has=[&](const char*marker){const size_t n=std::char_traits<char>::length(marker);if(!image||size<n)return false;for(size_t p=0;p+n<=size;p+=4)if(std::equal(image+p,image+p+n,marker))return true;return false;};
 if(has("FLASH1M_V"))return {BackupType::Flash,131072,true};
 if(has("FLASH2M_V"))return {BackupType::Flash,262144,true};
 if(has("FLASH512_V")||has("FLASH_V"))return {BackupType::Flash,65536,true};
 if(has("SRAM_V"))return {BackupType::Sram,32768,true};
 if(has("EEPROM_512_V"))return {BackupType::Eeprom,512,true};
 if(has("EEPROM_8K_V")||has("EEPROM_V"))return {BackupType::Eeprom,8192,true};
 return {};
}
class BackupMemory {
public:
 BackupMemory(BackupType type,size_t size,std::filesystem::path path):type_(type),data_(size,0xFF),path_(std::move(path)){switch(type_){
   case BackupType::Eeprom: valid_=size==512||size==8192||size==65536||size==131072;break;
   case BackupType::Sram: valid_=size==32768||size==65536;break;
   case BackupType::Flash: valid_=size==65536||size==131072||size==262144||size==524288||size==1048576||size==8388608;break;
  }}
 bool valid()const{return valid_;}
 BackupType type()const{return type_;}
 size_t size()const{return data_.size();}
 uint8_t status()const{return uint8_t((wel_?2u:0u)|statusRegister_|(pinWriteProtected_?0x0Cu:0u));}
 void setWriteProtected(bool v){pinWriteProtected_=v;}
 uint8_t read(size_t a)const{return valid_&&a<data_.size()?data_[a]:0xFF;}
 uint8_t transfer(uint8_t v){
  if(!valid_)return 0xFF;
  if(!active_){command_=v;active_=true;pos_=0;address_=0;pending_.clear();if(v==0x06)wel_=true;else if(v==0x04)wel_=false;return 0xFF;}
  if(command_==0x05)return status();
  if(command_==0x01){if(pos_++==0&&wel_&&!pinWriteProtected_)statusRegister_=uint8_t(v&0x0Cu);return 0xFF;}
  if(command_==0x03||command_==0x02){
   if(pos_<2){address_=(address_<<8)|v;++pos_;return 0xFF;}
   const size_t a=(address_+pos_-2)%data_.size();
   if(command_==0x03){++pos_;return data_[a];}
   pending_.push_back({a,v});++pos_;return 0xFF;
  }
  return 0xFF;
 }
 bool commitTransaction(){
  if(!active_)return false;
  if(command_==0x02&&wel_&&!pinWriteProtected_&&(statusRegister_&0x0Cu)==0)for(auto p:pending_)data_[p.first]=p.second;
  if(command_==0x02||command_==0x01)wel_=false;
  active_=false;pending_.clear();return true;
 }
 bool flush(){
  if(!valid_)return false;
  std::error_code ec;std::filesystem::create_directories(path_.parent_path(),ec);if(ec)return false;
  auto tmp=path_;tmp+=".tmp";
  {std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return false;out.write(reinterpret_cast<const char*>(data_.data()),std::streamsize(data_.size()));out.flush();if(!out)return false;}
  std::filesystem::rename(tmp,path_,ec);if(ec){std::filesystem::remove(path_,ec);ec.clear();std::filesystem::rename(tmp,path_,ec);}
  return !ec;
 }
 bool load(){
  if(!valid_)return false;std::ifstream in(path_,std::ios::binary|std::ios::ate);if(!in)return false;
  if(in.tellg()!=std::streamoff(data_.size()))return false;in.seekg(0);
  return bool(in.read(reinterpret_cast<char*>(data_.data()),std::streamsize(data_.size())));
 }
private:
 BackupType type_;std::vector<uint8_t> data_;std::filesystem::path path_;bool valid_=false,wel_=false,pinWriteProtected_=false,active_=false;uint8_t statusRegister_=0;
 uint8_t command_=0;size_t pos_=0,address_=0;std::vector<std::pair<size_t,uint8_t>> pending_;
};

class Spu {
public:
 using Reader=std::function<bool(uint32_t,uint8_t&)>;
 explicit Spu(Reader r):reader_(std::move(r)){}
 bool writeRegister(uint32_t address,unsigned width,uint32_t value){
  if(address==0x04000500&&width==2){master_=uint16_t(value&0xBFFFu);return true;}
  if(address<0x04000400||address>=0x04000500)return false;
  const unsigned ch=(address-0x04000400)/16,off=(address-0x04000400)%16;
  if(ch>=16)return false;auto&c=channels_[ch];
  if(off==0&&width==4){const bool start=(value>>31)!=0;c.control=value;if(start&&!c.active){c.active=true;c.position=0;c.phase=0;}if(!start)c.active=false;return true;}
  if(off==4&&width==4){c.source=value&0x07FFFFFCu;return true;}
  if(off==8&&width==2){c.timer=uint16_t(value);return true;}
  if(off==10&&width==2){c.loop=uint16_t(value);return true;}
  if(off==12&&width==4){c.length=value&0x3FFFFFu;return true;}
  return false;
 }
 void advanceSchedulerTicks(uint64_t ticks){
  tickRemainder_+=ticks;
  while(tickRemainder_>=2048){tickRemainder_-=2048;mixOne();}
 }
 std::vector<int16_t> takeStereoSamples(){auto out=std::move(output_);output_.clear();return out;}
 bool channelActive(unsigned i)const{return i<16&&channels_[i].active;}
 bool unimplemented()const{return unimplemented_;}
private:
 struct Channel{uint32_t control=0,source=0,length=0;uint16_t timer=0,loop=0;uint64_t position=0,phase=0;bool active=false;};
 Reader reader_;std::array<Channel,16> channels_{};uint16_t master_=0;uint64_t tickRemainder_=0;std::vector<int16_t> output_;bool unimplemented_=false;
 void mixOne(){
  int32_t left=0,right=0;
  if(master_&(1u<<15))for(auto&c:channels_)if(c.active){
   const unsigned format=(c.control>>29)&3u,repeat=(c.control>>27)&3u;
   const size_t maxSamples=size_t(c.loop+c.length)*(format==0?4u:format==1?2u:0u);
   if(maxSamples==0||format>1){if(format>1)unimplemented_=true;c.active=false;continue;}
   uint8_t lo=0,hi=0;int32_t sample=0;
   const uint32_t address=c.source+uint32_t(c.position*(format==0?1u:2u));
   if(!reader_||!reader_(address,lo)){c.active=false;continue;}
   if(format==0)sample=int32_t(static_cast<int8_t>(lo))*256;
   else{if(!reader_(address+1,hi)){c.active=false;continue;}sample=int16_t(uint16_t(lo)|(uint16_t(hi)<<8));}
   const int volume=int(c.control&0x7Fu),pan=int((c.control>>16)&0x7Fu),div=int((c.control>>8)&3u);
   sample=sample*volume/127/(div==3?16:(1<<div));
   left+=sample*(127-pan)/127;right+=sample*pan/127;
   const uint32_t timerDiv=0x10000u-uint32_t(c.timer);
   const uint32_t sampleRate=timerDiv?16756991u/timerDiv:0u;
   c.phase+=sampleRate;
   const uint64_t advance=c.phase/32768u;
   c.phase%=32768u;
   c.position+=advance;
   if(c.position>=maxSamples){if(repeat==1){const size_t loop=size_t(c.loop)*(format==0?4u:2u);c.position=std::min(loop,maxSamples-1);}else c.active=false;}
  }
  const int master=int(master_&0x7Fu);
  output_.push_back(int16_t(std::clamp(left*master/127,-32768,32767)));
  output_.push_back(int16_t(std::clamp(right*master/127,-32768,32767)));
 }
};
} // namespace dsdou::p7
