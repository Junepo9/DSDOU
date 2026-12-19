#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include "app/src/main/cpp/core/emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "app/src/main/cpp/core/smoke_test.h"

using dsdou::Emulator;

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
 uint64_t hash=1469598103934665603ull;
 for(uint8_t byte:image){hash^=byte;hash*=1099511628211ull;}
 std::ostringstream filename;
 filename<<std::hex<<std::setw(16)<<std::setfill('0')<<hash<<".sav";
 const auto save=saveDirectory/filename.str();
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

