#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include "app/src/main/cpp/core/emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "app/src/main/cpp/core/smoke_test.h"
#include "app/src/main/cpp/core/rom/rom_image.h"
#include <zlib.h>
#include <array>
#include <string>

using dsdou::Emulator;

namespace rom_test {
void le16(std::vector<uint8_t>& b,uint16_t v){b.push_back(uint8_t(v));b.push_back(uint8_t(v>>8));}
void le32(std::vector<uint8_t>& b,uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));}
std::vector<uint8_t> deflateBytes(const std::vector<uint8_t>& input,int windowBits){
 z_stream s{};REQUIRE(deflateInit2(&s,Z_BEST_COMPRESSION,Z_DEFLATED,windowBits,8,Z_DEFAULT_STRATEGY)==Z_OK);
 std::vector<uint8_t> out(compressBound(uLong(input.size()))+128);
 s.next_in=const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input.data()));s.avail_in=uInt(input.size());
 s.next_out=reinterpret_cast<Bytef*>(out.data());s.avail_out=uInt(out.size());
 const int rc=::deflate(&s,Z_FINISH);REQUIRE(rc==Z_STREAM_END);out.resize(s.total_out);deflateEnd(&s);return out;
}
std::vector<uint8_t> gzip(const std::vector<uint8_t>& input){return deflateBytes(input,MAX_WBITS+16);}
std::vector<uint8_t> zip(const std::vector<uint8_t>& input){
 const std::string name="payload.nds";const auto compressed=deflateBytes(input,-MAX_WBITS);
 const uint32_t crc=uint32_t(::crc32(0,reinterpret_cast<const Bytef*>(input.data()),uInt(input.size())));
 std::vector<uint8_t> b;
 le32(b,0x04034B50);le16(b,20);le16(b,0);le16(b,8);le16(b,0);le16(b,0);
 le32(b,crc);le32(b,uint32_t(compressed.size()));le32(b,uint32_t(input.size()));
 le16(b,uint16_t(name.size()));le16(b,0);b.insert(b.end(),name.begin(),name.end());
 b.insert(b.end(),compressed.begin(),compressed.end());
 const uint32_t centralOffset=uint32_t(b.size());
 le32(b,0x02014B50);le16(b,20);le16(b,20);le16(b,0);le16(b,8);le16(b,0);le16(b,0);
 le32(b,crc);le32(b,uint32_t(compressed.size()));le32(b,uint32_t(input.size()));
 le16(b,uint16_t(name.size()));le16(b,0);le16(b,0);le16(b,0);le16(b,0);le32(b,0);le32(b,0);
 b.insert(b.end(),name.begin(),name.end());
 const uint32_t centralSize=uint32_t(b.size())-centralOffset;
 le32(b,0x06054B50);le16(b,0);le16(b,0);le16(b,1);le16(b,1);le32(b,centralSize);le32(b,centralOffset);le16(b,0);
 return b;
}
void write(const std::filesystem::path& path,const std::vector<uint8_t>& bytes){
 std::filesystem::create_directories(path.parent_path());std::ofstream out(path,std::ios::binary|std::ios::trunc);
 REQUIRE(out.good());out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));REQUIRE(out.good());
}
uint64_t legacyFnv(const std::vector<uint8_t>& image){uint64_t h=1469598103934665603ull;for(uint8_t b:image){h^=b;h*=1099511628211ull;}return h;}
std::string legacyName(const std::vector<uint8_t>& image){std::ostringstream s;s<<std::hex<<std::setw(16)<<std::setfill('0')<<legacyFnv(image)<<".sav";return s.str();}
}


TEST_CASE("P10 pause freezes frame progression and resume continues the loaded machine","[p10][lifecycle]"){
 Emulator emulator;
 REQUIRE(emulator.init());
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.isRunning());
 REQUIRE(emulator.runFrame()==1u);
 REQUIRE(emulator.pause());
 REQUIRE_FALSE(emulator.isRunning());
 REQUIRE(emulator.runFrame()==0u);
 REQUIRE(emulator.resume());
 REQUIRE(emulator.isRunning());
 REQUIRE(emulator.runFrame()==2u);
 emulator.stop();
}

TEST_CASE("P10 valid synthetic homebrew image starts through the file-based ROM path","[p10][rom][loader]"){
 const auto root=std::filesystem::temp_directory_path()/"dsdou-p10-valid-file-start";
 std::filesystem::remove_all(root);
 std::filesystem::create_directories(root);
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 const auto romPath=root/"synthetic-homebrew.nds";
 {std::ofstream out(romPath,std::ios::binary|std::ios::trunc);REQUIRE(out.good());out.write(reinterpret_cast<const char*>(image.data()),std::streamsize(image.size()));REQUIRE(out.good());}
 Emulator emulator;
 REQUIRE(emulator.init());
 emulator.setSaveDirectory((root/"saves").string());
 REQUIRE(emulator.start(romPath.string()));
 REQUIRE(emulator.lastError().empty());
 REQUIRE(emulator.runFrame()==1u);
 emulator.stop();
 emulator.shutdown();
 std::filesystem::remove_all(root);
}

TEST_CASE("P10 failed replacement leaves the emulator stopped and reports a useful error","[p10][lifecycle][errors]"){
 Emulator emulator;
 REQUIRE(emulator.init());
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 const auto invalidPath=std::filesystem::temp_directory_path()/"dsdou-p10-invalid.nds";
 {std::ofstream out(invalidPath,std::ios::binary|std::ios::trunc);REQUIRE(out.good());out.write("DSDO",4);REQUIRE(out.good());}
 REQUIRE_FALSE(emulator.start(invalidPath.string()));
 REQUIRE_FALSE(emulator.isRunning());
 REQUIRE_FALSE(emulator.lastError().empty());
 REQUIRE(emulator.lastError().find("header")!=std::string::npos);
 REQUIRE_FALSE(emulator.resume());
 std::filesystem::remove(invalidPath);
}

TEST_CASE("P10 stop flushes and cannot be resumed","[p10][lifecycle]"){
 Emulator emulator;
 REQUIRE(emulator.init());
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 emulator.stop();
 REQUIRE_FALSE(emulator.isRunning());
 REQUIRE_FALSE(emulator.resume());
}


TEST_CASE("P10 native JNI smoke covers pause and resume lifecycle","[p10][jni][smoke]"){
 REQUIRE(dsdou::runP10LifecycleSmoke());
}

TEST_CASE("P10 emulator pause flushes ROM-hash keyed SRAM save into configured private directory","[p10][backup][path]"){
 const auto root=std::filesystem::temp_directory_path()/"dsdou-p10-save-path";
 std::filesystem::remove_all(root);
 const auto saveDirectory=root/"files/dsdou/saves";
 auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 std::copy_n("SRAM_V",6,image.begin()+0x300);
 Emulator emulator;
 REQUIRE(emulator.init());
 emulator.setSaveDirectory(saveDirectory.string());
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.pause());
 const auto identity=dsdou::rom::sha256Hex(image.data(),image.size());
 const auto save=saveDirectory/(identity+".sav");
 REQUIRE(std::filesystem::exists(save));
 REQUIRE(std::filesystem::file_size(save)==32768u);
 auto metadata=save;metadata+=".meta";
 REQUIRE(std::filesystem::exists(metadata));
 REQUIRE(emulator.resume());
 emulator.stop();
 emulator.shutdown();
 std::filesystem::remove_all(root);
}


TEST_CASE("P10 pause exposes an unwritable backup directory as a save error","[p10][backup][errors]"){
 const auto blocker=std::filesystem::temp_directory_path()/"dsdou-p10-save-path-blocker";
 std::filesystem::remove_all(blocker);
 {std::ofstream out(blocker,std::ios::binary|std::ios::trunc);REQUIRE(out.good());out<<"not a directory";}
 Emulator emulator;
 REQUIRE(emulator.init());
 emulator.setSaveDirectory((blocker/"saves").string());
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.pause());
 REQUIRE_FALSE(emulator.isRunning());
 REQUIRE(emulator.lastError().find("save could not be flushed")!=std::string::npos);
 emulator.shutdown();
 std::filesystem::remove(blocker);
}


TEST_CASE("ROM SHA-256 identity matches the standard abc vector","[rom][identity]"){
 const uint8_t abc[]={'a','b','c'};
 REQUIRE(dsdou::rom::sha256Hex(abc,sizeof(abc))=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
TEST_CASE("Native ROM import canonicalizes raw ZIP and GZIP inputs to one SHA-256 identity","[rom][archive][identity]"){
 const auto root=std::filesystem::temp_directory_path()/"dsdou-rom-canonical-identity";
 std::filesystem::remove_all(root);std::filesystem::create_directories(root);
 const auto raw=dsdou::testdata::makeSyntheticHomebrewImage();
 const auto rawPath=root/"raw.nds",zipPath=root/"renamed-zip.nds",gzipPath=root/"renamed-gzip.nds";
 rom_test::write(rawPath,raw);rom_test::write(zipPath,rom_test::zip(raw));rom_test::write(gzipPath,rom_test::gzip(raw));
 dsdou::rom::RomImage rawResult,zipResult,gzipResult;std::string error;
 REQUIRE(dsdou::rom::loadRomFile(rawPath,root/"files/dsdou/roms",rawResult,error));
 REQUIRE(dsdou::rom::loadRomFile(zipPath,root/"files/dsdou/roms",zipResult,error));
 REQUIRE(dsdou::rom::loadRomFile(gzipPath,root/"files/dsdou/roms",gzipResult,error));
 REQUIRE(rawResult.bytes==raw);REQUIRE(zipResult.bytes==raw);REQUIRE(gzipResult.bytes==raw);
 REQUIRE(rawResult.sha256==zipResult.sha256);REQUIRE(zipResult.sha256==gzipResult.sha256);
 REQUIRE(rawResult.sha256==dsdou::rom::sha256Hex(raw.data(),raw.size()));
 REQUIRE(rawResult.canonicalPath.filename()==rawResult.sha256+".nds");
 REQUIRE(std::filesystem::exists(rawResult.canonicalPath));
 std::filesystem::remove_all(root);
}
TEST_CASE("Native Emulator file path starts ZIP and GZIP renamed with nds suffix","[rom][archive][runtime]"){
 const auto root=std::filesystem::temp_directory_path()/"dsdou-rom-native-archive-start";
 std::filesystem::remove_all(root);std::filesystem::create_directories(root);
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 const auto zipPath=root/"compressed.nds",gzipPath=root/"compressed-again.nds";
 rom_test::write(zipPath,rom_test::zip(image));rom_test::write(gzipPath,rom_test::gzip(image));
 for(const auto& path:{zipPath,gzipPath}){
  Emulator emulator;REQUIRE(emulator.init());emulator.setSaveDirectory((root/"saves").string());
  REQUIRE(emulator.start(path.string()));REQUIRE(emulator.runFrame()==1u);
  REQUIRE(emulator.debugArm9Instructions()>0);REQUIRE(emulator.debugArm7Instructions()>0);
  emulator.stop();emulator.shutdown();
 }
 const auto hash=dsdou::rom::sha256Hex(image.data(),image.size());
 REQUIRE(std::filesystem::exists(root/"roms"/(hash+".nds")));
 std::filesystem::remove_all(root);
}
TEST_CASE("ROM diagnostics distinguish plaintext Secure Area ID from unknown and DSi Modcrypt metadata","[rom][encryption]"){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 std::copy_n("encryObj",8,image.begin()+0x4000);
 auto plain=dsdou::rom::inspectEncryption(image.data(),image.size());
 REQUIRE(plain.secureAreaPresent);REQUIRE(plain.secureAreaIdPlaintext);REQUIRE_FALSE(plain.key1MayBeRequired);
 image[0x4000]^=0x55;
 auto unknown=dsdou::rom::inspectEncryption(image.data(),image.size());
 REQUIRE(unknown.secureAreaPresent);REQUIRE(unknown.key1MayBeRequired);REQUIRE(unknown.key2TransportRelevant);
 image[0x12]=2;image[0x1C]=0x02;
 image[0x220]=0x00;image[0x221]=0x60;image[0x222]=0;image[0x223]=0;
 image[0x224]=0x00;image[0x225]=0x10;image[0x226]=0;image[0x227]=0;
 auto dsi=dsdou::rom::inspectEncryption(image.data(),image.size());
 REQUIRE(dsi.dsiUnitCode);REQUIRE(dsi.dsiModcryptAdvertised);REQUIRE(dsi.modcryptRangesValid);
 REQUIRE(dsi.key2TransportRelevant);
}
TEST_CASE("P10 legacy FNV save is migrated to canonical SHA-256 filename","[rom][identity][backup]"){
 const auto root=std::filesystem::temp_directory_path()/"dsdou-rom-fnv-migration";
 std::filesystem::remove_all(root);const auto saveDir=root/"saves";
 auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();std::copy_n("SRAM_V",6,image.begin()+0x300);
 const auto legacy=saveDir/rom_test::legacyName(image);
 std::filesystem::create_directories(saveDir);
 {std::ofstream out(legacy,std::ios::binary);std::vector<uint8_t> data(32768,0xA5);out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));}
 {std::ofstream meta(legacy.string()+".meta");meta<<"1 32768\n";}
 Emulator emulator;REQUIRE(emulator.init());emulator.setSaveDirectory(saveDir.string());
 REQUIRE(emulator.startImage(image.data(),image.size()));REQUIRE(emulator.pause());
 const auto canonical=saveDir/(dsdou::rom::sha256Hex(image.data(),image.size())+".sav");
 REQUIRE(std::filesystem::exists(canonical));REQUIRE(std::filesystem::exists(legacy));
 {std::ifstream in(canonical,std::ios::binary);char first=0;in.read(&first,1);REQUIRE(uint8_t(first)==0xA5);}
 emulator.shutdown();std::filesystem::remove_all(root);
}


TEST_CASE("P11 diagnostics snapshot reports deterministic guest and framebuffer state","[p11][diagnostics]"){
 Emulator emulator;
 REQUIRE(emulator.init());
 const auto image=dsdou::testdata::makeSyntheticP5HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()==1u);
 const auto snapshot=emulator.debugDiagnostics();
 REQUIRE(snapshot.find("scheduler_ticks=")!=std::string::npos);
 REQUIRE(snapshot.find("top_nonblack=")!=std::string::npos);
 REQUIRE(snapshot.find("bottom_nonblack=")!=std::string::npos);
 REQUIRE(snapshot.find("ARM9 pc=0x")!=std::string::npos);
 REQUIRE(snapshot.find("ARM7 pc=0x")!=std::string::npos);
 REQUIRE(snapshot.find("DISPCNT_A=0x")!=std::string::npos);
 REQUIRE(snapshot.find("ARM9_ENTRY=0x")!=std::string::npos);
 REQUIRE(snapshot.find("ROM_SHA256="+dsdou::rom::sha256Hex(image.data(),image.size()))!=std::string::npos);
 REQUIRE(snapshot.find("LAST_FAULT=")!=std::string::npos);
 emulator.stop();
}
