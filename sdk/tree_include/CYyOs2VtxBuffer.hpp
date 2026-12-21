// CYyOs2VtxBuffer -- graphics members reconstructed from Hex-Rays output, gate-verified.
// Unnamed fields are field_XXX (the offset); sizes come from the class descriptor.
#pragma once
#include "gfx_common.hpp"
#pragma pack(push, 1)
class XI_API CYyOs2VtxBuffer {
public:
    static uint32_t __thiscall CreateBuffersStep(void * self, bits32 xi_s1);  // 0x1002CCB0
    int Constructor(uint32_t **arg1);  // 0x1002D680
    char CYyOs2VtxBuffer_Destructor();  // 0x1002D700

    void **vftable;  // +0x0
    uint8_t _pad_4[0x30];
    uint32_t os2ResHandle;  // +0x34 pointer to the handle of the Os2 resource this buffer was built for
    uint32_t buildState;  // +0x38 state of the build state machine driven by the task step 0x1002C990
    uint8_t _pad_3C[0x4];
    uint32_t indexBuffer;  // +0x40 IDirect3DIndexBuffer8 of 16-bit indices created in CreateBuffersStep.
    uint32_t positionBuffer;  // +0x44 IDirect3DVertexBuffer8 for stream 0: skinned positions
    uint32_t normalBuffer;  // +0x48 IDirect3DVertexBuffer8 for stream 1: skinned normals
    uint32_t vertexBuffer;  // +0x4C Vertex buffer handle acquired from the CYyVbMng vertex-buffer manager.
    uint32_t mirrorPositionBuffer;  // +0x50 stream-0 (position) vertex buffer of the mirrored copy
    uint32_t mirrorNormalBuffer;  // +0x54 stream-1 (normal) vertex buffer of the mirrored copy
    uint32_t indexCount;  // +0x58 loop bound over the 16-bit index array in CreateBuffersStep
    uint32_t pIndices;  // +0x5C 16-bit index array allocated in CreateBuffersStep (last entry set to 0xFFFF) and freed wit
    uint32_t dupVertexCount;  // +0x60 number of output vertices duplicated because an index was reused with a different UV
    uint32_t vertexShader;  // +0x64 Vertex shader handle created from g_vsDecl_1628.
    uint8_t isBuilt;  // +0x68 set to 1 when the GPU buffers are fully built; gates every draw
    uint8_t hasHideKindMaterial;  // +0x69 set when a material record of hide-kind 1-4 was seen; enables the kind-8 rule
    uint32_t field_6A;  // +0x6A
    uint32_t srcVertices;  // +0x6E pointer to the source vertex data (one-bone then two-bone records) in the Os2 resource
    uint32_t mirrorSrcAlloc;  // +0x72 allocation holding the mirrored source vertices (freed by the destructor)
    uint32_t mirrorSrcVertices;  // +0x76 64-byte-aligned pointer to the mirrored source vertices, same layout as srcVertices
    uint32_t uvShadow;  // +0x7A per-index copy of the UV pair already written, used to detect vertices reused with a different UV
    uint8_t _pad_7E[0x20];
};
#pragma pack(pop)
static_assert(sizeof(CYyOs2VtxBuffer) == 0x9E, "CYyOs2VtxBuffer: sizeof");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, os2ResHandle) == 0x34, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, buildState) == 0x38, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, indexBuffer) == 0x40, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, positionBuffer) == 0x44, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, normalBuffer) == 0x48, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, vertexBuffer) == 0x4C, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, mirrorPositionBuffer) == 0x50, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, mirrorNormalBuffer) == 0x54, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, indexCount) == 0x58, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, pIndices) == 0x5C, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, dupVertexCount) == 0x60, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, vertexShader) == 0x64, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, isBuilt) == 0x68, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, hasHideKindMaterial) == 0x69, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, field_6A) == 0x6A, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, srcVertices) == 0x6E, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, mirrorSrcAlloc) == 0x72, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, mirrorSrcVertices) == 0x76, "CYyOs2VtxBuffer: layout");
static_assert(XI_OFFSETOF(CYyOs2VtxBuffer, uvShadow) == 0x7A, "CYyOs2VtxBuffer: layout");
