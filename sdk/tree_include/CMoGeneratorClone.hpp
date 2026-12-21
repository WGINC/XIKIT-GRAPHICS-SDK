// CMoGeneratorClone -- graphics members reconstructed from Hex-Rays output, gate-verified.
// Unnamed fields are field_XXX (the offset); sizes come from the class descriptor.
#pragma once
#include "gfx_common.hpp"
#pragma pack(push, 1)
class XI_API CMoGeneratorClone {
public:
    char * ScalarDeletingDtor(char arg1);  // 0x10053840
    static char ** __cdecl CMoGeneratorClone_GetRuntimeClass();  // 0x100542E0
    int InitCloneFromSource(uint32_t *arg1);  // 0x10047C30
    uint32_t * FixupClonedPointers();  // 0x10047CE0
    static void __thiscall Release(void * self);  // 0x100480D0
    static void __thiscall UnlinkElemListA(void * self, int arg2);  // 0x10048140
    static void __thiscall ResolveCmdTargets(void * self);  // 0x10048220
    static uint32_t * __thiscall FindCmdByType(void * self, uint32_t arg2);  // 0x100492F0
    static void __thiscall CopyType1Dwords(void * self, uint32_t * arg2);  // 0x10049520
    static bits32 __thiscall ResolveTarget(void * self);  // 0x10049570
    static bits32 __thiscall TestFlag20000000(void * self);  // 0x1004E470
    void ExecuteCmdList(int arg1);  // 0x1004E720
    static void __thiscall SetFlagBit0At17B(void * self, bits32 arg2);  // 0x10052960
    static void __thiscall SetFlagBit1At17B(void * self, bits32 arg2);  // 0x10052980
    static void __thiscall CopyParams(void * self, int arg2);  // 0x10053450
    int CreateInstance(uint32_t *arg1, uint32_t *arg2, int arg3);  // 0x100536C0
    int InitDefaultParams();  // 0x10053E00
    static void __thiscall Destructor(void * self);  // 0x100542F0

    void **vftable;  // +0x0
    uint8_t _pad_4[0x10];
    uint32_t selfHandle;  // +0x14 the resource's own handle-pool node; a clone made from this generator gets it as its parent handle
    uint8_t _pad_18[0x8];
    uint32_t typeTag;  // +0x20 compared with 0x31343870 (the four characters 'p841') in FixupClonedPointers: a four-chara
    uint32_t typeSizeFlags;  // +0x24 Packed dword: a 7-bit type, a 19-bit size in 16-byte units, and flag bits.
    uint32_t pParentNode;  // +0x28 Pointer to the node whose first dword is the parent object, used to walk up the object chain.
    uint32_t nextRegisteredHandle;  // +0x2C handle of the previously registered resource: link of the global all-resources list headed at 0x1047D124
    uint8_t _pad_30[0x4];
    uint32_t field_34;  // +0x34
    uint32_t field_38;  // +0x38
    uint32_t attachFirstActor;  // +0x3C the attachments' first actor pointer (CMoAttachments+0xC; the IDB calls it the caster)
    uint32_t attachSecondActor;  // +0x40 the attachments' second actor pointer (CMoAttachments+0x10; the IDB calls it the target)
    uint8_t _pad_44[0x2C];
    uint32_t field_70;  // +0x70
    uint32_t field_74;  // +0x74
    uint32_t field_78;  // +0x78
    uint32_t field_7C;  // +0x7C
    uint32_t field_80;  // +0x80
    uint32_t field_84;  // +0x84
    uint32_t field_88;  // +0x88
    uint32_t field_8C;  // +0x8C
    uint8_t _pad_90[0x8];
    uint32_t field_98;  // +0x98
    uint32_t field_9C;  // +0x9C
    uint8_t _pad_A0[0x4];
    uint32_t pMatrix;  // +0xA4 lazily allocated 64-byte (4x4 float) matrix, initialised to identity on first request
    uint8_t _pad_A8[0x8];
    uint32_t elemListHead;  // +0xB0 Head of a doubly linked element list (links at +0x14C/+0x150 of each element).
    uint8_t _pad_B4[0x24];
    uint32_t flags;  // +0xD8 bit 0x1000 tested in FixupClonedPointers; the low 9 bits are passed on as a count in Creat
    uint16_t field_DC;  // +0xDC
    uint8_t field_DE;  // +0xDE
    uint8_t field_DF;  // +0xDF
    uint32_t pCommandStream;  // +0xE0 stored as an offset and rebased by this+0x60 in FixupClonedPointers; CreateInstance walks 
    uint32_t pFindCommandStream;  // +0xE4 Command stream searched by FindCmdByType and whose first record holds the resolved target.
    uint32_t pResolveCommandStream;  // +0xE8 Command stream whose 0x47/0x65 records get their resource pointers resolved in ResolveCmdTargets.
    uint32_t pExecCommandStream;  // +0xEC Command stream executed by ExecuteCmdList.
    uint8_t _pad_F0[0xC];
};
#pragma pack(pop)
static_assert(sizeof(CMoGeneratorClone) == 0xFC, "CMoGeneratorClone: sizeof");
static_assert(XI_OFFSETOF(CMoGeneratorClone, selfHandle) == 0x14, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, typeTag) == 0x20, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, typeSizeFlags) == 0x24, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pParentNode) == 0x28, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, nextRegisteredHandle) == 0x2C, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_34) == 0x34, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_38) == 0x38, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, attachFirstActor) == 0x3C, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, attachSecondActor) == 0x40, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_70) == 0x70, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_74) == 0x74, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_78) == 0x78, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_7C) == 0x7C, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_80) == 0x80, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_84) == 0x84, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_88) == 0x88, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_8C) == 0x8C, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_98) == 0x98, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_9C) == 0x9C, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pMatrix) == 0xA4, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, elemListHead) == 0xB0, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, flags) == 0xD8, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_DC) == 0xDC, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_DE) == 0xDE, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, field_DF) == 0xDF, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pCommandStream) == 0xE0, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pFindCommandStream) == 0xE4, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pResolveCommandStream) == 0xE8, "CMoGeneratorClone: layout");
static_assert(XI_OFFSETOF(CMoGeneratorClone, pExecCommandStream) == 0xEC, "CMoGeneratorClone: layout");
