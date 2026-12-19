#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include "app/src/main/cpp/core/emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"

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
