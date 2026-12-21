// CMoDistModelElem -- graphics members reconstructed from Hex-Rays output, gate-verified.
// Unnamed fields are field_XXX (the offset); sizes come from the class descriptor.
#pragma once
#include "gfx_common.hpp"
#pragma pack(push, 1)
class XI_API CMoDistModelElem {
public:
    static bits32 __thiscall IsDistortedMode(void * self);  // 0x1003FCB0
    static int __thiscall GetVertexBase(void * self);  // 0x1003FCE0
    static int __thiscall GetDataEnd(void * self);  // 0x1003FCF0
    static bits32 __thiscall DrawBatches(void * self, uint32_t * arg2, int arg3);  // 0x10040220
    int DrawMesh(int arg1, int arg2, int arg3, int arg4);  // 0x10040670
    static char ** __cdecl GetRuntimeClass();  // 0x100431A0
    int Draw();  // 0x100431B0
    static uint64_t __thiscall Init(void * self);  // 0x10052F20
    BOOL IsKind4(int arg1);  // 0x10052F40
    int set_field_194(int arg1);  // 0x10052F50
    int * ScalarDeletingDtor(char arg1);  // 0x10052F60

    void **vftable;  // +0x0
    uint8_t _pad_4[0x2E];
    uint8_t alphaTestFlags;  // +0x32 bit 0 enables the alpha test (ref 96) in DrawMesh
    uint8_t _pad_33[0x1];
    uint8_t batchCount;  // +0x34 number of per-batch uint16 triangle counts that are drawn one batch at a time
    uint8_t hasTrailingBatch;  // +0x35 nonzero: draw the triangles left after the counted batches as one final batch
    uint16_t triangleCount;  // +0x36 total triangle count of the mesh drawn as a triangle list
    uint8_t _pad_38[0xCC];
    uint32_t pModel;  // +0x104 model object drawn by the zone map at this element's matrix
    uint8_t _pad_108[0x18];
    float textureOffsetU;  // +0x120 U translation put into the texture transform
    float textureOffsetV;  // +0x124 V translation put into the texture transform
    uint8_t _pad_128[0x53];
    uint8_t textureTransformFlags;  // +0x17B nonzero low two bits enable the texture offset transform
    uint8_t _pad_17C[0x1C];
};
#pragma pack(pop)
static_assert(sizeof(CMoDistModelElem) == 0x198, "CMoDistModelElem: sizeof");
static_assert(XI_OFFSETOF(CMoDistModelElem, alphaTestFlags) == 0x32, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, batchCount) == 0x34, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, hasTrailingBatch) == 0x35, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, triangleCount) == 0x36, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, pModel) == 0x104, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, textureOffsetU) == 0x120, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, textureOffsetV) == 0x124, "CMoDistModelElem: layout");
static_assert(XI_OFFSETOF(CMoDistModelElem, textureTransformFlags) == 0x17B, "CMoDistModelElem: layout");
