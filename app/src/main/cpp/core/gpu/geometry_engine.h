#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <vector>

namespace dsdou::memory { class DsMemoryMap; }

namespace dsdou::gpu {
class GeometryEngine {
public:
 GeometryEngine();
 bool writeFifo(uint32_t word);
 bool writePort(uint8_t command,uint32_t parameter);
 uint32_t readStatus()const;
 bool unsupportedCommandSeen()const{return unsupported_;}
 bool unsupportedTextureSeen()const{return unsupportedTextureSeen_;}
 bool unsupportedFeatureSeen()const{return unsupportedFeatureSeen_;}
 void render(const memory::DsMemoryMap& map,std::vector<uint32_t>& pixels,
             uint32_t clearColor,uint16_t clearDepth,uint16_t displayControl)const;
 void reset();
private:
 using Matrix=std::array<float,16>;
 struct Vertex {float x=0,y=0,z=0,w=1,s=0,t=0;uint32_t color=0xFFFFFFFFu;};
 struct Triangle {Vertex a,b,c;uint32_t attributes=0;uint32_t textureParam=0,paletteBase=0;};
 static Matrix identity();
 static int parameterCount(uint8_t command);
 static uint32_t color555(uint16_t value,uint8_t alpha=255);
 Matrix* currentMatrix();
 const Matrix& positionMatrix()const;
 const Matrix& projectionMatrix()const;
 void pumpCommands();
 bool dispatch(uint8_t command,const std::vector<uint32_t>& parameters);
 void addVertex(int16_t x,int16_t y,int16_t z);
 void emitTriangle(const Vertex&,const Vertex&,const Vertex&);
 void assemblePrimitive();
 static Matrix multiply(const Matrix&,const Matrix&);
 static float fixed20_12(uint32_t value);
 Matrix projection_{},position_{},vector_{},texture_{};
 std::vector<Matrix> projectionStack_,positionStack_,vectorStack_,textureStack_;
 uint8_t matrixMode_=0,primitiveMode_=0;
 uint32_t currentColor_=0xFFFFFFFFu,polygonAttributes_=(31u<<16)|(1u<<6)|(1u<<7);
 uint32_t textureParam_=0,paletteBase_=0,viewport_=0xBFFF0000u;
 float texS_=0,texT_=0;
 bool insidePrimitive_=false,unsupported_=false,stackError_=false;
 mutable bool unsupportedTextureSeen_=false,unsupportedFeatureSeen_=false;
 std::vector<Vertex> primitiveVertices_;
 std::vector<Triangle> triangles_,completedTriangles_;
 bool swapReady_=false;
 std::deque<uint8_t> queuedCommands_;
 uint8_t pendingCommand_=0,portPendingCommand_=0;
 unsigned pendingCount_=0,portPendingCount_=0;
 std::vector<uint32_t> pendingParameters_,portParameters_;
};
}
