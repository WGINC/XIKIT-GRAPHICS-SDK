// CMoOs2Res -- graphics members reconstructed from Hex-Rays output, gate-verified.
// Unnamed fields are field_XXX (the offset); sizes come from the class descriptor.
#pragma once
#include "gfx_common.hpp"
#pragma pack(push, 1)
class XI_API CMoOs2Res {
public:
    static bits32 __thiscall CheckVersionAndInit(void * self);  // 0x1002D7F0
    int Slot4PointersToWordOffsets(int arg1);  // 0x1002D880
    unsigned int ** ScalarDeletingDtor(char arg1);  // 0x10071A80

    void **vftable;  // +0x0
    uint8_t _pad_4[0x32];
    uint32_t drawCmdStream;  // +0x36 pointer to the draw-command stream (d+0x06), fixed up from a word offset
    uint8_t _pad_3A[0x2];
    uint32_t boneList;  // +0x3C pointer to the u16 bone list (d+0x0C)
    uint8_t _pad_40[0x2];
    uint32_t vertexCounts;  // +0x42 pointer to the pair of one-bone and two-bone vertex counts (d+0x12)
    uint8_t _pad_46[0x2];
    uint32_t boneWords;  // +0x48 pointer to the per-vertex bone words (d+0x18)
    uint8_t _pad_4C[0x2];
    uint32_t srcVertices;  // +0x4E pointer to the source vertex data (d+0x1E)
    uint8_t _pad_52[0x2];
    uint32_t field_54;  // +0x54
};
#pragma pack(pop)
static_assert(sizeof(CMoOs2Res) == 0x58, "CMoOs2Res: sizeof");
static_assert(XI_OFFSETOF(CMoOs2Res, drawCmdStream) == 0x36, "CMoOs2Res: layout");
static_assert(XI_OFFSETOF(CMoOs2Res, boneList) == 0x3C, "CMoOs2Res: layout");
static_assert(XI_OFFSETOF(CMoOs2Res, vertexCounts) == 0x42, "CMoOs2Res: layout");
static_assert(XI_OFFSETOF(CMoOs2Res, boneWords) == 0x48, "CMoOs2Res: layout");
static_assert(XI_OFFSETOF(CMoOs2Res, srcVertices) == 0x4E, "CMoOs2Res: layout");
static_assert(XI_OFFSETOF(CMoOs2Res, field_54) == 0x54, "CMoOs2Res: layout");
