// charstate.h: what char.c keeps beyond the character object in character.h: its globals and the
// small helpers it defines that other code also calls (the bit-array helpers, the vector copies).

#ifndef CHARSTATE_H
#define CHARSTATE_H

#include "camera.h"                 // VIEWCONTROLLER_NUM_COURSE_VIEWS
#include "character.h"
#include "endian.h"                 // SwapField
#include "game/save.h"              // SkinChoice, SkinChoices

// ---- a skin's parts (SkinPart.c) ----------------------------------------------------------------
// Parts, variants and the other entries are found by a 64-bit name code: SKA_PackName packs a name
// ("Glove", "GloveOn") into one. The description comes from a file: SkinPart_FixupDesc turns its offsets
// into pointers.

// A part of a skin, such as the glove.
typedef struct SkinPartDef {
    u64  uId;                   // 0x0  its name code
    s32  nVariants;             // 0x8
    s32  nFirstVariant;         // 0xC  its first variant in SkinDesc.pVariants
} SkinPartDef;
LAYOUT_ASSERT(SkinPartDef, 0x10);

// A variant of a part, such as "GloveOn" or "GloveOff".
typedef struct SkinVariant {
    u64  uId;                   // 0x00  its name code
    s32  nOptions;              // 0x08  entries in SkinDesc.pOptions from nFirstOption
    s32  nFirstOption;          // 0x0C
    s32  nLinks;                // 0x10  entries in SkinDesc.pLinks from nFirstLink
    s32  nFirstLink;            // 0x14
} SkinVariant;
LAYOUT_ASSERT(SkinVariant, 0x18);

// A variant's setting of another part's option (SkinPart_ApplyVariantLink).
typedef struct SkinLink {
    u64  uPart;                 // 0x0  the part's name code
    s32  nOption;               // 0x8
    u8   unkC[4];
} SkinLink;
LAYOUT_ASSERT(SkinLink, 0x10);

// A texture's scale and offset: an entry of SkinDesc.pUVTransforms, a material entry's own
// (SkinPart_ApplySetsToMaterialEntry takes it from pUVTransforms) and the material's copy of that.
typedef struct SkinUVTransform {
    f32  aScale[2];             // 0x0  x, y
    f32  aOffset[2];            // 0x8  x, y
} SkinUVTransform;
LAYOUT_ASSERT(SkinUVTransform, 0x10);

// A material's entry in its skin's description (SkinDesc.pMaterialEntries), copied and patched by
// SkinPart_ApplySetsToMaterialEntry; HwsMaterial_SetupMaterial makes the material from it.
typedef struct SkinMaterialEntry {
    u64  uId;                   // 0x00  its texture's name code
    u32  uFlags;                // 0x08  SKINMATERIALENTRY_UNTEXTURED, SKINMATERIALENTRY_UV_FROM_SETS
    u32  uUnread1;              // 0x0C
    u32  uUnread2;              // 0x10
    s16  nUnread3;              // 0x14
    s16  nUVTransforms;         // 0x16  entries of SkinDesc.pUVTransforms from nFirstUVTransform
    s32  nSetOption;            // 0x18  an entry of SkinDesc.pSetOptions, -1 none
    s32  nFirstUVTransform;     // 0x1C
    SkinUVTransform uvScaleOffset;  // 0x20
} SkinMaterialEntry;
LAYOUT_ASSERT(SkinMaterialEntry, 0x30);

// SkinMaterialEntry.uFlags bits.
#define SKINMATERIALENTRY_UNTEXTURED   1 // no texture: its material draws untextured, and the skin's
                                    // texture lists leave it out
#define SKINMATERIALENTRY_UV_FROM_SETS 2 // SkinPart_ApplySetsToMaterialEntry takes uvScaleOffset from
                                    // SkinDesc.pUVTransforms, at the chosen set variant's UV index

// A SkinMaterialEntry as files of minor version 0 store it: two of its halfwords are still words.
// SKN_SwapDesc turns it into the new layout.
typedef struct SkinOldMaterialEntry {
    u64  uId;                   // 0x00
    u32  uFlags;                // 0x08
    u32  uUnread1;              // 0x0C
    s32  nUnread3;              // 0x10  becomes SkinMaterialEntry.nUnread3
    u32  uUnread2;              // 0x14  becomes SkinMaterialEntry.uUnread2
    s32  nUVTransforms;         // 0x18
    s32  nFirstUVTransform;     // 0x1C
    SkinUVTransform uvScaleOffset;  // 0x20
} SkinOldMaterialEntry;
LAYOUT_ASSERT(SkinOldMaterialEntry, 0x30);

// A vertex's position and matrix (SkinChannel.pData; SkinMorph_UnpackVerts reads the four s16 as one).
typedef struct SkinVert {
    s16  vPosition[3];          // 0x0  its x, y, z
    s16  nMatrix;               // 0x6  the matrix that moves it (an entry of SkinModel.pMatrixBlends)
} SkinVert;
LAYOUT_ASSERT(SkinVert, 8);

// One stream of a geom's data: vertices, a strip's indices or the matrices of a draw, by uFlags.
// A geom lists the ones each of its draws uses.
typedef struct SkinChannel {
    SkinVert* pData;            // 0x0  SkinVerts only with SKINCHANNEL_VERTICES and SKINCHANNEL_POSITIONS
    s32  nSize;                 // 0x4  its size in bytes
    s32  nItems;                // 0x8  its vertices, indices or matrices
    u32  uFlags;                // 0xC
} SkinChannel;
LAYOUT_ASSERT(SkinChannel, 0x10);

// SkinChannel.uFlags bits.
#define SKINCHANNEL_VERTICES       1        // vertices, with the two parts below
#define SKINCHANNEL_INDICES        2        // u16 vertex numbers, in strip order
#define SKINCHANNEL_MATRIX_DATA    4        // matrices too; only SKN_SwapDesc looks for it
#define SKINCHANNEL_POSITIONS      0x10     // nItems SkinVerts, then nItems normals (four s8 each)
#define SKINCHANNEL_VERTEX_DATA    0x20     // the same layout; only SKN_SwapDesc looks for it
#define SKINCHANNEL_TEXCOORDS      0x40     // nItems pairs of s16, after the positions and normals
#define SKINCHANNEL_NUMBER_DATA    0x808    // either bit: 16-bit values; only SKN_SwapDesc looks for it
#define SKINCHANNEL_VERTEX_NUMBERS 0x1000   // a morph target's vertices, each with its vertex number
#define SKINCHANNEL_OVERRIDE       0x100000 // an override table can replace its data
#define SKINCHANNEL_MATRICES       0x200000 // matrices (f32 [4][4])
#define SKINCHANNEL_OWN_DATA       0x400000 // the channel owns pData:
                                            // SKN_FreeDescChannelData frees it, and
                                            // HwsBurn_ListChannels leaves its bytes out of a burn's
                                            // size; no code sets it

#define SKINCHANNEL_MORPHED        (SKINCHANNEL_OVERRIDE | SKINCHANNEL_POSITIONS)
                                            // its vertices morph
#define SKINCHANNEL_SKIN_MATRICES  (SKINCHANNEL_OVERRIDE | SKINCHANNEL_MATRICES)
                                            // it stands for the skin's matrices

// A drawing pass of a geom.
typedef struct SkinPass {
    s8   nUnread;               // 0x0
    s8   nChannels;             // 0x1  how many channels it draws from
} SkinPass;
LAYOUT_ASSERT(SkinPass, 2);

// The passes a geom is drawn in, one material each.
typedef struct SkinPassList {
    s32  nPasses;               // 0x00
    u8   unk4[4];
    SkinPass aPasses[4];        // 0x08
    void* pExtraData;           // 0x10  } a block HwsBurn_CopyPassLists copies; nothing reads it
    s32  nExtraDataSize;        // 0x14  } and its size
} SkinPassList;
LAYOUT_ASSERT(SkinPassList, 0x18);

// Something a skin draws: triangle strips over shared vertices, in one or more passes; or the
// channels of a morph target of one.
typedef struct SkinGeom {
    s32  nFirstChannelIndex;    // 0x00  its first channel number in SkinDesc.pChannelIndexes
    s32  nFirstMaterialIndex;   // 0x04  the first pass's material number in SkinDesc.pMaterialIndexes
    s32  nDraws;                // 0x08  strips to draw, 0 none (a morph target's: its channels)
    s32  nPassList;             // 0x0C  its SkinDesc.pPassLists entry, -1 none
    s32  nFirstMorphGeom;       // 0x10  its morph targets' geoms start here
    s32  nMorphs;               // 0x14  and there are this many
    s32  nFirstMorph;           // 0x18  the first target's number among the skin's morph targets
    u8   unk1C[0x24 - 0x1C];
    u32  uFlags;                // 0x24  SKINGEOM_MORPHED, SKINGEOM_LINKED
    s32  nFirstDrawStart;       // 0x28  its first entry in SkinDesc.pDrawStarts
    s32  nFirstDrawCount;       // 0x2C  its first entry in SkinDesc.pDrawCounts
} SkinGeom;
LAYOUT_ASSERT(SkinGeom, 0x30);

// SkinGeom.uFlags bits.
#define SKINGEOM_MORPHED  2         // it has morph targets
#define SKINGEOM_LINKED   4         // nFirstMorphGeom is a geom, though not of a morph target

// An option of a part's variant: the geoms it shows.
typedef struct SkinOption {
    s32  nGeoms;                // 0x0  entries in SkinDesc.pGeomIndexes from nFirstGeomIndex
    s32  nFirstGeomIndex;       // 0x4
} SkinOption;
LAYOUT_ASSERT(SkinOption, 8);

// A set (Skin.aSets picks a variant and an option of each): a choice of textures.
typedef struct SkinSet {
    u64  uId;                   // 0x00  its name code
    s32  nVariants;             // 0x08  entries in SkinDesc.pSetVariants from nFirstVariant
    s32  nTexIdsPerVariant;     // 0x0C  texture name codes per variant, from nFirstTexId
    s32  nFirstVariant;         // 0x10
    s32  nFirstTexId;           // 0x14  in SkinDesc.pSetTexIds
} SkinSet;
LAYOUT_ASSERT(SkinSet, 0x18);

// One of a set's variants.
typedef struct SkinSetVariant {
    u64  uId;                   // 0x00  its name code
    s32  nOptions;              // 0x08  entries in SkinDesc.pSetOptions from nFirstOption
    s32  nFirstOption;          // 0x0C
    s32  nUVIndex;              // 0x10  which of a material entry's texture scales and offsets this
                                //       variant picks (SkinPart_GetSetVariantUVIndex)
    u8   unk14[4];
} SkinSetVariant;
LAYOUT_ASSERT(SkinSetVariant, 0x18);

// One of a set variant's options.
typedef struct SkinSetOption {
    u64  uId;                   // 0x00  its name code
    f32  mRecolor[3][3];        // 0x08  the option's color matrix, a row per input channel
                                //       (LLDynTex.c recolors the texture with it; the CrAP
                                //       screen reads its rows as RGB colors, 0..1);
                                //       SkinPart_GetSetOptionRecolor gives its address
    s32  nRecolorMode;          // 0x2C  how LLDynTex.c applies it (DynTexRecolorMode)
} SkinSetOption;
LAYOUT_ASSERT(SkinSetOption, 0x30);

// A material (hwsMaterial_Gc.c makes them; HwsRender_DrawGeom sets up GX from one).
typedef struct SkinMaterial {
    TX_STextureGroupTexture* pTex; // 0x00  NULL: drawn untextured
    u8   unk4[4];
    TX_STextureGroup* pBank;    // 0x08  pTex's bank
    SkinUVTransform uvScaleOffset;  // 0x0C  the later passes' texture scale and offset
} SkinMaterial;
LAYOUT_ASSERT(SkinMaterial, 0x1C);

// A block a skin's file carries that no code reads: it is only byte-swapped and copied.
typedef struct SkinBlock {
    u8   aUnread[0x50];
} SkinBlock;
LAYOUT_ASSERT(SkinBlock, 0x50);

// A skin's description (SkinModel.pDesc), as loaded from its file.
typedef struct SkinDesc {
    s32  nVersion;              // 0x000  SKINDESC_VERSION
    s32  nMinorVersion;         // 0x004  SKINDESC_MINOR_VERSION; 0: its material entries have
                                //        the old layout
    s32  nSize;                 // 0x008  its size in bytes, with all its arrays
    u32  uFlags;                // 0x00C  SKINDESC_FIXED_UP
    s32  nMaterials;            // 0x010  entries in pMaterialEntries and pMaterials
    SkinMaterialEntry* pMaterialEntries;    // 0x014
    SkinMaterial* pMaterials;   // 0x018  HwsMaterial_Create allocates them when NULL
    s32  nMaterialIndexes;      // 0x01C
    s32* pMaterialIndexes;      // 0x020  material numbers, one per pass of each geom
    s32  nPassLists;            // 0x024
    SkinPassList* pPassLists;   // 0x028
    s32  nChannels;             // 0x02C  entries in pChannels (an HwsBurn keeps a bit per channel)
    s32  nOverrideChannels;     // 0x030  pChannels up to the last SKINCHANNEL_OVERRIDE one (an
                                //        override table has an entry each)
    SkinChannel* pChannels;     // 0x034
    s32  nChannelIndexes;       // 0x038
    s32* pChannelIndexes;       // 0x03C  channel numbers, -1 none
    s32  nGeoms;                // 0x040  an HwsBurn keeps a bit per entry
    SkinGeom* pGeoms;           // 0x044
    s32  nParts;                // 0x048
    SkinPartDef* pParts;        // 0x04C
    s32  nVariants;             // 0x050
    SkinVariant* pVariants;     // 0x054
    s32  nOptions;              // 0x058
    SkinOption* pOptions;       // 0x05C
    s32  nLinks;                // 0x060
    SkinLink* pLinks;           // 0x064
    s32  nGeomIndexes;          // 0x068
    s32* pGeomIndexes;          // 0x06C  geom numbers, -1 none
    s32  nSets;                 // 0x070
    SkinSet* pSets;             // 0x074
    s32  nSetVariants;          // 0x078
    SkinSetVariant* pSetVariants;   // 0x07C
    s32  nUnreadSetTexIds;      // 0x080  (HwsBurn_BuildDesc clears both)
    u64* pSetTexIds;            // 0x084  texture name codes
    s32  nSetOptions;           // 0x088
    SkinSetOption* pSetOptions; // 0x08C
    s32  nUnreadRecords;        // 0x090
    SkinBlock* pUnreadRecords;  // 0x094
    u8   unk98[4];
    u8*  pUnread;               // 0x09C  an offset made a pointer
    s32  nDrawStarts;           // 0x0A0
    s16* pDrawStarts;           // 0x0A4  per geom and channel of a draw: where the channel's
                                //        indices start
    s32  nDrawCounts;           // 0x0A8
    s16* pDrawCounts;           // 0x0AC  per geom, draw and channel: how many indices it uses
    f32  fPosScale;             // 0x0B0  what the vertex positions are scaled by
    s32  nUVTransforms;         // 0x0B4
    SkinUVTransform* pUVTransforms; // 0x0B8
    u8   unkBC[0x120 - 0xBC];
} SkinDesc;
LAYOUT_ASSERT(SkinDesc, 0x120);

#define SKINDESC_VERSION        8
#define SKINDESC_MINOR_VERSION  1

// SkinDesc.uFlags bits.
#define SKINDESC_FIXED_UP  1        // its offsets are pointers now (SkinPart_FixupDesc)

// A channel of the skin's matrices (SKINCHANNEL_MATRICES): SKN_SetChannelMatrices makes it stand for them
// each frame.
typedef struct SkinMatrixList {
    s32  nChannel;              // 0x0  the channel's number in SkinDesc.pChannels
    s32* pMatrixIndexes;        // 0x4  nMatrices numbers of SkinModel.pMatrixBlends entries
    s16  nMatrices;             // 0x8
    u8   unkA[0x10 - 0xA];
} SkinMatrixList;
LAYOUT_ASSERT(SkinMatrixList, 0x10);

// A matrix a skin's vertices move with, blended from up to three bones'.
typedef struct SkinMatrixBlend {
    s16  nBones;                // 0x00  entries used in aBones and aWeights
    s16  aBones[3];             // 0x02  matrices of Skin.pSkinMatrices it is blended from
    f32  aWeights[3];           // 0x08  and their weights
} SkinMatrixBlend;
LAYOUT_ASSERT(SkinMatrixBlend, 0x14);

// What Skin.pModel points at: a skin's model as its file carries it (SKN_Create copies it):
// its bones, matrix lists and blended matrices, and its description.
typedef struct SkinModel {
    s32  nVersion;              // 0x00  SKINMODEL_VERSION: the file carries a SkinDesc at pDesc
    s32  nUnread1;              // 0x04
    s32  nSize;                 // 0x08  its size in bytes, with all its arrays; in the file, its
                                //       description's too
    s32  nUnreadRecords;        // 0x0C
    u8   unk10[4];
    s32  nBones;                // 0x14  its bones: the bone poses in pPoses, the default world-to-bone
                                //       matrices (Skin.pWorld2Bone), and the first of Skin.pSkinMatrices,
                                //       the skinning matrices handed to the character's model
    s16  nUnread2;              // 0x18  } -1 in a model SKN_FixupModel makes up; not read
    s16  nUnread3;              // 0x1A  }
    s16  nUnread4;              // 0x1C  }
    s16  nUnread5;              // 0x1E  }
    s32  nUnread6;              // 0x20  }
    s32  nUnread7;              // 0x24  }
    s32  nUnread8;              // 0x28  }
    s32  nUnread9;              // 0x2C  }
    u32  uFlags;                // 0x30  SKINMODEL_*
    BonePose* pPoses;           // 0x34  nBones of them, each relative to its parent until
                                //       SKN_InitDefaultPose puts them in model space; handed to the
                                //       character's model (SKEL_SetSkinBonePoses)
    SkinBlock* pUnreadRecord;   // 0x38  one block
    SkinBlock* pUnreadRecords;  // 0x3C  nUnreadRecords of them
    s32  nMatrixLists;          // 0x40  entries in pMatrixLists, and bits in Skin.aMatrixListBits
    SkinMatrixList* pMatrixLists;   // 0x44
    SkinDesc* pDesc;            // 0x48
    u8   unk4C[4];
    s32  nMatrices;             // 0x50  entries in pMatrixBlends, and bits in Skin.aMatrixBits
    SkinMatrixBlend* pMatrixBlends; // 0x54
    u8   unk58[0x140 - 0x58];
} SkinModel;
LAYOUT_ASSERT(SkinModel, 0x140);  // SkinBurn_PackModel copies it whole

#define SKINMODEL_VERSION  4

// SkinModel.uFlags bits.
#define SKINMODEL_DEFAULT_POSE  0x8000      // SKN_InitDefaultPose has put pPoses in model space
#define SKINMODEL_SWAPPED       0x40000002  // both bits: already byte-swapped (SKN_Create)
#define SKINMODEL_FIXED_UP      0x80000000  // its offsets are pointers now (SKN_FixupModel)

// The state of a skin's morph targets (SkinMorph.c).
typedef struct SkinMorphState {
    s32  nMorphs;               // 0x0  its morph targets
    f32* aWeights;              // 0x4  how much each is blended in
    u32* aChanged[2];           // 0x8  per view: a bit per target, set when its weight changes and by
                                //      SkinMorph_UpdateAllTargets, cleared by the view's blend
} SkinMorphState;
LAYOUT_ASSERT(SkinMorphState, 0x10);

// A vertex being blended.
typedef struct SkinMorphVert {
    s32  vPosition[4];          // 0x00  16.16 fixed point
    s32  vNormal[4];            // 0x10  the same
} SkinMorphVert;
LAYOUT_ASSERT(SkinMorphVert, 0x20);

#define SKINMORPH_MAX_VERTS    0x800   // vertices in a morphed channel
#define SKINMORPH_MAX_TARGETS  64      // morph targets added to one channel

// The area SkinMorph.c blends a skin's morph targets in, a channel at a time.
typedef struct SkinMorphWork {
    SkinMorphVert aVerts[SKINMORPH_MAX_VERTS];  // 0x00000  the vertices of the channel being blended
    u8   unk10000[0x18];
    u16  nVerts;                // 0x10018  how many it has
    u8   unk1001A[0x10020 - 0x1001A];
    void* pCurTarget;           // 0x10020  the data of the target to add now
    void* pNextTarget;          // 0x10024  and of the one after it
    SkinChannel* apTargets[SKINMORPH_MAX_TARGETS];  // 0x10028  the targets' channels to add to it
    f32  aTargetWeights[SKINMORPH_MAX_TARGETS];     // 0x10128  and their weights
    SkinDesc* pDesc;            // 0x10228  the skin's description
    s32  nMorphs;               // 0x1022C  entries in aWeights
    f32* aWeights;              // 0x10230  the skin's weights (SkinMorphState.aWeights)
    struct HwsMemBlock* pBlock; // 0x10234  where the blended channels' memory comes from
    struct HwsOverrideTable* pTable;    // 0x10238  where the blended channels go
} SkinMorphWork;
LAYOUT_ASSERT(SkinMorphWork, 0x1023C);

// The four copies a skin keeps of its choices (Skin.aParts, Skin.aSets). A part or set picked goes into all
// four at once or, with SkinPart_SetChangeAllCopies off (the front end, but for a golfer just streamed in),
// into the newest only, from which char.c passes it down copy by copy as its textures load. A whole saved
// look (SkinPart_ApplyBodyChoices, SkinPart_ApplyClubChoices) always goes into all four.
typedef enum SkinChoiceCopy {
    SKINCHOICE_DRAWN = 0,       // what is drawn
    SKINCHOICE_LOADED = 1,      // what the last texture load to finish was for
    SKINCHOICE_LOADING = 2,     // what the last texture load to start is for
    SKINCHOICE_NEWEST = 3,      // the newest choice
    SKINCHOICE_NUM_COPIES = 4
} SkinChoiceCopy;

// A skin (Skin.c): a character's body or one of its clubs.
typedef struct Skin {
    SkinModel* pModel;          // 0x0000
    TSkeletonState pose;              // 0x0004  (Character_SetPreferedPos hands it to SKEL_UpdateState)
    u8   bFootPoints;           // 0x1044  set once Character_SetSkin has filled aFootPoints
    u8   unk1045[3];
    f32  aFootPoints[4][4];     // 0x1048  the four foot test points (Character.aTestPoints 0-3: right
                                //         toe, left toe, right ankle, left ankle), each in its bone's
                                //         frame: through mat44flt_Invert of the bone's matrix
                                //         (Character_SetSkin: SKEL_BONE_RTOE, _LTOE, _RANKL
                                //         and _LANKL)
    f32  (*pWorld2Bone)[4][4];  // 0x1088  the default world-to-bone matrices, one per bone
                                //         (SKEL_SetDefaultWorld2BoneMatrices)
    f32  (*pSkinMatrices)[4][4];    // 0x108C  the bones' skinning matrices, then the blended ones
                                //         (SKEL_SetSkinningMatrices)
    struct HwsMemBlock* pUnusedMemBlock; // 0x1090  freed by SKN_FreeRenderData; set nowhere
    u8   unk1094[0x1098 - 0x1094];
    struct HwsMemBlock* apMemBlock[2];  // 0x1098  per view: the memory block and override table
    struct HwsOverrideTable* apOverride[2]; // 0x10A0  the morph blend uses (SkinMorph_Update;
                                //         SkinPart_BeginDraw's view); Skin.c sets [0]
    SkinChoice* aParts[SKINCHOICE_NUM_COPIES];  // 0x10A8  a choice per SkinDesc.pParts entry, in each copy
    SkinChoice* aSets[SKINCHOICE_NUM_COPIES];   // 0x10B8  the same per SkinDesc.pSets entry
    SkinMorphState* pMorph;     // 0x10C8
    u32* aMatrixBits;           // 0x10CC  a bit per SkinModel.pMatrixBlends blended matrix: the ones Skin.c
                                //         computes (SkinPart_MarkChannelMatrices)
    u32* aMatrixListBits;       // 0x10D0  a bit per SkinModel.pMatrixLists entry: the ones drawn
                                //         (SkinPart_MarkOption marks them, SKN_SetChannelMatrices reads them)
    u32  uFlags;                // 0x10D4  SKIN_CHOICES_CHANGED, SKIN_HAS_RENDER_DATA
    f32  fUnread1;              // 0x10D8  } from the CHR object's header, and 1
    f32  fUnread2;              // 0x10DC  }   (Character_CreateFromMem); not read
    u8   unk10E0[4];
} Skin;
LAYOUT_ASSERT(Skin, 0x10E4);    // SKN_Create allocates and clears one

// Skin.uFlags bits.
#define SKIN_CHOICES_CHANGED  1     // the parts' drawn choices may have changed: SkinPart_UpdateMarks
                                    // has to work out its marks again
#define SKIN_HAS_RENDER_DATA  2     // it has what posing and drawing it needs: SKN_AllocRenderData
                                    // sets it, SKN_FreeRenderData clears it

// hwsOverride_Gc.c: a block of memory handed out in pieces from its start (HwsMemBlock_Alloc), for the
// data that replaces a skin's channels.
typedef struct HwsMemBlock {
    s32  nSize;                 // 0x0  in bytes, without this header
    s32  nUsed;                 // 0x4  the bytes handed out
    u8*  pData;                 // 0x8  the memory, right after this header
    u8   unkC[4];
} HwsMemBlock;
LAYOUT_ASSERT(HwsMemBlock, 0x10);

// The data that replaces a skin description's channels, such as their morphed vertices. The renderer
// draws with the table HwsRender_SetOverrideTable gave it, and a burn copies the one
// HwsBurn_SetOverrideTable gave it.
typedef struct HwsOverrideTable {
    SkinDesc* pDesc;            // 0x0
    s32  nChannels;             // 0x4  entries in apChannelData: pDesc's first channels
    void** apChannelData;       // 0x8  NULL: the channel's own data; right after this header
} HwsOverrideTable;
LAYOUT_ASSERT(HwsOverrideTable, 0xC);

// The renderer's pointers to the data of the channels it draws from: HwsRender_DrawGeom fills them
// for each strip (HwsRender_SetChannelDataRefs, by the channels' flags) and HwsRender_DrawStrip draws it.
typedef struct SkinChannelRefs {
    u16  nFirstIndex;           // 0x00  } the strip: nIndexes of pIndexes from nFirstIndex on
    u16  nIndexes;              // 0x02  }
    u16* pIndexes;              // 0x04  }
    s32  nUnreadMatrices;       // 0x08
    f32  (*pMatrices)[4][4];    // 0x0C  the vertices' matrices
    s32  nVerts;                // 0x10
    SkinVert* pVerts;           // 0x14  nVerts of them, then nVerts normals (four s8 each)
    s32  nUnreadTexCoords;      // 0x18
    void* pTexCoords;           // 0x1C  pairs of s16
    f32  fPosScale;             // 0x20  SkinDesc.fPosScale
} SkinChannelRefs;
LAYOUT_ASSERT(SkinChannelRefs, 0x24);

// The renderer's channel pointers (HwsRender_ResetDrawState sets them up).
typedef struct HwsDrawState {
    SkinChannelRefs aRefs[2];   // 0x00
    SkinChannelRefs* pRefs;     // 0x48  the one in use: always the first
    SkinChannelRefs* pOtherRefs;    // 0x4C  the second; not read
    s32  nUnread;               // 0x50  cleared by HwsRender_End
} HwsDrawState;
LAYOUT_ASSERT(HwsDrawState, 0x54);

// The GameCube skin renderer's state (hwsRender_Gc.c).
typedef struct HwsRenderState {
    SkinDesc* pDesc;            // 0x00  the description being drawn (HwsRender_SetDesc)
    s32  nUnread1;              // 0x04  } set to 0 by HwsRender_ResetState; not read
    s32  nUnread2;              // 0x08  }
    HwsOverrideTable* pOverride;    // 0x0C  channels to draw with other data (HwsRender_SetOverrideTable)
    HwsDrawState draw;          // 0x10
} HwsRenderState;
LAYOUT_ASSERT(HwsRenderState, 0x64);

// The sliders of CharSliders.c. A slider's value runs 0..1. It scales bones and weights the skin's
// morph targets, each over a range of the value.

#define CHARSLIDER_RANGEEFFECT_LOW   1      // raises the low end of the other slider's travel
#define CHARSLIDER_RANGEEFFECT_HIGH  2      // meant for the high end, but changes nothing: that end is
                                            // already at its limit, 1

// A slider whose travel another one changes while that one is between fStart and fEnd (either can be
// the greater).
typedef struct CharSlider_RangeEffect_t {
    s32  nSliderId;             // 0x00  the slider changed
    u32  uFlags;                // 0x04  CHARSLIDER_RANGEEFFECT_*
    f32  fStart;                // 0x08
    f32  fEnd;                  // 0x0C
    u8   unk10[0x18 - 0x10];
} CharSlider_RangeEffect_t;
LAYOUT_ASSERT(CharSlider_RangeEffect_t, 0x18);

// A slider's partner: the two values, as a 2-D vector, can't be longer than fMaxLength.
typedef struct CharSlider_PairedTo_t {
    s32  nSliderId;             // 0x0
    f32  fMaxLength;            // 0x4
} CharSlider_PairedTo_t;
LAYOUT_ASSERT(CharSlider_PairedTo_t, 0x8);

// A bone a slider scales.
typedef struct CharSlider_BoneDef_t {
    u64  uId;                   // 0x00  TBone.uId
    f32  fMinScale;             // 0x08  the scale at the range's start
    f32  fMaxScale;             // 0x0C  and at its end
    u32  uAxes;                 // 0x10  SKEL_SCALE_*
    u8   unk14[4];
} CharSlider_BoneDef_t;
LAYOUT_ASSERT(CharSlider_BoneDef_t, 0x18);

// A part of a slider's travel, up to but not including fEnd, and the bones it scales there.
typedef struct CharSlider_BoneRange_t {
    f32  fStart;                // 0x0
    f32  fEnd;                  // 0x4
    s32  nBones;                // 0x8
    CharSlider_BoneDef_t* pBones;   // 0xC
} CharSlider_BoneRange_t;
LAYOUT_ASSERT(CharSlider_BoneRange_t, 0x10);

// A morph target a slider weights.
typedef struct CharSlider_MorphScaleDef_t {
    u64  uId;                   // 0x00  one of CharSlider_SliderDefinitions_t.pMorphIds
    f32  fMinWeight;            // 0x08  the weight at the range's start
    f32  fMaxWeight;            // 0x0C  and at its end
} CharSlider_MorphScaleDef_t;
LAYOUT_ASSERT(CharSlider_MorphScaleDef_t, 0x10);

// The same as CharSlider_BoneRange_t, for morph targets.
typedef struct CharSlider_MorphScaleRange_t {
    f32  fStart;                // 0x0
    f32  fEnd;                  // 0x4
    s32  nMorphs;               // 0x8
    CharSlider_MorphScaleDef_t* pMorphs;    // 0xC
} CharSlider_MorphScaleRange_t;
LAYOUT_ASSERT(CharSlider_MorphScaleRange_t, 0x10);

// What one slider does.
typedef struct CharSlider_SliderGroup_t {
    s32  nId;                   // 0x00  its entry in SkinChoices.aSliders
    s32  nEffects;              // 0x04
    CharSlider_RangeEffect_t* pEffects;         // 0x08
    s32  nPairs;                // 0x0C
    CharSlider_PairedTo_t* pPairs;              // 0x10
    s32  nBoneRanges;           // 0x14
    CharSlider_BoneRange_t* pBoneRanges;        // 0x18
    s32  nMorphRanges;          // 0x1C
    CharSlider_MorphScaleRange_t* pMorphRanges; // 0x20
    u8   unk24[4];
} CharSlider_SliderGroup_t;
LAYOUT_ASSERT(CharSlider_SliderGroup_t, 0x28);

// Where one slider stands.
typedef struct CharSlider_GameSettings_t {
    f32  fLow;                  // 0x0  } its travel: 0..1, until other sliders raise fLow
    f32  fHigh;                 // 0x4  }
    f32  fValue;                // 0x8
    u8   bFixed;                // 0xC  a partner can't scale it down; always 0
    u8   unkD[3];
} CharSlider_GameSettings_t;
LAYOUT_ASSERT(CharSlider_GameSettings_t, 0x10);

// A character's sliders (Character.pSliderDefs).
typedef struct CharSlider_SliderDefinitions_t {
    s32  nSliders;              // 0x00
    CharSlider_SliderGroup_t* pGroups;          // 0x04  } one per slider
    CharSlider_GameSettings_t* pSettings;       // 0x08  }
    s32  nMorphs;               // 0x0C
    u64* pMorphIds;             // 0x10  the ids of the skin's morph targets, in the skin's order
} CharSlider_SliderDefinitions_t;
LAYOUT_ASSERT(CharSlider_SliderDefinitions_t, 0x14);

// What the iterators below start with: the function that steps them, and what they are at. An
// iterator is built in a buffer of the caller's.
typedef struct SkinIter {
    void (**ppfnNext)(struct SkinIter* pIter);  // 0x0  one of gSkinChannelIterFuncs, gSkinGeomIterFuncs,
                                //      gSkinOptionChannelIterFuncs
    u8   bValid;                // 0x4  0: past the end
    u8   unk5[3];
    void* pCur;                 // 0x8  the SkinChannel it is at (the SkinGeom with gSkinGeomIterFuncs)
    s32  nCur;                  // 0xC  and its number
} SkinIter;
LAYOUT_ASSERT(SkinIter, 0x10);

// Goes over the channels a geom lists (SkinChannelIter_Init).
typedef struct SkinChannelIter {
    SkinIter iter;              // 0x00
    SkinDesc* pDesc;            // 0x10
    SkinGeom* pGeom;            // 0x14
    s32  nCount;                // 0x18  the channels of its passes added up (1 without a pass list)
    s32  nStep;                 // 0x1C  -1 before the first step
} SkinChannelIter;
LAYOUT_ASSERT(SkinChannelIter, 0x20);

// Goes over an option's geoms (SkinGeomIter_Init) or over the channels of all of them
// (SkinOptionChannelIter_Init).
typedef struct SkinOptionIter {
    SkinIter iter;              // 0x00
    SkinDesc* pDesc;            // 0x10
    SkinOption* pOption;        // 0x14
    s32  nStep;                 // 0x18  -1 before the first step
    SkinIter* pChannelIter;     // 0x1C  the current geom's iterator, or NULL (always NULL when
                                //       it goes over geoms)
    SkinChannelIter channelIter;    // 0x20  what pChannelIter points at
} SkinOptionIter;
LAYOUT_ASSERT(SkinOptionIter, 0x40);

// hwsBurn.c's state for one SkinDesc (HwsBurn_Create makes it, HwsBurn_Destroy frees it): what the
// burnt description keeps of each of its arrays, as a bit per entry, a list of the kept entries
// and each entry's new number.
typedef struct HwsBurn {
    SkinDesc* pDesc;            // 0x00
    HwsOverrideTable* pOverride; // 0x04  channel data used instead of the description's
                                 //       (HwsBurn_SetOverrideTable)
    s32  nParts;                // 0x08  pDesc->nParts
    s32* aVariants;             // 0x0C  per part: its variant, -1 all (HwsBurn_SetPartVariant)
    s32* aOptions;              // 0x10  per part: its option, -1 all (HwsBurn_SetPartOption)
    u8   unk14[4];
    s32  nMorphs;               // 0x18  SkinMorph_GetNumTargets(pDesc)
    s32* aDroppedMorphs;        // 0x1C  per morph target: leave it out (HwsBurn_DropMorphTarget)
    s32  nChannels;             // 0x20  pDesc->nChannels
    s32  nKeptChannels;         // 0x24
    u32* aKeptChannelBits;      // 0x28
    s32* aKeptChannels;         // 0x2C
    s32* aNewChannelNumbers;    // 0x30
    s32  nGeoms;                // 0x34  pDesc->nGeoms
    s32  nKeptGeoms;            // 0x38
    u32* aUsedGeomBits;         // 0x3C  the geoms that keep their channels
    u32* aKeptGeomBits;         // 0x40  those that stay, with or without them
    s32* aKeptGeoms;            // 0x44
    s32* aNewGeomNumbers;       // 0x48
    s32  nChannelIndexes;       // 0x4C  pDesc->nChannelIndexes
    s32  nKeptChannelIndexes;   // 0x50
    u32* aKeptChannelIndexBits; // 0x54
    s32* aKeptChannelIndexes;   // 0x58
    s32* aNewChannelIndexNumbers; // 0x5C
    s32  nMaterials;            // 0x60  pDesc->nMaterials
    SkinMaterialEntry* aMaterialEntries;    // 0x64  a copy of pDesc's (HwsBurn_PrepareMaterials)
    void (*pfnMaterialCallback)(Skin* pSkin, SkinMaterialEntry* pEntry); // 0x68  } called on each of
    Skin* pSkin;                // 0x6C  } them with pSkin (HwsBurn_SetMaterialCallback)
    s32  nSetOptions;           // 0x70  pDesc->nSetOptions
    s32  nKeptSetOptions;       // 0x74
    u32* aKeptSetOptionBits;    // 0x78  the ones aMaterialEntries uses
    s32* aKeptSetOptions;       // 0x7C
    s32* aNewSetOptionNumbers;  // 0x80
} HwsBurn;
LAYOUT_ASSERT(HwsBurn, 0x84);

// What the channel iterators start from: a description and an entry of it, a SkinDesc.pOptions entry
// (an option; SkinOptionChannelIter_Init, SkinGeomIter_Init) or a SkinDesc.pGeoms entry
// (SkinChannelIter_Init).
typedef struct SkinIterArgs {
    SkinDesc* pDesc;            // 0x0
    s32  nEntry;                // 0x4
} SkinIterArgs;
LAYOUT_ASSERT(SkinIterArgs, 8);

// A texture on the lists SkinPart_ListChosenTextures and SkinPart_ListAllTextures build, each name once.
typedef struct SkinListEntry {
    u64  uId;                   // 0x0  its name code
    f32  (*pRecolor)[3];        // 0x8  the color matrix to recolor it with (SkinSetOption.mRecolor), or NULL
    s32  nRecolorMode;          // 0xC  how (DynTexRecolorMode); not set without a matrix
} SkinListEntry;
LAYOUT_ASSERT(SkinListEntry, 0x10);

// An 8-byte record Character_CreateClubSkinSet makes for each skin of a CharSkinSet
// (CharSkinRef_Init fills it).
typedef struct CharSkinRef {
    s32  nUnreadSize;           // 0x0  the struct's size, 8; not read
    Skin* pSkin;                // 0x4
} CharSkinRef;
LAYOUT_ASSERT(CharSkinRef, 8);

// What Character.pClubSet points at: the golfer's clubs, made from the 'CLB ' object
// (Character_CreateClubSkinSet), one entry per club class: Drivers, Fairwaywoods, Putters, 3Irons, 7Irons,
// Wedges (char.c gClubPartNames).
typedef struct CharSkinSet {
    s32  nUnread;               // 0x00  set to 0 by Character_CreateClubSkinSet; not read
    u8   unk4[4];
    s32  nCount;                // 0x08  how many club classes the 'CLB ' object holds
    f32  aHeadHeights[CLUBCLASS_NUM];   // 0x0C  per club class: the head bone's height (Character_SelectClub)
    Skin* apSkins[CLUBCLASS_NUM];       // 0x24  per club class: its skin (SkinPart.c picks its parts, sets)
    f32  aClubPoints[CLUBCLASS_NUM][4]; // 0x3C  per club class: a point on the club, through the club bone's
                                //       matrix (SKEL_BONE_IGDRIVER; Character_UpdateTestPoints:
                                //       aTestPoints[4])
    CharSkinRef* apSkinRefs[CLUBCLASS_NUM]; // 0x9C  freed with CharSkinRef_Free (Character_FreeClubSkinSets)
} CharSkinSet;
LAYOUT_ASSERT(CharSkinSet, 0xB4);

// The characters' dynamic texture pool (gCharDynTexPool): entries characters take
// (CharacterTex_TakePoolEntries) and give back (CharacterTex_ReleasePoolEntries), and the
// character whose textures are being loaded.
typedef struct CharPoolEntry {
    struct DynTexGroupT* pDynTex;   // 0x0  a dynamic texture group (LLDynTex.c)
    u8    bUsed;                // 0x4  taken by a character
    u8    unk5[3];
} CharPoolEntry;

typedef struct CharPool {
    CharPoolEntry aEntries[6];  // 0x00  the first nEntries are made (CharacterTex_Init)
    Character* pLoadingChar;    // 0x30  the character queued for a texture load, NULL when none
                                //       (Character_AddTextureLoadRequest; cleared at its end)
    u8    unk34[4];
    s32   nEntries;             // 0x38  entries of aEntries in use (2)
} CharPool;
LAYOUT_ASSERT(CharPool, 0x3C);

extern f32        gCharCoveringNormal[4];      // } the two ground normals Character_GetTerrainHeightAndNormal
extern f32        gCharSupportingNormal[4];      // } reads (the coveringNormal / supportingNormal of
                                               //   Ter_GetEnclosingGroundData)
extern CharPool   gCharDynTexPool;
extern Character* gCharacters[5];     // the characters made so far (Character_Add)
extern s32        gNumCharacters;         // how many
extern s32        gCharTexStreamedPlayer;         // the player Character_PrepareForRendering last marked (-1 at start)
extern s32        gShotKindClipKeys[SHOT_TYPES_MAX_e]; // the clip key for each shot kind
                                            // (Character_SelectGameShotType)
extern s32        gMaxBlendClips;         // set to 6 (4 in split screen) by Character_InitIG, 3 by Character_InitFE
extern CharSkinSet* gClubSkinSets[2];   // what Character_CreateClubSkinSet makes of the 'CLB ' object: one, or one per
                                        // view in split screen (Character.pClubSet;
                                        // Character_FreeClubSkinSets frees them)

// ---- making a skin, posing it and freeing it (Skin.c) ----
Skin* SKN_Create(u8* pData, u8 bHighMem);               // from its file
s32   SKN_AllocRenderData(Skin* pSkin, u8 bInitParts);  // what posing and drawing it needs
s32   SKN_FreeRenderData(Skin* pSkin);
void  SKN_Init_Empty(int nUnused);
void  SKN_Shutdown(void);
void  SKN_BeginFrame(void);
void  SKN_BuildMatrices(Skin* pSkin, TSkeleton* pCharModel, int skelOffset, int skelOffsetStart, int nView);
void  SKN_SetChannelMatrices(Skin* pSkin, int nView);
void  SKN_InitDefaultPose(Skin* pSkin, TSkeleton* pSkeleton, int skelOffset, int skelOffsetStart);
void  SKN_ApplyPoseMorphWeights(Skin* pSkin, TSkeletonState* pPose);
void  SKN_Free(Skin* pSKN);

// ---- posing and drawing the characters (CharRend.c) ----
void  CharacterRender_SetCurrentBuffer(s32 iOBFBuffer_p);
void  CharacterRender_StartNewFrame(void);
void  CharacterRender_RenderSetup(u32 flags);
void  CharacterRender_PreRender(Character* pCharacter, u32 flags);
void  CharacterRender_Render(Character* pCharacter, u32 flags);    // SKIN_DRAW_*
void  CharacterRender_DrawParts(Character* pChar);      // all but the shadow, with its club's
void  CharacterRender_DrawClubParts(Character* pChar);
void  CharacterRender_InitModule(void);                 // the bone lines' mesh objects
void  CharacterRender_CloseModule(void);
void  CharacterRender_DrawBoneLines(int nView);

// CharRend.c's render wrappers: the viewport, and the lights an environment lights the scene with.
void  RC_ApplyCurrentViewport(void);                    // draw to the current render context's viewport
void  LI_vApplyLightingEnvironment(struct LI_SLightingEnvironment* spLightingEnvironment_p);

// CharacterRender_Render's flags.
#define SKIN_DRAW_SHADOW       2        // only the "shadow" parts
#define SKIN_DRAW_LIGHT_SET_3  4        // lit by LF_ENV_DEFAULT, not by the course's lighting;
                                        // Character_RenderAll then draws golfers only

// CharacterRender_DrawBoneLine's lines: per view a mesh object and three vertices' positions, texture
// coordinates, colors and indices (the last two vertices are the same point).
typedef struct CharBoneLines {
    ShaderObject aMesh[VIEWCONTROLLER_NUM_COURSE_VIEWS];       // 0x00
    f32  aPositions[VIEWCONTROLLER_NUM_COURSE_VIEWS][3][3];    // 0x50
    f32  aUVs[VIEWCONTROLLER_NUM_COURSE_VIEWS][3][2];          // 0x98
    u8   aColors[VIEWCONTROLLER_NUM_COURSE_VIEWS][3][4];       // 0xC8
    u16  aIndices[VIEWCONTROLLER_NUM_COURSE_VIEWS][3];         // 0xE0
    u8   unkEC[4];
} CharBoneLines;
LAYOUT_ASSERT(CharBoneLines, 0xF0);
extern CharBoneLines gCharRendBoneLines;

// A buffer SKN_Shutdown frees; nothing allocates it, and its two counts are only ever cleared.
extern void* gpSkinFrameBuffer;
extern s32   gSkinFrameBufferUsed;
extern s32   gSkinFrameBufferSize;

// ---- choosing a skin's parts and sets, and drawing them (SkinPart.c) ----
// SkinPart_ChooseBodyPartVariantByName is in character.h.
void  SkinPart_ApplyBodyChoices(Character* pChar, SkinChoices* pChoices);
void  SkinPart_ApplyClubChoices(Character* pChar, SkinChoices* pChoices);
void  SkinPart_BurnBodySkin(Character* pChar);
void  SkinPart_ChooseBodySetByName(Character* pChar, char* pSet, char* pVariant, char* pOption);
void  SkinPart_ChooseClubPartVariant(Character* pChar, int nClubClass, u64 uPart, u64 uVariant);
void  SkinPart_ChooseClubSet(Character* pChar, int nClubClass, u64 uSet, u64 uVariant, u64 uOption);
void  SkinPart_SetClubsLeftHanded(Character* pChar, u8 bOn);
void  SkinPart_ChooseBodySet(Character* pChar, int nSet, int nVariant, int nOption);
void  SkinPart_Init(void);
void  SkinPart_Shutdown_Empty(void);

s32   SkinPart_GetNumParts(Skin* pSkin);
void  SkinPart_ChoosePartVariant(Skin* pSkin, int nPart, int nVariant);
s32   SkinPart_GetPartVariant(Skin* pSkin, int nPart, int nCopy);   // nCopy: a SkinChoiceCopy
s32   SkinPart_GetPartOption(Skin* pSkin, int nPart, int nCopy);
u64   SkinPart_GetPartId(Skin* pSkin, int nPart);
s32   SkinPart_GetNumSets(Skin* pSkin);
void  SkinPart_ChooseSet(Skin* pSkin, int nSet, int nVariant, int nOption);
f32 (*SkinPart_GetSetOptionRecolor(Skin* pSkin, int nSet, int nVariant, int nOption))[3];

void  SkinPart_AllocChoices(Skin* pSkin);
void  SkinPart_FreeChoices(Skin* pSkin);
s32   SkinPart_GetMaxOptionsSize(Skin* pSkin);
void  SkinPart_MarkAllOptions(Skin* pSkin);
void  SkinPart_UpdateMarks(Skin* pSkin);        // which matrices and matrix lists the choices use

// Each answers -1 when there is none; SkinPart_FindSetOption 0 for a set or variant out of range.
s32   SkinPart_FindPart(Skin* pSkin, u64 uId);
s32   SkinPart_FindPartByName(Skin* pSkin, const char* pName);
s32   SkinPart_FindPartVariant(Skin* pSkin, int nPart, u64 uId);
s32   SkinPart_FindSet(Skin* pSkin, u64 uId);
s32   SkinPart_FindSetByName(Skin* pSkin, const char* pName);
s32   SkinPart_FindSetVariant(Skin* pSkin, int nSet, u64 uId);
s32   SkinPart_FindSetVariantByName(Skin* pSkin, int nSet, const char* pName);
s32   SkinPart_FindSetOption(Skin* pSkin, int nSet, int nVariant, u64 uId);

void  SkinPart_BeginDraw(Skin* pSkin, int nView);
void  SkinPart_DrawPart(Skin* pSkin, int nPart, int nView);
void  SkinPart_EndDraw(Skin* pSkin);
void  SkinPart_InitSkin_Empty(Skin* pSkin);
void  SkinPart_ShutdownSkin_Empty(Skin* pSkin);
void  SkinPart_UpdateSkin_Empty(Skin* pSkin, int nView);

void  SkinPart_SetupMaterials(Skin* pSkin, struct DynTexGroupT* pDynTex);
s32   SkinPart_ApplySetsToMaterialEntry(Skin* pSkin, SkinMaterialEntry* pEntry, f32 (**ppRecolor)[3],
                                        s32* pnRecolorMode, int nCopy);
s32   SkinPart_ListAllTextures(Skin** apSkins, int nSkins, SkinListEntry** ppList);
void  SkinPart_DropUnusedTextures(Skin** apSkins, int nSkins, struct DynTexGroupT* pDynTex);
void  SkinPart_QueueMissingTextures(Skin** apSkins, int nSkins, struct DynTexGroupT* pDynTex,
                                    u64* aAllOptionParts, int nAllOptionParts);
void  SkinPart_DropSetVariantTextures(Skin* pSkin, int nSet, int nVariant, int nOption,
                                      struct DynTexGroupT* pDynTex);
void  SkinPart_CopyChoices(Skin* pSkin, int nFrom, int nTo);
void  SkinPart_SetChangeAllCopies(u8 bAll);
u8    SkinPart_GetChangeAllCopies(void);
void  SkinPart_InitTextures_Empty(Skin* pSkin, TX_STextureGroup* pBank, int nUnused1, int nUnused2);

u8    SkinIter_IsValid(SkinIter* pIter);
void  SkinIter_Next(SkinIter* pIter);
SkinChannel* SkinIter_GetChannel(SkinIter* pIter);
s32   SkinIter_GetIndex(SkinIter* pIter);

void  SkinPart_FixupDesc(SkinDesc* pDesc);      // offsets to pointers
s32   SkinPart_FindDescPart(SkinDesc* pDesc, u64 uId);

// CharSliders.c: the sliders that shape the body and face.
void  CharSlider_UpdateCharacterBasedOnSliderValues(CharSlider_SliderDefinitions_t* pSliderDefs,
                                                    TSkeleton* pModel, Skin* pSkin, int numSliders,
                                                    s8* sliderValues, struct TSKABlendData* pNode);
void  CharSlider_Free(CharSlider_SliderDefinitions_t* pDefs);
CharSlider_SliderDefinitions_t* CharSlider_CreateDefinitionsFromMem(u8** pData);

// ---- the GameCube skin renderer (hwsRender_Gc.c) ----
// The iterators take their steps with SkinIter_Next (the _Init functions take the first) and are
// built in the caller's buffer pBuf.
SkinIter* SkinChannelIter_Init(void* pBuf, SkinIterArgs* pArgs);       // a geom's channels
void  SkinChannelIter_Shutdown(SkinIter* pIter);
SkinIter* SkinGeomIter_Init(void* pBuf, SkinIterArgs* pArgs);      // an option's geoms
void  SkinGeomIter_Shutdown(SkinIter* pIter);
SkinIter* SkinOptionChannelIter_Init(void* pBuf, SkinIterArgs* pArgs); // the channels of all of them
void  SkinOptionChannelIter_Shutdown(SkinIter* pIter);

u8    HwsRender_IsGrassAllowed(void);           // may the grass be drawn with this many players
u8    HwsRender_IsMorphAnimAllowed(void);       // and the morph animations
void  HwsRender_InitHole(void);
void  HwsRender_ShutdownHole(void);
void  HwsRender_AllocVertexBuffer(int bLarge);
void  HwsRender_FreeVertexBuffer(void);
void  HwsRender_Begin(int nUnused);             // around drawing a skin, with the next three
void  HwsRender_End(void);
void  HwsRender_SetDesc(SkinDesc* pDesc);
void  HwsRender_SetOverrideTable(HwsOverrideTable* pTable);
void  HwsRender_DrawOption(int nPart, int nVariant, int nOption);

// SkinMorph.c: a skin's morph targets.
s32   SkinMorph_GetNumTargets(SkinDesc* pDesc);
void  SkinMorph_SetTargetWeight(Skin* pSkin, s32 iTarget, f32 fWeight);
void  SkinMorph_CreateBlended(Skin* pSkin, HwsMemBlock** ppBlock, HwsOverrideTable** ppTable);
void  SkinMorph_Create(Skin* pSkin);
void  SkinMorph_Destroy(Skin* pSkin);
void  SkinMorph_Update(Skin* pSkin, int nView);     // blends the changed ones
void  SkinMorph_UpdateAllTargets(Skin* pSkin);      // marks every one changed
s32   SkinMorph_GetBlendSize(Skin* pSkin);
void  SkinMorph_FreeBlended(Skin* pSkin, HwsMemBlock* pBlock, HwsOverrideTable* pTable);

// hwsMaterial_Gc.c: a skin description's materials.
void  HwsMaterial_SetupMaterial(SkinMaterialEntry* pEntry, SkinMaterial* pMaterial, TX_STextureGroup* pBank);
void  HwsMaterial_Create(SkinDesc* pDesc);
void  HwsMaterial_Destroy(SkinDesc* pDesc);

// hwsOverride_Gc.c: a table of replaced channels for a skin description, and memory for their data.
HwsMemBlock* HwsMemBlock_CreateLow(SkinDesc* pDesc, s32 nSize);     // in MEMTYPE_LOW memory
HwsMemBlock* HwsMemBlock_CreateHigh(SkinDesc* pDesc, s32 nSize);    // in MEMTYPE_HIGH memory
void  HwsMemBlock_Destroy(HwsMemBlock* pBlock);
HwsOverrideTable* HwsOverrideTable_CreateLow(SkinDesc* pDesc, s32 nChannels);
HwsOverrideTable* HwsOverrideTable_CreateHigh(SkinDesc* pDesc, s32 nChannels);
void  HwsOverrideTable_Destroy(HwsOverrideTable* pTable);
void  HwsOverrideTable_SetChannel(HwsOverrideTable* pTable, int nChannel, void* pData);
void* HwsOverrideTable_AllocChannel(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int nChannel,
                                    u8 bKeep);

// hwsBurn.c: makes a new skin description with only what the chosen look needs.
HwsBurn* HwsBurn_Create(SkinDesc* pDesc);
void  HwsBurn_Destroy(HwsBurn* pBurn);
void  HwsBurn_SetMaterialCallback(HwsBurn* pBurn,
                                  void (*pfnCallback)(Skin* pSkin, SkinMaterialEntry* pEntry), Skin* pSkin);
void  HwsBurn_SetPartVariant(HwsBurn* pBurn, int nPart, s32 nVariant);
void  HwsBurn_SetPartOption(HwsBurn* pBurn, int nPart, s32 nOption);
void  HwsBurn_SetOverrideTable(HwsBurn* pBurn, HwsOverrideTable* pTable);
void  HwsBurn_DropMorphTarget(HwsBurn* pBurn, int nMorph);
SkinDesc* HwsBurn_Burn(HwsBurn* pBurn);

// SkinBurn.c: shrinks a skin to the look chosen for it.
void  SkinBurn_BurnSkin(Skin* pSkin, s32* aAllVariantParts, s32* aKeptMorphs);

// Bit n of a bit array of 32-bit words: test, set, clear.
void  BitArray_FillArray(u32* aBits, u32 nBits);  // sets every bit of a bit array
void  BitArray_ClearArray(u32* aBits, u32 nBits);  // clears a bit array
u8    BitArray_TestBit(u32* aBits, u32 n);
void  BitArray_SetBit(u32* aBits, u32 n);
void  BitArray_MergeArrayWithAnd(u32* aA, u32* aB, u32* aOut, u32 nBits);  // the bits set in both
void  BitArray_ClearBit(u32* aBits, u32 n);
u8    BitArray_Intersects(u32* aA, u32* aB, u32 nBits);  // two bit arrays share a set bit

// 4-vectors (the quaternion copy, Quat_Copy, is in character.h).
void  Vec4_CopyPoint(f32* pSrc, f32* pDst);  // a point to a 4-vector with w = 1

#endif
