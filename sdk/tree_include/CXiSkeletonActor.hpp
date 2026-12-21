// CXiSkeletonActor -- graphics members reconstructed from Hex-Rays output, gate-verified.
// Unnamed fields are field_XXX (the offset); sizes come from the class descriptor.
#pragma once
#include "gfx_common.hpp"
#pragma pack(push, 1)
class XI_API CXiSkeletonActor {
public:
    char DrawModel(uint32_t *arg1, short *arg2, int arg3, uint32_t *arg4, int arg5, int arg6, unsigned int arg7);  // 0x1002B6E0
    static uint32_t __thiscall AnimateModels(void * self, int * arg2, int arg3, uint32_t arg4, bits32 xi_s4);  // 0x1002C2D0
    void PrepareModelsOnce(int arg1, int arg2);  // 0x1002C360
    static bits32 __thiscall GetElemThunk(void * self, bits32 arg2, bits32 arg3, bits32 arg4, float * arg5, bits32 xi_s5, bits32 xi_s6, bits32 xi_s7);  // 0x1002C3E0
    static int __thiscall GetModelElem(void * self, uint32_t arg2, int arg3);  // 0x1002C5C0
    uint8_t * PoseCompose(int arg1, int arg2, int arg3, int arg4, uint8_t *arg5);  // 0x100343C0
    char * GetEnglishName();  // 0x10082F20
    int SubRef();  // 0x100832E0
    char * GetPos();  // 0x100A4740
    char * GetDir();  // 0x100A4750
    BOOL IsMotionLock();  // 0x100A4760
    int IsMotionLock_Set(char arg1);  // 0x100A4770
    void EnableFlag8AC();  // 0x100A4790
    void DisableFlag8AC();  // 0x100A47A0
    int IsFlag8ACSet();  // 0x100A47B0
    char GetField79C();  // 0x100A47C0
    char SetField79C(char arg1);  // 0x100A47D0
    uint32_t * GetPartSlot9Resource(uint32_t *arg1);  // 0x100A47F0
    short SetField670(short arg1);  // 0x100A4800
    short GetField670();  // 0x100A4810
    char Slot257ReturnFalse();  // 0x100A4820
    void SetColor(unsigned int color);  // 0x100A4830
    unsigned int GetColor();  // 0x100A4840
    int GetByte663();  // 0x100A4850
    void SetMultiTexAlpha(int alpha);  // 0x100A4860
    void SetSahdowAlpha(int alpha);  // 0x100A4880
    void EnableEffect(unsigned int flagBit);  // 0x100A48A0
    void DisableEffect(unsigned int flagBit);  // 0x100A48C0
    int SetUVOffset(int arg1, int arg2);  // 0x100A48F0
    void SetEmapColor(unsigned int color);  // 0x100A4920
    void SetEmapTexture(void *texture);  // 0x100A4930
    void SetEmapAlphaMode(int mode);  // 0x100A4950
    int GetEmapAlphaMode();  // 0x100A4960
    uint32_t * GetDword750(uint32_t *arg1);  // 0x100A4970
    int get_field_74C();  // 0x100A4980
    int set_field_73C(int arg1);  // 0x100A4990
    double get_field_73C();  // 0x100A49A0
    int set_field_740(int arg1);  // 0x100A49B0
    double get_field_740();  // 0x100A49C0
    int IsEnvmap();  // 0x100A49D0
    BOOL IsDistortion();  // 0x100A49E0
    BOOL IsMasking();  // 0x100A49F0
    BOOL IsEffectFlag8();  // 0x100A4A00
    int IsDirectionLock();  // 0x100A4A10
    short IsConstrain();  // 0x100A4A20
    bool IsConstrain_Set(char arg1, int arg2);  // 0x100A4A30
    short IsConstrain2();  // 0x100A4A50
    bool IsConstrain2_Set(char arg1, int arg2);  // 0x100A4A70
    char GetByte8A5();  // 0x100A4A90
    char SetByte8A5(char arg1);  // 0x100A4AA0
    char GetByte8A6();  // 0x100A4AB0
    char SetByte8A6(char arg1);  // 0x100A4AC0
    char GetByte8A7();  // 0x100A4AD0
    char SetByte8A7(char arg1);  // 0x100A4AE0
    char GetByte8A8();  // 0x100A4AF0
    char ActivateFlag9F8(char arg1);  // 0x100A4B00
    char ActivateFlagA04();  // 0x100A4B10
    char SetByte8A9(char arg1);  // 0x100A4B20
    void SetForceUpdateFlag();  // 0x100A4B30
    void SetByteA04();  // 0x100A4B40
    static char ** __cdecl GetRuntimeClass_variant0();  // 0x100AB070
    static char ** __cdecl GetRuntimeClass_variant1();  // 0x100C5190
    int Constructor_1Arg(int arg1);  // 0x100C52A0
    int ScalarDeletingDtor(char arg1);  // 0x100C5540
    int Constructor_2Arg(uint32_t *arg1, int arg2);  // 0x100C5560
    int Constructor_3Arg(uint32_t *arg1, int arg2, int arg3);  // 0x100C56E0
    int Constructor_4Arg(uint32_t *arg1, int arg2, int arg3, int arg4);  // 0x100C5880
    int Constructor_Factory(uint32_t *arg1, int arg2, int arg3);  // 0x100C59B0
    char DestructorBody();  // 0x100C5C00
    int Init();  // 0x100C5D60
    static void __thiscall PlaceAttachedInRing(void * self, bits32 xi_s1);  // 0x100C9C10
    static void __thiscall CopyModelValuesTo(void * self, int arg2);  // 0x100CB390
    void RunStaggeredUpdates();  // 0x100CBD60
    void PerActor_FourBucketStaggeredUpdate();  // 0x100CBDE0
    char * SetMotion(int *arg1, float arg2);  // 0x100CD490
    static void __thiscall SetSlotMotion(void * self, bits32 arg2, bits32 arg3, bits32 arg4, bits32 arg5, bits32 arg6, bits32 arg7, int arg8);  // 0x100CD4E0
    static bits32 __thiscall SetMotion(void * self, int * arg2, uint32_t arg3, bits32 arg4, float arg5, bits32 arg6, bits32 arg7, bits32 arg8, int arg9, int arg10, bits32 arg11, bits32 arg12);  // 0x100CD540
    static bits32 __thiscall SetMotionFromSources(void * self, uint32_t arg2, bits32 arg3, bits32 arg4, bits32 arg5, bits32 arg6, bits32 arg7, bits32 arg8, bits32 arg9, bits32 arg10, int * arg11, int arg12);  // 0x100CD920
    static void __thiscall UpdateRandomTimer(void * self);  // 0x100CDF90
    static void __thiscall AdvanceMotionQueue(void * self);  // 0x100CE160
    uint32_t * ReverseFindRes(uint32_t *arg1, int arg2, int arg3, int arg4, int arg5, char arg6);  // 0x100CE480
    uint32_t * ActorFindResource(uint32_t *arg1, int arg2, int arg3);  // 0x100CE9B0
    uint32_t * ActorFindResourceNth(uint32_t *arg1, int arg2, int arg3, int arg4);  // 0x100CEB00
    int ActorGetResourceCount(int arg1, int arg2);  // 0x100CEC90
    void ReplaceAttack(int arg1, int arg2, int arg3, int arg4);  // 0x100CEDF0
    char SetAttack(int arg1, int arg2, int arg3, char *Source);  // 0x100CEE00
    static bits32 __thiscall SetAction(void * self, bits32 * arg2, bits32 arg3, int arg4);  // 0x100CEE40
    int SetAttack_SchStatus(int arg1);  // 0x100CF030
    static uint64_t __thiscall ForParts0To9(void * self, bits32 xi_s1);  // 0x100CF100
    void ForwardToModelField24(int arg1);  // 0x100CF200
    static void __thiscall AddResourceParts(void * self, int * arg2, void * arg3);  // 0x100CFA50
    static uint8_t * __thiscall GetTableOrDefault(void * self, int arg2);  // 0x100CFAD0
    static int __thiscall GetTableEntryByModelKind(void * self);  // 0x100CFB40
    static bits32 __thiscall Slot244_Unknown(void * self, float * arg2, float * arg3, int arg4);  // 0x100CFC10
    char * GetField878Ptr_Candidate();  // 0x100D04B0
    char GetNamePos(int arg1, float *arg2, int arg3);  // 0x100D04C0
    static bits32 __thiscall OnDrawName(void * self);  // 0x100D0510
    char GetArrowPos(int arg1, int arg2, int arg3);  // 0x100D06F0
    static bits32 __stdcall ProjectToScreen(float * arg1, bits32 xi_s2, bits32 xi_s3);  // 0x100D0740
    static void __thiscall DrawNameIfVisible(void * self, bits32 * arg2, char * arg3, float arg4, uint32_t arg5, uint32_t arg6);  // 0x100D0880
    double GetWidthScale();  // 0x100D08E0
    double GetHeightScale();  // 0x100D09B0
    double GetDepthScale();  // 0x100D0A80
    static bits32 __thiscall AddPartAndMarkSlot(void * self, int * arg2, int arg3, int arg4, bits32 arg5);  // 0x100D0B50
    static bits32 __thiscall SetField0B4IfField9EC(void * self, int * arg2, int arg3);  // 0x100D0D40
    static void __thiscall SelectStateMessage(void * self, bits32 xi_s1, bits32 xi_s2);  // 0x100D0FC0
    static bits32 __thiscall RunPendingPartStep(void * self);  // 0x100D1070
    static bits32 __thiscall ChoosePendingPartStep(void * self);  // 0x100D1190
    static char __cdecl OnSkeletonLoaded(int arg1, int arg2);  // 0x100D2F40
    static bits32 __thiscall LoadSkeletonSync(void * self, uint32_t arg2);  // 0x100D2F60
    static bits32 __thiscall LoadSkeletonResource(void * self, bits32 arg2);  // 0x100D4330
    static int __cdecl GetSkeletonFileNo();  // 0x100D43E0
    static int __thiscall AddListEntry(void * self, bits32 arg2, bits32 arg3, bits32 arg4, bits32 arg5);  // 0x100D4410
    static int __thiscall FindListEntry(void * self, int arg2);  // 0x100D4540
    static bits32 __thiscall SetFlag840Bit23(void * self, bits32 arg2);  // 0x100D5430
    char IsDirectionLock_Set(char arg1);  // 0x100D5460
    static void __thiscall BuildBasisFromVf210(void * self, float * arg2);  // 0x100D59A0
    static void __thiscall UpdateHeadLook(void * self);  // 0x100D5B10
    static uint32_t __thiscall FindPartValue(void * self, int * arg2);  // 0x100D6240
    char * DrawResourceShadows();  // 0x100D62C0
    void Slot33DoNothing();  // 0x100D6F90
    void Slot34DoNothing();  // 0x100D6FA0
    void Slot35DoNothing(int arg1, int arg2);  // 0x100D6FB0
    void Slot36DoNothing(int arg1);  // 0x100D6FC0
    void Slot37DoNothing();  // 0x100D6FD0
    static char ** __cdecl GetRuntimeClass_variant2();  // 0x100D7140

    void **vftable;  // +0x0
    int32_t field_4;  // +0x4
    uint8_t _pad_8[0x28];
    uint32_t field_30;  // +0x30
    uint8_t _pad_34[0x10];
    float field_44;  // +0x44
    float field_48;  // +0x48
    float field_4C;  // +0x4C
    uint8_t _pad_50[0x20];
    uint32_t pModelInfo;  // +0x70 model descriptor: CXiActor_GetModelField170 and CXiActor_GetModelByteEE read +0x170 and +0
    uint8_t _pad_74[0xC];
    uint32_t refCount;  // +0x80 CXiSkeletonActor::SubRef decrements and returns it
    uint8_t _pad_84[0x4];
    int posHandle;  // +0x88
    uint8_t _pad_8C[0x8];
    float moveSpeedBase;  // +0x94
    float moveSpeed;  // +0x98
    float walkSpeed;  // +0x9C
    uint8_t _pad_A0[0x4];
    uint32_t attachKind;  // +0xA4 Kind number of an owned attachment actor created by the factory constructor.
    uint8_t _pad_A8[0x8];
    char hiddenFlagByte;  // +0xB0
    uint8_t _pad_B1[0x1];
    short hiddenFlagWord;  // +0xB2
    uint32_t field_B4;  // +0xB4
    uint8_t field_B8;  // +0xB8
    uint8_t _pad_B9[0x3];
    float distanceToCamera;  // +0xBC copied to g_shadowCasterDistance
    uint8_t _pad_C0[0x39];
    uint8_t isFreeRun;  // +0xF9 Byte behind the IsFreeRun accessors (PS2 XiControlActor), tested when the target actor is destroyed.
    uint8_t _pad_FA[0x82];
    uint8_t field_17C;  // +0x17C
    uint8_t _pad_17D[0x41F];
    int32_t opacity;  // +0x59C Opacity factor that becomes the alpha byte of the draw color.
    uint8_t _pad_5A0[0x58];
    uint32_t worldMatrixOverride;  // +0x5F8 Pointer to a matrix that replaces the computed world matrix when set.
    int32_t posX;  // +0x5FC X of the position vector GetPos returns a pointer to.
    int32_t posY;  // +0x600 Y of the position vector returned by GetPos.
    int32_t posZ;  // +0x604 Z of the position vector returned by GetPos.
    uint32_t posW;  // +0x608 W component of the GetPos position vector, forced to 1.0 by the constructors.
    int32_t posOffsetX;  // +0x60C X of an offset added to the position when the world matrix translation is built.
    int32_t posOffsetY;  // +0x610 Y of the position offset used for the world matrix translation.
    int32_t posOffsetZ;  // +0x614 Z of the position offset used for the world matrix translation.
    int32_t posOffsetW;  // +0x618 W component of the position-offset vector at +0x60C, set to 1.0 after each copy.
    int32_t rotX;  // +0x61C First element of the direction (rotation angle) vector GetDir returns.
    int32_t rotY;  // +0x620 Second element of the direction vector returned by GetDir.
    int32_t rotZ;  // +0x624 Third element of the direction vector returned by GetDir.
    int32_t rotW;  // +0x628 Fourth element of the GetDir vector.
    int32_t rotOffsetX;  // +0x62C X of an angle offset added to the direction before the rotation matrix is built.
    int32_t rotOffsetY;  // +0x630 Y of the angle offset added to the direction.
    int32_t rotOffsetZ;  // +0x634 Z of the angle offset added to the direction.
    int32_t rotOffsetW;  // +0x638 W component of the rotation-offset vector at +0x62C, set to 1.0 after each copy.
    uint8_t _pad_63C[0x20];
    int32_t field_65C;  // +0x65C
    unsigned int color;  // +0x660
    int32_t opacityFade;  // +0x664 Fade value that scales opacity down when below 0.8.
    unsigned int multiTexAlpha;  // +0x668
    unsigned int shadowAlpha;  // +0x66C
    uint16_t noGroundShadow;  // +0x670 When 1, the zone-drawn shadows (modes 0 and 2) are not drawn for this actor.
    uint8_t _pad_672[0xB6];
    int32_t lastPrimitiveCount;  // +0x728 Primitive count of the actor's last DrawModel call (the embedded model at +0x674, its +0xB4).
    uint8_t _pad_72C[0x4];
    int emapAlphaMode;  // +0x730
    unsigned int effectFlags;  // +0x734
    uint32_t field_738;  // +0x738
    uint32_t uvOffsetU;  // +0x73C first argument of CXiSkeletonActor::SetUVOffset
    uint32_t uvOffsetV;  // +0x740 second argument of CXiSkeletonActor::SetUVOffset
    float distAmount;  // +0x744
    float separateValue;  // +0x748
    unsigned int emapColor;  // +0x74C
    void * emapTexture;  // +0x750
    float baseScale;  // +0x754 set from Actor_GetPercentScaleByIndex in SetModel
    float depthScale;  // +0x758 GetDepthScale returns it (x model depth x 0.588) when >= 0, else baseScale
    float heightScale;  // +0x75C GetHeightScale returns it when >= 0, else baseScale
    float widthScale;  // +0x760 GetWidthScale returns it when >= 0, else baseScale
    uint32_t generatorCloneRef;  // +0x764 Reference to a generator clone that the destructor releases and kills.
    uint32_t linkedActor0;  // +0x768 Slot 0 of the mutual actor link table (owner/attached actor).
    uint32_t linkedActor1;  // +0x76C Slot 1 of the mutual actor link table.
    uint8_t _pad_770[0x28];
    int32_t motionSyncActor;  // +0x798 Actor whose per-queue motion values this actor copies each OnMove (0 = none).
    uint8_t field_79C;  // +0x79C
    uint8_t _pad_79D[0x3];
    int32_t field_7A0;  // +0x7A0
    int32_t attachElemIndex;  // +0x7A4 Index of the host actor's element this actor is placed on (-1 = not attached).
    uint8_t _pad_7A8[0xC];
    int32_t attachOffsetX;  // +0x7B4 X of the offset from the host element at which an attached actor is placed.
    int32_t attachOffsetY;  // +0x7B8 Y of the attach offset.
    int32_t attachOffsetZ;  // +0x7BC Z of the attach offset.
    int32_t attachOffsetW;  // +0x7C0 W of the attach offset (copied, not used by the transform).
    uint32_t lastSchedulerChunkId;  // +0x7C4 Id of the last type-7 resource started by vtable +0x2F8, avoided by the next random pick.
    uint8_t _pad_7C8[0x11];
    uint8_t field_7D9;  // +0x7D9
    uint16_t field_7DA;  // +0x7DA
    int32_t moveMotionRate;  // +0x7DC Playback rate of the locomotion motion last started by 0x100C83C0.
    int32_t moveMotionRateScale;  // +0x7E0 Factor applied to the locomotion rate chosen by 0x100C8BB0.
    int32_t resourceList;  // +0x7E4 list walked with List_GetTail in IsReadCompleteBody
    int32_t elem9PrevY;  // +0x7E8 Element 9's y from the previous call of 0x100D4BC0; a crossing to >= 0 triggers the sound.
    int32_t elem8PrevY;  // +0x7EC Element 8's y from the previous call of 0x100D4BC0.
    int32_t elemBPrevY;  // +0x7F0 Element 0xB's y from the previous call of 0x100D4BC0.
    int32_t elemAPrevY;  // +0x7F4 Element 0xA's y from the previous call of 0x100D4BC0.
    int32_t fsSoundId;  // +0x7F8 Id of the 0x3D sound cached in +0x7FC.
    int32_t fsSoundRes;  // +0x7FC Cached 0x3D sound resource for the id in +0x7F8.
    int32_t fsScopeRes;  // +0x800 Type-1 resource ('fses' or 'fser') inside which the sounds and generators are looked up.
    int32_t fsScopeName;  // +0x804 Four-letter name of the resource held in +0x800.
    int32_t i900GeneratorRef;  // +0x808 Reference to the running 'i900' generator clone.
    int32_t fsGeneratorId;  // +0x80C Id of the type-5 generator cached in +0x810.
    int32_t fsGeneratorRes;  // +0x810 Cached type-5 generator resource for the id in +0x80C.
    uint32_t generatorCloneRef2;  // +0x814 Second reference to a generator clone released by the destructor.
    int32_t fmrkGeneratorRes;  // +0x818 Cached 'fmrk' type-5 resource that 0x100D4BC0 scales and runs.
    int32_t delayedMotionKind;  // +0x81C Which delayed motion (1 or 2) 0x100CAE60 plays when +0x820 runs out.
    int32_t delayedMotionTimer;  // +0x820 Countdown in frames until the +0x81C motion is played.
    int32_t smoothedMoveRate;  // +0x824 Movement rate smoothed once per call, used to choose idle, walk or run.
    int32_t field_828;  // +0x828
    uint8_t _pad_82C[0xC];
    int32_t directionLockCount;  // +0x838 IsDirectionLock_Set increments or decrements it
    uint8_t constrain;  // +0x83C returned by CXiSkeletonActor::IsConstrain
    uint8_t _pad_83D[0x1];
    uint16_t constrain2;  // +0x83E returned by CXiSkeletonActor::IsConstrain2
    int32_t lockFlags;  // +0x840 bit 0x40 is the motion lock (IsMotionLock / IsMotionLock_Set)
    int32_t colorPulseTimer;  // +0x844 40-frame countdown whose triangle wave modulates a colour built in 0x100CB4E0.
    int32_t headLookTargetX;  // +0x848 X of the point the head looks at.
    int32_t headLookTargetY;  // +0x84C Y of the point the head looks at.
    int32_t headLookTargetZ;  // +0x850 Z of the point the head looks at.
    int32_t headLookTargetW;  // +0x854 State word of the head-look target vector (-1 none, 0 point valid, 1 forced).
    int32_t evevResource;  // +0x858 Cached kind-0xA resource 'evev', published to dword_1045745C for drawing.
    int32_t kind5EResource;  // +0x85C Cached kind-0x5E resource (also copied to +0x714).
    int32_t ohnoResource;  // +0x860 Cached kind-0xA resource 'ohno'.
    uint32_t partSlot9Resource;  // +0x864 Resource pointer of the part added in slot 9.
    int32_t cubemapSpecTexture;  // +0x868 Cached 'cubemap spec' texture, published to dword_104570F4 for drawing.
    int32_t turnTaskCount;  // +0x86C Count of active scheduler turn tasks; non-zero makes OnMove apply the scripted turn.
    int32_t turnAngleLeft;  // +0x870 Angle still to turn in the scripted turn.
    int32_t turnAngleStep;  // +0x874 Signed angle added to rotY per OnMove during the scripted turn.
    uint8_t infoByte0;  // +0x878 Byte 0 of the actor's copy of the 0x45 info data at +0x878.
    uint8_t _pad_879[0x27];
    int32_t pendingPartStepArg;  // +0x8A0 Argument (e.g. the emote pack number) of the step held in pendingPartStep.
    uint8_t pendingPartStep;  // +0x8A4 Which part-loading step is still to be run.
    uint8_t field_8A5;  // +0x8A5
    uint8_t arrowElemIndex;  // +0x8A6 Element index GetArrowPos reads the position from.
    uint8_t nameElemIndex;  // +0x8A7 Element index GetNamePos reads the name position from.
    uint8_t targetElemIndex;  // +0x8A8 Element index used for the target position (0x80 = per-kind default).
    uint8_t field_8A9;  // +0x8A9
    uint8_t blinkHoldCount;  // +0x8AA Counter that, while non-zero, stops new eye3 blinks.
    uint8_t fsCheckHoldCount;  // +0x8AB Counter that, while non-zero, makes 0x100D4BC0 check the element crossings even when idle.
    uint8_t field_8AC;  // +0x8AC
    uint8_t _pad_8AD[0x3];
    int32_t loadedPartMask;  // +0x8B0 Bit mask of the part slots that have been added.
    uint8_t blinkEnabled;  // +0x8B4 When 0, OnMove does not run the random eye3 blink.
    uint8_t field_8B5;  // +0x8B5
    uint8_t fsCheckPending;  // +0x8B6 One pending crossing check that 0x100D4BC0 does even when idle.
    uint8_t _pad_8B7[0x1];
    int32_t randomTimer;  // +0x8B8 Countdown that triggers a random action and is refilled with a random value.
    int32_t jmpMotionTimer;  // +0x8BC Countdown during which the locomotion motion is 'jmp'.
    float nameHeightOffset;  // +0x8C0 added to the Y of the position returned by GetNamePos and GetArrowPos
    uint32_t pendingFourCC;  // +0x8C4 FourCC tag held until resources are loaded, then dispatched and cleared.
    uint8_t _pad_8C8[0xC];
    int32_t updateOnRequestOnly;  // +0x8D4 When set, updates run only on request.
    uint8_t _pad_8D8[0x10];
    uint8_t updateRequested;  // +0x8E8 Requests one update while updates are restricted by 0x8D4.
    uint8_t _pad_8E9[0x3];
    int32_t depthKeyBias;  // +0x8EC Bias added to the actor's depth key in the entry at +0x8C8.
    char boundUnk0[16];  // +0x8F0
    float boundRadius;  // +0x900
    char boundUnk1[12];  // +0x904
    float projBoundsMaxZ;  // +0x910 Largest projected z of the actor's bound corners, computed in OnMove.
    uint8_t _pad_914[0xC4];
    int32_t prevPosX;  // +0x9D8 X of the position at the start of the previous OnMove.
    int32_t prevPosY;  // +0x9DC Y of the position at the start of the previous OnMove.
    int32_t prevPosZ;  // +0x9E0 Z of the position at the start of the previous OnMove.
    uint32_t prevPosW;  // +0x9E4 W of the previous-position vector, forced to 1.0.
    uint8_t i900GeneratorOn;  // +0x9E8 Set while the 'i900' generator in +0x808 is running.
    uint8_t _pad_9E9[0x3];
    unsigned int updateSerial;  // +0x9EC
    unsigned int bucketA;  // +0x9F0
    unsigned int visibleSampleCount;  // +0x9F4
    char forceUpdateFlag;  // +0x9F8
    uint8_t _pad_9F9[0x3];
    unsigned int bucketB;  // +0x9FC
    uint32_t field_A00;  // +0xA00
    unsigned int drawBudgetGate;  // +0xA04
    uint32_t pSkeletonRes;  // +0xA08 the CXiSkeletonActorRes load request created in LoadSkeletonResource (callback CXiSkeleton
};
#pragma pack(pop)
static_assert(sizeof(CXiSkeletonActor) == 0xA0C, "CXiSkeletonActor: sizeof");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_4) == 0x4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_30) == 0x30, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_44) == 0x44, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_48) == 0x48, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_4C) == 0x4C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, pModelInfo) == 0x70, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, refCount) == 0x80, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posHandle) == 0x88, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, moveSpeedBase) == 0x94, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, moveSpeed) == 0x98, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, walkSpeed) == 0x9C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachKind) == 0xA4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, hiddenFlagByte) == 0xB0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, hiddenFlagWord) == 0xB2, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_B4) == 0xB4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_B8) == 0xB8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, distanceToCamera) == 0xBC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, isFreeRun) == 0xF9, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_17C) == 0x17C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, opacity) == 0x59C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, worldMatrixOverride) == 0x5F8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posX) == 0x5FC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posY) == 0x600, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posZ) == 0x604, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posW) == 0x608, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posOffsetX) == 0x60C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posOffsetY) == 0x610, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posOffsetZ) == 0x614, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, posOffsetW) == 0x618, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotX) == 0x61C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotY) == 0x620, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotZ) == 0x624, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotW) == 0x628, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotOffsetX) == 0x62C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotOffsetY) == 0x630, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotOffsetZ) == 0x634, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, rotOffsetW) == 0x638, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_65C) == 0x65C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, color) == 0x660, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, opacityFade) == 0x664, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, multiTexAlpha) == 0x668, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, shadowAlpha) == 0x66C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, noGroundShadow) == 0x670, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, lastPrimitiveCount) == 0x728, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, emapAlphaMode) == 0x730, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, effectFlags) == 0x734, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_738) == 0x738, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, uvOffsetU) == 0x73C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, uvOffsetV) == 0x740, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, distAmount) == 0x744, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, separateValue) == 0x748, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, emapColor) == 0x74C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, emapTexture) == 0x750, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, baseScale) == 0x754, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, depthScale) == 0x758, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, heightScale) == 0x75C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, widthScale) == 0x760, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, generatorCloneRef) == 0x764, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, linkedActor0) == 0x768, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, linkedActor1) == 0x76C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, motionSyncActor) == 0x798, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_79C) == 0x79C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_7A0) == 0x7A0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachElemIndex) == 0x7A4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachOffsetX) == 0x7B4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachOffsetY) == 0x7B8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachOffsetZ) == 0x7BC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, attachOffsetW) == 0x7C0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, lastSchedulerChunkId) == 0x7C4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_7D9) == 0x7D9, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_7DA) == 0x7DA, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, moveMotionRate) == 0x7DC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, moveMotionRateScale) == 0x7E0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, resourceList) == 0x7E4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, elem9PrevY) == 0x7E8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, elem8PrevY) == 0x7EC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, elemBPrevY) == 0x7F0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, elemAPrevY) == 0x7F4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsSoundId) == 0x7F8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsSoundRes) == 0x7FC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsScopeRes) == 0x800, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsScopeName) == 0x804, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, i900GeneratorRef) == 0x808, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsGeneratorId) == 0x80C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsGeneratorRes) == 0x810, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, generatorCloneRef2) == 0x814, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fmrkGeneratorRes) == 0x818, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, delayedMotionKind) == 0x81C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, delayedMotionTimer) == 0x820, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, smoothedMoveRate) == 0x824, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_828) == 0x828, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, directionLockCount) == 0x838, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, constrain) == 0x83C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, constrain2) == 0x83E, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, lockFlags) == 0x840, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, colorPulseTimer) == 0x844, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, headLookTargetX) == 0x848, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, headLookTargetY) == 0x84C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, headLookTargetZ) == 0x850, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, headLookTargetW) == 0x854, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, evevResource) == 0x858, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, kind5EResource) == 0x85C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, ohnoResource) == 0x860, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, partSlot9Resource) == 0x864, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, cubemapSpecTexture) == 0x868, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, turnTaskCount) == 0x86C, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, turnAngleLeft) == 0x870, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, turnAngleStep) == 0x874, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, infoByte0) == 0x878, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, pendingPartStepArg) == 0x8A0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, pendingPartStep) == 0x8A4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_8A5) == 0x8A5, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, arrowElemIndex) == 0x8A6, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, nameElemIndex) == 0x8A7, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, targetElemIndex) == 0x8A8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_8A9) == 0x8A9, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, blinkHoldCount) == 0x8AA, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsCheckHoldCount) == 0x8AB, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_8AC) == 0x8AC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, loadedPartMask) == 0x8B0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, blinkEnabled) == 0x8B4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_8B5) == 0x8B5, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, fsCheckPending) == 0x8B6, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, randomTimer) == 0x8B8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, jmpMotionTimer) == 0x8BC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, nameHeightOffset) == 0x8C0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, pendingFourCC) == 0x8C4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, updateOnRequestOnly) == 0x8D4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, updateRequested) == 0x8E8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, depthKeyBias) == 0x8EC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, boundUnk0) == 0x8F0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, boundRadius) == 0x900, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, boundUnk1) == 0x904, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, projBoundsMaxZ) == 0x910, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, prevPosX) == 0x9D8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, prevPosY) == 0x9DC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, prevPosZ) == 0x9E0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, prevPosW) == 0x9E4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, i900GeneratorOn) == 0x9E8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, updateSerial) == 0x9EC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, bucketA) == 0x9F0, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, visibleSampleCount) == 0x9F4, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, forceUpdateFlag) == 0x9F8, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, bucketB) == 0x9FC, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, field_A00) == 0xA00, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, drawBudgetGate) == 0xA04, "CXiSkeletonActor: layout");
static_assert(XI_OFFSETOF(CXiSkeletonActor, pSkeletonRes) == 0xA08, "CXiSkeletonActor: layout");
