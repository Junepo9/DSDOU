#pragma once
#include "memory_bus.h"
#include "mmio.h"
#include "../interrupts/irq_controller.h"
#include "../interrupts/ipc_controller.h"
#include "../peripherals/timer_bank.h"
#include "../peripherals/dma_controller.h"
#include "../display/display_timing.h"
#include "../p7/p7_components.h"
#include <array>
#include <filesystem>
namespace dsdou::gpu { class GeometryEngine; }
namespace dsdou::memory {
class WindowRegion final:public Region{
public:
 using Translate=std::function<bool(uint32_t,unsigned,AccessKind,bool,uint32_t&)>;
 WindowRegion(uint32_t size,Translate);
 bool read(uint32_t,unsigned,AccessKind,uint32_t&)override;
 bool write(uint32_t,unsigned,AccessKind,uint32_t)override;
private:Translate translate_;
};
class DsMemoryMap{
public:
 DsMemoryMap();
 ~DsMemoryMap();
 bool ready()const{return ready_;}
 MemoryBus& arm9Bus(){return arm9_;}MemoryBus& arm7Bus(){return arm7_;}
 std::shared_ptr<RamRegion> mainRam()const{return mainRam_;}
 std::shared_ptr<RamRegion> itcm()const{return itcm_;}
 std::shared_ptr<RamRegion> dtcm()const{return dtcm_;}
 std::shared_ptr<RamRegion> arm7Wram()const{return arm7Wram_;}
 std::shared_ptr<RamRegion> wramBank(unsigned i)const{return i<2?wram_[i]:nullptr;}
 uint8_t wramCnt()const{return wramCnt_;}
 interrupts::IrqController& irqController(){return irq_;}
 interrupts::IpcController& ipc(){return *ipc_;}
 peripherals::TimerBank& arm9Timers(){return *arm9Timers_;}
 peripherals::TimerBank& arm7Timers(){return *arm7Timers_;}
 peripherals::DmaController& arm9Dma(){return *arm9Dma_;}
 peripherals::DmaController& arm7Dma(){return *arm7Dma_;}
 display::DisplayTiming& displayTiming(){return displayTiming_;}
 p7::Spu& spu(){return *spu_;}
 p7::Cartridge& cartridge(){return *cartridge_;}
 bool loadCartridgeImage(const uint8_t* image,std::size_t size,bool allowRawSecureRead=false);
 void setDsiMainRamCompatibility(bool enabled){dsiMainRamCompatibility_=enabled;}
 bool dsiMainRamCompatibility()const{return dsiMainRamCompatibility_;}
 void setArm9TcmRegions(uint32_t dtcmRegion,uint32_t itcmRegion);
 bool enableHomebrewStackCompatibility();
 bool homebrewStackCompatibilityEnabled()const{return bool(homebrewCompatStack_);}
 uint16_t soundBias()const{return soundBias_;}
 const std::string& cartridgeLoadError()const{return cartridgeLoadError_;}
 const std::array<uint8_t,8>& cardCommand()const{return cardCommand_;}
 uint32_t romCtrlStaging()const{return romCtrlStaging_;}
 uint8_t cardCommandWrittenMask()const{return cardCommandWrittenMask_;}
 bool cardCommandDispatched()const{return cardCommandDispatched_;}
 bool romCtrlStartPending()const{return romCtrlStartPending_;}
 const std::string& lastCardCommandError()const{return lastCardCommandError_;}
 void setSaveDirectory(std::filesystem::path path){saveDirectory_=std::move(path);}
 p7::BackupMemory& backup(){return *backup_;}
 gpu::GeometryEngine& geometryEngine(){return *geometryEngine_;}
 const gpu::GeometryEngine& geometryEngine()const{return *geometryEngine_;}
 uint16_t disp3dControl()const{return disp3dControl_;}
 uint16_t masterBrightness(bool engineB)const{return engineB?masterBrightB_:masterBrightA_;}
 uint32_t clearColor3d()const{return clearColor3d_;}
 uint16_t clearDepth3d()const{return clearDepth3d_;}
 bool readTextureImageByte(uint32_t offset,uint8_t& value)const;
 bool readTextureImageHalfword(uint32_t offset,uint16_t& value)const;
 bool readTexturePaletteHalfword(uint32_t offset,uint16_t& value)const;
 bool readBgExtendedPalette(bool engineB,unsigned slot,uint32_t offset,uint16_t& value)const;
 bool flushBackup(){return backup_&&backup_->flush();}
 void setInput(uint16_t keys,uint16_t extKeys,bool touchDown,uint16_t touchX,uint16_t touchY);
 const display::DisplayTiming& displayTiming()const{return displayTiming_;}
private:
 MemoryBus arm9_{AlignmentPolicy::Allow},arm7_{AlignmentPolicy::Allow};
 std::shared_ptr<RamRegion> mainRam_,itcm_,dtcm_,arm7Wram_,arm7Bios_,homebrewCompatStack_;
 std::shared_ptr<RamRegion> palette_,vramBgA_,vramBgB_,vramObjA_,vramObjB_,vramLcdc_,oam_,arm7Vram_;
 std::array<std::shared_ptr<RamRegion>,2>wram_;
 MmioRegistry arm9Mmio_{0x2000},arm7Mmio_{0x1000};
 std::shared_ptr<MmioRegion> arm9Io_,arm7Io_;
 uint8_t wramCnt_=0;uint16_t exmemCnt_=0,soundBias_=0x0200u;bool ready_=false,dsiMainRamCompatibility_=false;
 uint32_t dtcmRegionBase_=0x027C0000u,dtcmRegionSize_=0x4000u,itcmRegionSize_=0x8000u;
 display::DisplayTiming displayTiming_;
 uint32_t dispcntA_=0,dispcntB_=0;uint16_t masterBrightA_=0,masterBrightB_=0;uint16_t dispstatA_=0,dispstatB_=0,dispstat7_=0,mosaicA_=0,mosaicB_=0;
 std::array<uint16_t,4> bgcntA_{},bgcntB_{},bghofsA_{},bgvofsA_{},bghofsB_{},bgvofsB_;
 std::array<uint16_t,8> bgAffineParamsA_{},bgAffineParamsB_{};
 std::array<uint32_t,4> bgAffineRefsA_{},bgAffineRefsB_{};
 std::array<uint16_t,6> windowRegsA_{},windowRegsB_{};
 std::array<uint16_t,3> blendRegsA_{},blendRegsB_{};
 std::array<uint8_t,9> vramControl_{};
 std::array<uint16_t,2> keyCnt_{};
 uint16_t pressedKeys_=0,pressedExtKeys_=0,touchX_=0,touchY_=0x0FFF;
 bool touchDown_=false;
 uint16_t spiCnt_=0,tscResult_=0x0FFF;
 uint8_t spiData_=0,tscPosition_=0;
 bool tscSelected_=false;
 std::array<std::shared_ptr<RamRegion>,9> vramBanks_{};
 interrupts::IrqController irq_;
 std::unique_ptr<interrupts::IpcController> ipc_;
 std::unique_ptr<peripherals::TimerBank> arm9Timers_,arm7Timers_;
 std::unique_ptr<peripherals::DmaController> arm9Dma_,arm7Dma_;
 std::unique_ptr<p7::Spu> spu_;
 std::unique_ptr<gpu::GeometryEngine> geometryEngine_;
 uint16_t disp3dControl_=0,clearDepth3d_=0x7FFFu;
 uint32_t clearColor3d_=(31u<<16);
 std::unique_ptr<p7::Cartridge> cartridge_;
 std::unique_ptr<p7::BackupMemory> backup_;
 std::array<uint8_t,8> cardCommand_{};
 uint32_t romCtrlStaging_=0,cardDataLatch_=0;
 uint8_t cardCommandWrittenMask_=0;
 bool cardCommandDispatched_=false,romCtrlStartPending_=false,romCtrlPartialCommandAllowed_=false;
 std::string lastCardCommandError_;
 uint8_t cardDataReadMask_=0;
 bool cardDataLatchValid_=false;
 uint16_t auxSpiCnt_=0;
 uint8_t auxSpiData_=0;
 std::filesystem::path saveDirectory_{"files/dsdou/saves"};
 std::string cartridgeLoadError_;
 void configureWram(uint8_t);
 bool writeVramControl(unsigned,uint8_t);
 bool routeVram(uint32_t,unsigned,AccessKind,bool,uint32_t&,bool arm7=false);
 void updateKeypadIrq(interrupts::CpuId);
 uint8_t transferTouch(uint8_t);
 bool mapCommon(MemoryBus&,bool);
};
}
