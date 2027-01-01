// charstate.h: what char.c keeps beyond the character object in character.h: its globals and the
// small helpers it defines that other code also calls (the bit-array helpers, the vector copies).

#ifndef CHARSTATE_H
#define CHARSTATE_H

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
    s32  nFirst;                // 0xC  its first variant in SkinDesc.pVariants
} SkinPartDef;
LAYOUT_ASSERT(SkinPartDef, 0x10);

// A variant of a part, such as "GloveOn" or "GloveOff".
typedef struct SkinVariant {
    u64  uId;                   // 0x00  its name code
    s32  nOptions;              // 0x08  a part's option must be below it (SkinPart_ChoosePartOption)
    s32  nFirstOption;          // 0x0C  its first entry in SkinDesc.pOptions (SkinPart_GetMaxPartOptionSize)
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

// A texture's scale (x, y) and offset (x, y): an entry of SkinDesc.pUVTransforms, a material entry's
// (SkinPart_ApplySetsToMaterialEntry picks it) and a material's copy of it, which fn_80112DD8 draws
// with.
typedef struct SkinUVTransform {
    f32  aScalesAndOffsets[4];  // 0x0  x scale, y scale, x offset, y offset
} SkinUVTransform;
LAYOUT_ASSERT(SkinUVTransform, 0x10);

// A material's entry in its skin's description (SkinDesc.pMaterialEntries), copied and patched by
// SkinPart_ApplySetsToMaterialEntry; HwsMaterial_SetupMaterial makes the material from it.
typedef struct SkinMaterialEntry {
    u64  uId;                   // 0x00  its texture's name code
    u32  uFlags;                // 0x08  SKINMATERIALENTRY_*
    u32  uUnread1;              // 0x0C  not read
    u32  uUnread2;              // 0x10  not read
    s16  nUnread3;              // 0x14  not read
    s16  nUVTransforms;         // 0x16  entries of SkinDesc.pUVTransforms from nFirstUVTransform
    s32  nSetOption;            // 0x18  an entry of SkinDesc.pSetOptions, -1 none
    s32  nFirstUVTransform;     // 0x1C
    SkinUVTransform uvScaleOffset;   // 0x20
} SkinMaterialEntry;
LAYOUT_ASSERT(SkinMaterialEntry, 0x30);

// SkinMaterialEntry.uFlags bits.
#define SKINMATERIALENTRY_UNTEXTURED   1    // no texture: its material draws untextured, and the skin's
                                            // texture lists leave it out
#define SKINMATERIALENTRY_UV_FROM_SETS 2    // SkinPart_ApplySetsToMaterialEntry takes uvScaleOffset from
                                            // SkinDesc.pUVTransforms, at the chosen set variant's UV index

// A SkinMaterialEntry as descriptions of version 8, minor version 0, store it: nUnread3 and
// nUVTransforms are s32s (SKN_SwapDesc converts it).
typedef struct SkinOldMaterialEntry {
    u64  uId;                   // 0x00
    u32  uFlags;                // 0x08
    u32  uUnread1;              // 0x0C  not read
    s32  nUnread3;              // 0x10  not read
    u32  uUnread2;              // 0x14  not read
    s32  nUVTransforms;         // 0x18  entries of SkinDesc.pUVTransforms from nFirstUVTransform
    s32  nFirstUVTransform;     // 0x1C
    SkinUVTransform uvScaleOffset;   // 0x20
} SkinOldMaterialEntry;
LAYOUT_ASSERT(SkinOldMaterialEntry, 0x30);

// A vertex's position and matrix (SkinChannel.pData; SkinMorph_UnpackVerts reads the four s16 as one).
typedef struct SkinVertPos {
    s16  aPos[3];               // 0x0  its x, y, z
    s16  nMatrix;               // 0x6  its matrix in Skin.pSkinMtx (and its bit in Skin.aMtxBits)
} SkinVertPos;
LAYOUT_ASSERT(SkinVertPos, 8);

// A channel of a skin's data (SkinDesc.pChannels): vertices, texture coordinates, indexes or matrices,
// by uFlags.
typedef struct SkinChannel {
    SkinVertPos* pData;         // 0x0  the channel's data; SkinVertPos for vertices (flags 0x10 or 0x20),
                                //      followed by their normals
    s32  nSize;                 // 0x4
    s32  nItems;                // 0x8  vertices, texture coordinates, indexes or matrices in pData
    u32  uFlags;                // 0xC  1 and 0x10: vertices; 1 and 0x40: texture coordinates, after the
                                //      vertices when 0x10 is set too; 2: indexes; 0x200000: matrices
                                //      (fn_801136C4); 0x100000: an override table replaces pData;
                                //      SKINCHANNEL_OWN_DATA
} SkinChannel;
LAYOUT_ASSERT(SkinChannel, 0x10);

// SkinChannel.uFlags bits.
#define SKINCHANNEL_OWN_DATA  0x400000     // the channel owns pData: SKN_FreeDescMeshBits frees it, and
                                        // HwsBurn_ListMeshes leaves its bytes out of a burn's size;
                                        // no code sets it

// A pass of a SkinPassList.
typedef struct SkinPass {
    s8   unk0;                  // 0x0
    s8   nChannels;             // 0x1  how many of the geom's channels each of its draws uses
} SkinPass;

// The passes a geom is drawn in, each with its own material (fn_80112DD8).
typedef struct SkinPassList {
    s32  nPasses;               // 0x00  entries in aPasses
    u8   unk4[4];
    SkinPass aPasses[4];        // 0x08
    void* pExtraData;           // 0x10  } a block HwsBurn_CopyDesc28 copies whole
    s32  nExtraDataSize;        // 0x14  } and its size
} SkinPassList;
LAYOUT_ASSERT(SkinPassList, 0x18);

// A piece of a skin, drawn with its own materials, channels and morph targets.
typedef struct SkinGeom {
    s32  nFirstChannelIndex;    // 0x00  its first entry in SkinDesc.pChannelIndexes
    s32  nFirstMaterialIndex;   // 0x04  its first entry in SkinDesc.pMaterialIndexes, one per pass
    s32  nDraws;                // 0x08  strips drawn per pass (fn_80112DD8), 0: nothing; for a morph target,
                                //       its channels
    s32  nPassList;             // 0x0C  its SkinDesc.pPassLists entry, -1 none
    s32  nFirstMorphGeom;       // 0x10  the SkinDesc.pGeoms entry of its first morph target
    s32  nMorphs;               // 0x14  its morph targets
    s32  nFirstMorph;           // 0x18  the first one's number (its SkinMorphState.afWeights index)
    u8   unk1C[0x24 - 0x1C];
    u32  uFlags;                // 0x24  0x2: has morph targets; 0x4: nFirstMorphGeom is a pGeoms entry too
                                //       (HwsBurn_CopyEntries renumbers it)
    s32  nFirstDrawStart;       // 0x28  its first entry in SkinDesc.pDrawStarts, one per channel
    s32  nFirstDrawCount;       // 0x2C  its first entry in SkinDesc.pDrawCounts, one per draw and channel
} SkinGeom;
LAYOUT_ASSERT(SkinGeom, 0x30);

// An option of a part's variant: the geoms it draws.
typedef struct SkinOption {
    s32  nGeoms;                // 0x0  entries in SkinDesc.pGeomIndexes from nFirstGeomIndex
    s32  nFirstGeomIndex;       // 0x4
} SkinOption;
LAYOUT_ASSERT(SkinOption, 8);

// A set, the second kind of choice (Skin.aSets): SkinPart_ChooseSet picks one of its variants.
typedef struct SkinSet {
    u64  uId;                   // 0x00  its name code
    s32  nVariants;             // 0x08  entries in SkinDesc.pSetVariants from n10
    s32  nTexIdsPerVariant;     // 0x0C  ids in SkinDesc.pSetTexIds per entry, from nFirstTexId
    s32  nFirstVariant;         // 0x10
    s32  nFirstTexId;           // 0x14
} SkinSet;
LAYOUT_ASSERT(SkinSet, 0x18);

// One of a set's variants.
typedef struct SkinSetVariant {
    u64  uId;                   // 0x00  its name code
    s32  nOptions;              // 0x08  entries in SkinDesc.pSetOptions from nFirstOption
    s32  nFirstOption;          // 0x0C
    s32  nUVIndex;              // 0x10  the entry of a material's pUVTransforms run (texture scale and
                                //       offset) this variant picks (SkinPart_GetSetVariantUVIndex)
    u8   unk14[4];
} SkinSetVariant;
LAYOUT_ASSERT(SkinSetVariant, 0x18);

// One of a set variant's options.
typedef struct SkinSetOption {
    u64  uId;                   // 0x00  its name code
    u8   aRecolor[0x2C - 8];    // 0x08  the option's colour matrix, three rows of three f32
                                //       (LLDynTex.c recolours the texture with it; the CrAP
                                //       screen reads its rows as RGB colours, 0..1);
                                //       SkinPart_GetSetOptionData gives its address
    s32  nRecolorMode;          // 0x2C  how LLDynTex.c applies it
} SkinSetOption;
LAYOUT_ASSERT(SkinSetOption, 0x30);

// A material of SkinDesc.pMaterials (hwsMaterial_Gc.c makes them; fn_80112DD8 sets up GX from
// one).
typedef struct SkinMaterial {
    TexEntry* pTex;             // 0x00  NULL: drawn untextured
    u8   unk4[4];
    TexBank* pBank;             // 0x08  pTex's bank
    SkinUVTransform uvScaleOffset;   // 0x0C  the later passes' texture scale (x, y) and offset (x, y)
} SkinMaterial;
LAYOUT_ASSERT(SkinMaterial, 0x1C);

// A skin's description (SkinModel.pDesc), as loaded from its file.
typedef struct SkinDesc {
    s32  nVersion;            // 0x000  8
    s32  nMinorVersion;         // 0x004  with nVersion 8, 0: pMaterialEntries holds SkinOldMaterialEntry
                                //        rows, which SKN_SwapDesc converts, setting 1
    s32  nSize;                 // 0x008  a burnt one's size, in bytes (HwsBurn_BuildDesc)
    u32  uFlags;                // 0x00C  bit 1: its offsets are pointers now
    s32  nMaterials;            // 0x010  entries in pMaterialEntries and pMaterials
    SkinMaterialEntry* pMaterialEntries;   // 0x014
    SkinMaterial* pMaterials;   // 0x018  HwsMaterial_Create allocates them when NULL
    s32  nMaterialIndexes;      // 0x01C  entries in pMaterialIndexes
    s32* pMaterialIndexes;      // 0x020  entries of pMaterials and pMaterialEntries
    s32  nPassLists;            // 0x024  entries in pPassLists
    SkinPassList* pPassLists;   // 0x028
    s32  nChannels;             // 0x02C  entries in pChannels (an HwsBurn keeps a bit per channel)
    s32  nOverrideChannels;     // 0x030  pChannels up to the last one flagged 0x100000 (an
                                //        override table has an entry each; HwsBurn_BuildDesc)
    SkinChannel* pChannels;     // 0x034
    s32  nChannelIndexes;       // 0x038  entries in pChannelIndexes
    s32* pChannelIndexes;       // 0x03C  entries of pChannels, -1 none (SkinMorph_EntryNeedsBlend)
    s32  nGeoms;                // 0x040  entries in pGeoms; an HwsBurn keeps a bit per entry
                                //        (HwsBurn_Create)
    SkinGeom* pGeoms;           // 0x044
    s32  nParts;                // 0x048
    SkinPartDef* pParts;        // 0x04C
    s32  nVariants;             // 0x050
    SkinVariant* pVariants;     // 0x054
    s32  nOptions;              // 0x058  entries in pOptions
    SkinOption* pOptions;       // 0x05C
    s32  nLinks;                // 0x060
    SkinLink* pLinks;           // 0x064
    s32  nGeomIndexes;          // 0x068  entries in pGeomIndexes
    s32* pGeomIndexes;          // 0x06C  entries of pGeoms, -1 none
    s32  nSets;                 // 0x070  entries in pSets
    SkinSet* pSets;             // 0x074
    s32  nSetVariants;          // 0x078  entries in pSetVariants
    SkinSetVariant* pSetVariants;   // 0x07C
    s32  nUnreadSetTexIds;      // 0x080  entries in pSetTexIds; not read
    u64* pSetTexIds;            // 0x084  name codes
    s32  nSetOptions;           // 0x088  entries in pSetOptions
    SkinSetOption* pSetOptions; // 0x08C
    s32  nUnreadRecords;        // 0x090  entries in pUnreadRecords
    u8*  pUnreadRecords;        // 0x094  0x50 bytes each; only copied
    u8   unk98[4];
    u8*  pUnread;               // 0x09C  not used
    s32  nDrawStarts;           // 0x0A0  entries in pDrawStarts
    s16* pDrawStarts;           // 0x0A4  per channel of a geom, the first item its first draw takes
                                //        (fn_80112DD8)
    s32  nDrawCounts;           // 0x0A8  entries in pDrawCounts
    s16* pDrawCounts;           // 0x0AC  per draw and channel of a geom, how many items it takes
    f32  fPosScale;             // 0x0B0  the scale fn_801132C4 gives the positions
    s32  nUVTransforms;         // 0x0B4  entries in pUVTransforms
    SkinUVTransform* pUVTransforms;  // 0x0B8
    u8   unkBC[0x120 - 0xBC];
} SkinDesc;
LAYOUT_ASSERT(SkinDesc, 0x120);

// The skinning matrices one matrix channel holds (an entry of SkinModel.pMatrixLists):
// SKN_SetMeshMatrices points the channel's override at Skin.pSkinMtx.
typedef struct SkinMatrixList {
    s32  nChannel;              // 0x0  its SkinDesc.pChannels entry (SkinBurn_RenumberMeshEntries renumbers
                                //      it)
    s32* pMatrixIndexes;        // 0x4  SkinBurn_DropUnusedMatrices numbers them 0, 1, 2...
    s16  nMatrices;             // 0x8  entries in pMatrixIndexes
    u8   unkA[0x10 - 0xA];
} SkinMatrixList;
LAYOUT_ASSERT(SkinMatrixList, 0x10);

// An entry of SkinModel.pMatrixBlends, one per bit of Skin.aMtxBits; SkinBurn.c moves them
// (SkinBurn_DropUnusedMatrices).
typedef struct SkinMatrixBlend {
    s16  nBones;                // 0x00  entries used in aBones and afWeights (SKN_BuildMatrices)
    s16  aBones[3];             // 0x02  matrices of Skin.pSkinMtx its matrix is blended from
    f32  afWeights[3];          // 0x08  and their weights
} SkinMatrixBlend;
LAYOUT_ASSERT(SkinMatrixBlend, 0x14);

// What Skin.pModel points at: a skin's model as its file carries it (SKN_Create copies it):
// its bones, meshes and blended matrices, and its description.
typedef struct SkinModel {
    s32  nVersion;              // 0x00  4: the file carries a SkinDesc at pDesc (SKN_Create)
    s32  nUnread1;              // 0x04  not read
    s32  nSize;                 // 0x08  its size with all its arrays once burnt (SkinBurn_PackModel)
    s32  nUnreadRecords;        // 0x0C  entries in pUnreadRecords
    u8   unk10[4];
    s32  nBones;                // 0x14  its bones: the bone poses in pPoses, the default world-to-bone
                                //       matrices (Skin.pWorld2Bone), and the first of Skin.pSkinMtx,
                                //       the skinning matrices handed to the character's model
    s16  nUnread2;              // 0x18  } -1 in a model SKN_FixupModel makes up; not read
    s16  nUnread3;              // 0x1A  }
    s16  nUnread4;              // 0x1C  }
    s16  nUnread5;              // 0x1E  }
    s32  nUnread6;              // 0x20  }
    s32  nUnread7;              // 0x24  }
    s32  nUnread8;              // 0x28  }
    s32  nUnread9;              // 0x2C  }
    u32  uFlags;                // 0x30  0x40000002 both set: already byte-swapped (SKN_Create);
                                //       0x80000000: offsets made pointers (SKN_FixupModel);
                                //       SKINMODEL_DEFAULT_POSE
    BonePose* pPoses;           // 0x34  nBones of them, each relative to its parent until
                                //       SKN_InitDefaultPose puts them in model space; handed to the
                                //       character's model (SKEL_SetSkinBonePoses)
    void* pUnreadRecord;        // 0x38  one 0x50-byte block; only copied
    void* pUnreadRecords;       // 0x3C  0x50-byte blocks; only copied
    s32  nMatrixLists;          // 0x40  bits in Skin.aMatrixListBits; also the entries in pMatrixLists
    SkinMatrixList* pMatrixLists;  // 0x44
    SkinDesc* pDesc;            // 0x48
    u8   unk4C[4];
    s32  nMatrices;             // 0x50  bits in Skin.aMtxBits; also the entries in pMatrixBlends
    SkinMatrixBlend* pMatrixBlends; // 0x54  how each matrix is blended
    u8   unk58[0x140 - 0x58];
} SkinModel;
LAYOUT_ASSERT(SkinModel, 0x140);  // SkinBurn_PackModel copies it whole

// SkinModel.uFlags bits.
#define SKINMODEL_DEFAULT_POSE  0x8000  // SKN_InitDefaultPose has put pPoses in model space

// What Skin.pMorph points at (SkinMorph.c): the weights of the skin's morph targets.
typedef struct SkinMorphState {
    s32  nMorphs;               // 0x0
    f32* afWeights;             // 0x4  one per morph target (SkinMorph_SetTargetWeight)
    u32* aChanged[2];           // 0x8  bit arrays of nMorphs bits, indexed like Skin.apOverride:
                                //      SkinMorph_SetTargetWeight sets a changed target's bit in both,
                                //      SkinMorph_UpdateAllTargets sets every bit, SkinMorph_Update clears one
} SkinMorphState;

// SkinMorph.c's work area (gpSkinMorphWork): blends a geom's morph targets into one of two vertex
// buffers.
typedef struct SkinMorphVert {
    s32  aPos[4];               // 0x00  16.16 fixed point
    s32  aNrm[4];               // 0x10  the same
} SkinMorphVert;
LAYOUT_ASSERT(SkinMorphVert, 0x20);

typedef struct SkinMorphWork {
    SkinMorphVert aVerts[0x800];    // 0x00000  the channel being blended (SkinMorph_UnpackVerts unpacks it)
    u8   unk10000[0x18];
    u16  nVerts;                // 0x10018  vertices in the channel being blended (SkinMorph_LoadMesh)
    u8   unk1001A[0x10020 - 0x1001A];
    void* pCurTarget;           // 0x10020  the target SkinMorph_AddCurrentTarget adds
    void* pNextTarget;          // 0x10024  the one SkinMorph_SetNextTarget set;
                                //          SkinMorph_SwapTargets swaps the two
    SkinChannel* apTargets[64]; // 0x10028  the target channels SkinMorph_PickTargets picks
    f32  afTargets[64];         // 0x10128  and their weights
    SkinDesc* pDesc;            // 0x10228
    s32  nMorphs;               // 0x1022C  } SkinMorphState's (SkinMorph_SetWorkWeights)
    f32* afWeights;             // 0x10230  }
    struct HwsMemBlock* pBlock;         // 0x10234  (SkinMorph_SetWorkMemBlock)
    struct HwsOverrideTable* pTable;    // 0x10238  (SkinMorph_SetWorkOverrideTable)
} SkinMorphWork;

extern SkinMorphWork* gpSkinMorphWork;

// A skin (Skin.c): a character's body or one of its attachments.
typedef struct Skin {
    SkinModel* pModel;          // 0x0000
    SkelPose pose;              // 0x0004  (Character_SetPreferedPos hands it to SKEL_UpdateState)
    u8   bFootPoints;           // 0x1044  set once Character_SetSkin has filled aFootPoints
    u8   unk1045[3];
    f32  aFootPoints[4][4];     // 0x1048  the four foot test points (Character.aTestPoints 0-3: right
                                //         toe, left toe, right ankle, left ankle), each in its bone's
                                //         frame: through mat44flt_Invert of the bone's matrix
                                //         (Character_SetSkin: bones 0x3A, 0x48, 0x39, 0x47)
    f32  (*pWorld2Bone)[4][4];  // 0x1088  the default world-to-bone matrices, one per bone
                                //         (SKEL_SetDefaultWorld2BoneMatrices)
    f32  (*pSkinMtx)[4][4];     // 0x108C  the skinning matrices, one per SkinModel.pMatrixBlends entry
                                //         (SKEL_SetSkinningMatrices)
    struct HwsMemBlock* pUnusedMemBlock; // 0x1090  freed by SKN_FreeRenderData; set nowhere
    u8   unk1094[0x1098 - 0x1094];
    struct HwsMemBlock* apMemBlock[2];  // 0x1098  per view: the memory block and override table
    struct HwsOverrideTable* apOverride[2];  // 0x10A0  the morph blend uses (SkinMorph_Update;
                                //         SkinPart_BeginDraw's view); Skin.c sets [0]
    SkinChoice* aParts[4];      // 0x10A8  a choice per part, four copies: a new choice goes to [3]
                                //         (to all four while SkinPart_GetChangeAllCopies), a texture
                                //         load passes it down to [2], [1] and [0] (SkinPart_CopyChoices);
                                //         [0] is the one drawn
    SkinChoice* aSets[4];       // 0x10B8  the same per SkinDesc.pSets entry
    SkinMorphState* pMorph;     // 0x10C8
    u32* aMtxBits;              // 0x10CC  a bit per SkinModel.pMatrixBlends blended matrix: the ones Skin.c
                                //         computes (SkinPart_MarkMeshMatrices)
    u32* aMatrixListBits;       // 0x10D0  a bit per SkinModel.pMatrixLists entry: the ones Skin.c draws
                                //         (SkinPart_MarkOption)
    u32  uFlags;                // 0x10D4  1: the choices changed (Character_CopySkinChoices1To0 and
                                //         the choosers set it; SkinPart_UpdateMarks redoes the bits and
                                //         clears it); SKIN_HAS_RENDER_DATA
    f32  fUnread1;              // 0x10D8  } from the CHR object's header, and 1
    f32  fUnread2;              // 0x10DC  }   (Character_CreateFromMem); not read
    u8   unk10E0[4];
} Skin;
LAYOUT_ASSERT(Skin, 0x10E4);    // SKN_Create allocates and clears one

// Skin.uFlags bits.
#define SKIN_HAS_RENDER_DATA  2     // it has what posing and drawing it needs: SKN_AllocRenderData
                                    // sets it, SKN_FreeRenderData clears it

// hwsOverride_Gc.c: a block of memory handed out in pieces (fn_80112938), sized for a SkinDesc's
// channels of flag 0x100000 (fn_80112848).
typedef struct HwsMemBlock {
    s32  nSize;                 // 0x0
    s32  nUsed;                 // 0x4
    u8*  pData;                 // 0x8  the memory, right after this header
    u8   unkC[4];
} HwsMemBlock;

// A data pointer per channel of a SkinDesc (fn_8011296C), filled from an HwsMemBlock (fn_80112A80).
// Skin.apOverride holds them; fn_801138D8 makes one the renderer's current table.
typedef struct HwsOverrideTable {
    SkinDesc* pDesc;            // 0x0
    s32  nChannels;             // 0x4
    void** apChannelData;       // 0x8  nChannels of them, right after this header
} HwsOverrideTable;

// Where a channel's data goes by its flags (fn_801136C4 fills it in). fn_80112DD8 fills one per draw
// and hands it to fn_801132C4.
typedef struct SkinChannelRefs {
    u16  nFirstIndex;           // 0x00  } flag 2: the strip's run of the vertex indexes:
    u16  nIndexes;              // 0x02  }   nIndexes from nFirstIndex on
    void* pIndexes;             // 0x04  }   and the u16 indexes themselves
    s32  nUnreadMatrices;       // 0x08  } flag 0x200000: how many matrices (not read)
    void* pMatrices;            // 0x0C  }   and the matrices the vertices' nMatrix picks from
    s32  nVerts;                // 0x10  } flags 1 and 0x10: how many vertices, and their
    void* pVerts;               // 0x14  }   positions (SkinVertPos), then their normals
    s32  nUnreadTexCoords;      // 0x18  } flags 1 and 0x40: how many (not read), and the
    void* pTexCoords;           // 0x1C  }   channel's data, or its part after the vertices when 0x10 is set
                                //         too
    f32  fPosScale;             // 0x20  fn_801132C4 scales the positions by it (SkinDesc.fPosScale)
} SkinChannelRefs;
LAYOUT_ASSERT(SkinChannelRefs, 0x24);

// Part of the renderer's state that fn_80112B34 sets up.
typedef struct HwsDrawState {
    SkinChannelRefs refs;       // 0x00  its first word cleared by fn_80112B34
    u8   aUnread[0x48 - 0x24];  // 0x24
    SkinChannelRefs* pRefs;     // 0x48  fn_80112B34 points it at refs (fn_80113764 gives it)
    u8*  pUnread;               // 0x4C  aUnread (fn_80112B34); not read
    s32  nUnread;               // 0x50  set to 0 by fn_8011389C; not read
} HwsDrawState;

// The GameCube renderer's state (gHwsRenderState; hwsRender_Gc.c, hwsOverride_Gc.c).
typedef struct HwsRenderState {
    SkinDesc* pDesc;            // 0x00  the description being drawn (fn_801138CC)
    s32  nUnread1;              // 0x04  } set to 0 by fn_80113844; not read
    s32  nUnread2;              // 0x08  }
    HwsOverrideTable* pOverride;    // 0x0C  fn_801138D8
    HwsDrawState draw;          // 0x10
} HwsRenderState;
LAYOUT_ASSERT(HwsRenderState, 0x64);

extern HwsRenderState gHwsRenderState;
extern f32 gHwsTexMtx[3][4];        // the texture matrix fn_80112DD8 loads for a textured pass

// A character's body sliders (Character.pSliderDefs, made by CharSlider_CreateDefinitionsFromMem).
// CharSlider_UpdateCharacterBasedOnSliderValues sets each slider's value, lets the sliders push on
// each other, then moves the model's bones and the skin's morph targets by them.

// A slider that moves another's range when this one is between fFrom and fTo (CharSlider_PropogateEffects).
typedef struct CharSliderLink {
    s32  nSlider;               // 0x00  the slider it moves
    u32  uFlags;                // 0x04  1: moves the other's low end, 2: its high end
    f32  fFrom;                 // 0x08
    f32  fTo;                   // 0x0C
    u8   unk10[0x18 - 0x10];
} CharSliderLink;

// A slider this one shares a length with: the two values, as a vector, are cut to fLength
// (CharSlider_NormalizePairs).
typedef struct CharSliderLimit {
    s32  nSlider;               // 0x0
    f32  fLength;               // 0x4
} CharSliderLimit;

// A bone a slider scales (SKEL_GetBoneIDFromNameID finds it by uId; SKEL_ScaleBone scales it on uAxes).
typedef struct CharSliderBone {
    u64  uId;                   // 0x00
    f32  fFrom;                 // 0x08  the scale at the range's start
    f32  fTo;                   // 0x0C  and at its end
    u32  uAxes;                 // 0x10
    u8   unk14[4];
} CharSliderBone;

// A morph target a slider weights (matched against CharSliderDefs.aMorphIds).
typedef struct CharSliderMorph {
    u64  uId;                   // 0x00
    f32  fFrom;                 // 0x08
    f32  fTo;                   // 0x0C
} CharSliderMorph;

// A part of a slider's travel, fStart to fEnd, over which its bones (or morph targets) change.
typedef struct CharSliderRange {
    f32  fStart;                // 0x0
    f32  fEnd;                  // 0x4
    s32  nItems;                // 0x8
    union {
        CharSliderBone* pBones;     // in CharSliderDef.pBoneRanges
        CharSliderMorph* pMorphs;   // in CharSliderDef.pMorphRanges
    } items;                    // 0xC
} CharSliderRange;

typedef struct CharSliderDef {
    s32  nId;                   // 0x00
    s32  nLinks;                // 0x04
    CharSliderLink* pLinks;     // 0x08
    s32  nLimits;               // 0x0C
    CharSliderLimit* pLimits;   // 0x10
    s32  nBoneRanges;           // 0x14
    CharSliderRange* pBoneRanges;   // 0x18
    s32  nMorphRanges;          // 0x1C
    CharSliderRange* pMorphRanges;  // 0x20
    u8   unk24[4];
} CharSliderDef;

// A slider's state: its range and its value in it.
typedef struct CharSliderValue {
    f32  fLow;                  // 0x0
    f32  fHigh;                 // 0x4
    f32  fValue;                // 0x8
    u8   bFixed;                // 0xC  not cut by a CharSliderLimit
    u8   unkD[3];
} CharSliderValue;

typedef struct CharSliderDefs {
    s32  nSliders;              // 0x00
    CharSliderDef* pDefs;       // 0x04
    CharSliderValue* pValues;   // 0x08
    s32  nMorphs;               // 0x0C
    u64* aMorphIds;             // 0x10  the skin's morph targets, in SkinMorph_SetTargetWeight's order
} CharSliderDefs;

// The byte-swap layouts CharSlider_CreateDefinitionsFromMem reads the definitions with.
extern SwapField gCharSliderDefSwap[10];      // CharSliderDef
extern SwapField gCharSliderLinkSwap[6];       // CharSliderLink
extern SwapField gCharSliderLimitSwap[2];       // CharSliderLimit
extern SwapField gCharSliderBoneRangeSwap[4];       // CharSliderRange of bones
extern SwapField gCharSliderBoneSwap[5];       // CharSliderBone
extern SwapField gCharSliderMorphRangeSwap[4];       // CharSliderRange of morph targets
extern SwapField gCharSliderMorphSwap[3];       // CharSliderMorph
extern SwapField gCharSliderMorphIdSwap[1];       // a morph target id (u64)

// The iterator fn_80113B34 builds in a buffer: its first word points at its next function.
typedef struct SkinIter {
    void (**ppfnNext)(struct SkinIter* pIter);  // 0x0
    u8   bValid;                // 0x4
    u8   unk5[3];
    SkinChannel* pCur;          // 0x8
    s32  nCur;                  // 0xC
} SkinIter;

// The iterator fn_80113910 builds: the SkinDesc.pChannelIndexes entries of one SkinDesc.pGeoms entry.
typedef struct SkinChannelIter {
    SkinIter iter;              // 0x00
    SkinDesc* pDesc;            // 0x10
    SkinGeom* pEntry;           // 0x14
    s32  nCount;                // 0x18  its passes' nChannels added up (1 without a SkinPassList)
    s32  nStep;                 // 0x1C  -1 before the first step
} SkinChannelIter;
LAYOUT_ASSERT(SkinChannelIter, 0x20);


// The whole iterator fn_80113A9C and fn_80113B34 build: the SkinDesc.pGeomIndexes entries of one
// SkinDesc.pOptions entry. fn_80113B34's kind walks each geom's channels with a SkinChannelIter in sub.
typedef struct SkinDescIter {
    SkinIter iter;              // 0x00
    SkinDesc* pDesc;            // 0x10
    SkinOption* pEntry;         // 0x14
    s32  nStep;                 // 0x18  -1 before the first step
    SkinIter* pSub;             // 0x1C  fn_80113B34's kind: the current entry's iterator, or NULL
    SkinChannelIter sub;        // 0x20  } (fn_80113A9C's kind does not use them)
} SkinDescIter;

// hwsBurn.c's state for one SkinDesc (HwsBurn_Create makes it, HwsBurn_Destroy frees it). The bit
// arrays hold one bit per entry of the count before them.
typedef struct HwsBurn {
    SkinDesc* pDesc;            // 0x00
    HwsOverrideTable* pOverride; // 0x04  channel data used instead of the description's
                                 //       (HwsBurn_SetOverrideTable)
    s32  nParts;                // 0x08  pDesc->nParts
    s32* aVariant;              // 0x0C  per part: its variant, -1 all (HwsBurn_SetPartVariant)
    s32* aOption;               // 0x10  per part: its option, -1 all (HwsBurn_SetPartOption)
    u8   unk14[4];
    s32  nMorphs;               // 0x18  SkinMorph_GetNumTargets(pDesc)
    s32* aDroppedMorphs;        // 0x1C  nMorphs flags (HwsBurn_DropMorphTarget)
    s32  nChannels;             // 0x20  pDesc's
    s32  nKeptChannels;         // 0x24  the bits of aKeptChannelBits set (HwsBurn_ListMeshes)
    u32* aKeptChannelBits;      // 0x28  nChannels bits
    s32* aKeptChannels;         // 0x2C  } the kept channels' old numbers, in order, and per old
    s32* aNewChannelNumbers;    // 0x30  }   channel its new number
    s32  nGeoms;                // 0x34  pDesc's
    s32  nKeptGeoms;            // 0x38  the bits of aKeptGeomBits set (HwsBurn_ListEntries)
    u32* aUsedGeomBits;         // 0x3C  } a bit per geom a kept option draws, and per geom that
    u32* aKeptGeomBits;         // 0x40  }   stays listed: those and the morph targets before the last kept
                                //         one (HwsBurn_MarkEntry)
    s32* aKeptGeoms;            // 0x44  the kept geoms' old numbers, in order
    s32* aNewGeomNumbers;       // 0x48  per old geom, its new number
    s32  nChannelIndexes;       // 0x4C  pDesc's
    s32  nKeptChannelIndexes;   // 0x50  the bits of aKeptChannelIndexBits set (HwsBurn_ListMeshRefs)
    u32* aKeptChannelIndexBits; // 0x54  nChannelIndexes bits
    s32* aKeptChannelIndexes;   // 0x58  the kept entries' old places, in order
    s32* aNewChannelIndexNumbers; // 0x5C  per old entry, its new place
    s32  nMaterials;            // 0x60  pDesc's
    SkinMaterialEntry* aMaterialEntries; // 0x64  a copy of pDesc->pMaterialEntries (HwsBurn_PrepareMaterials)
    void (*pfnMaterialCallback)(Skin* pSkin, SkinMaterialEntry* pEntry); // 0x68  } called on each
    Skin* pSkin;                // 0x6C  }   aMaterialEntries entry with pSkin (HwsBurn_SetMaterialCallback)
    s32  nSetOptions;           // 0x70  pDesc's
    s32  nKeptSetOptions;       // 0x74  the bits of aKeptSetOptionBits set (HwsBurn_ListSetOptions)
    u32* aKeptSetOptionBits;    // 0x78  a bit per SkinDesc.pSetOptions entry: set for those aMaterialEntries
                                //       uses
    s32* aKeptSetOptions;       // 0x7C  the kept entries' old numbers, in order
    s32* aNewSetOptionNumbers;  // 0x80  per old entry, its new number
} HwsBurn;
LAYOUT_ASSERT(HwsBurn, 0x84);

// What the channel iterators start from: a description and an entry of it, a SkinDesc.pOptions entry
// (an option; fn_80113B34, fn_80113A9C) or a SkinDesc.pGeoms entry (fn_80113910).
typedef struct SkinIterArgs {
    SkinDesc* pDesc;            // 0x0
    s32  nEntry;                // 0x4
} SkinIterArgs;

// An entry of the lists SkinPart_ListChosenTextures and SkinPart_ListAllTextures build: each name code once.
typedef struct SkinListEntry {
    u64  uId;                   // 0x0
    u8*  pRecolor;              // 0x8  its colour matrix (SkinSetOption.aRecolor, from
                                //      SkinPart_ApplySetsToMaterialEntry), or NULL
    s32  nRecolorMode;          // 0xC  and its mode
} SkinListEntry;
LAYOUT_ASSERT(SkinListEntry, 0x10);

// What SkinPart_SetupMaterials is given (by char.c and FEgolferanim.c).
typedef struct SkinTarget {
    u8   unk0[4];
    TexBank* pBank;             // 0x4  passed on to HwsMaterial_SetupMaterial: its materials'
                                //      textures come from it
} SkinTarget;

// An 8-byte record Character_CreateClubSkinSet makes for each skin of a CharSkinSet
// (CharSkinRef_Init fills it).
typedef struct CharSkinRef {
    s32  nUnreadSize;           // 0x0  the struct's size, 8; not read
    Skin* pSkin;                // 0x4
} CharSkinRef;

// What Character.pClubSet points at: the golfer's clubs, made from the 'CLB ' object
// (Character_CreateClubSkinSet), one entry per club class: Drivers, Fairwaywoods, Putters, 3Irons, 7Irons,
// Wedges (char.c gClubPartNames).
typedef struct CharSkinSet {
    s32  nUnread;               // 0x00  set to 0 by Character_CreateClubSkinSet; not read
    u8   unk4[4];
    s32  nCount;                // 0x08  how many club classes the 'CLB ' object holds
    f32  aHeadHeights[6];       // 0x0C  per club class: the club head bone's height (Character_SelectClub)
    Skin* apSkins[6];           // 0x24  per club class: its skin (SkinPart.c picks its parts and sets)
    f32  aClubPoints[6][4];     // 0x3C  per club class: a point on the club, through the club bone's
                                //       matrix (SKEL_BONE_IGDRIVER; Character_UpdateTestPoints:
                                //       aTestPoints[4])
    CharSkinRef* apSkinRefs[6]; // 0x9C  freed with CharSkinRef_Free (Character_FreeClubSkinSets)
} CharSkinSet;

// The characters' dynamic texture pool (gCharDynTexPool): entries characters take
// (CharacterTex_TakePoolEntries) and give back (CharacterTex_ReleasePoolEntries), and the
// character whose textures are being loaded.
typedef struct CharPoolEntry {
    void* pDynTex;              // 0x0  a dynamic texture (DynTex, LLDynTex.c)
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
extern f32        gCharSupportingNormal[4];      // } reads (the pNormalHigh / pNormalLow of Ter_GetEnclosingGroundData)
extern CharPool   gCharDynTexPool;
extern Character* gCharacters[5];     // the characters made so far (Character_Add)
extern s32        gNumCharacters;         // how many
extern s32        gCharTexStreamedPlayer;         // the player Character_PrepareForRendering last marked (-1 at start)
extern s32        gShotKindClipKeys[8];      // the clip key for each shot kind (Character_SelectGameShotType)
extern s32        gMaxBlendClips;         // set to 6 (4 in split screen) by Character_InitIG, 3 by Character_InitFE
extern CharSkinSet* gClubSkinSets[2];   // what Character_CreateClubSkinSet makes of the 'CLB ' object: one, or one per
                                        // view in split screen (Character.pClubSet;
                                        // Character_FreeClubSkinSets frees them)

// ---- a skin's default pose, its pose's morph weights, freeing it (SkinUtil.c) ----
void  SKN_InitDefaultPose(Skin* pSkin, CharModel* pSkeleton, int skelOffset, int skelOffsetStart);
void  SKN_ApplyPoseMorphWeights(Skin* pSkin, SkelPose* pPose);
void  SKN_Free(Skin* pSKN);
void  SKN_FreeDescMeshBits(SkinDesc* pDesc);

s32   SKN_FreeRenderData(Skin* pSkin);         // Skin.c: frees what loading it allocated
s32   SKN_AllocRenderData(Skin* pSkin, u8 b);   // Skin.c: allocates it
Skin* SKN_Create(u8* pData, u8 b);     // Skin.c: makes a skin from its file
void  SKN_DrawCharacterParts(Character* pChar);
void  SKN_DrawClubParts(Character* pChar);
void  SKN_DrawCharacter(Character* pChar, u32 uFlags);
void  SKN_PoseCharacter(Character* pChar, int n);
void  SKN_InitTris(void);
void  SKN_FreeTris(void);
void  SKN_DrawBoneTris(int nView);
void  RC_ApplyCurrentViewport(void);
void  RC_ApplyViewport(void* pCamera);
void  SD_InitShaderObject(ShaderObject* pObj, int nRow, const void* pDesc);
void  SD_FreeShaderObject(ShaderObject* pObj);
void  SD_DrawShaderObject(ShaderObject* pObj);
void  LI_LoadLightGroup(struct LightGroup* pGroup);
void  SKN_InitModule(int n);
void  SKN_CloseModule(void);
void  SKN_BeginFrame(void);
// Skin.c's triangles (gSkinBoneTris, 0xF0 bytes): per view a mesh object and three vertices'
// positions, texture coordinates, colours and indexes.
typedef struct SkinTris {
    ShaderObject aMesh[2];      // 0x00  (SKN_InitTris sets them up with SD_InitShaderObject, SKN_FreeTris frees them)
    f32  aPos[2][3][3];         // 0x50
    f32  aUV[2][3][2];          // 0x98
    u8   aColor[2][3][4];       // 0xC8
    u16  aIndex[2][3];          // 0xE0
    u8   unkEC[4];
} SkinTris;
LAYOUT_ASSERT(SkinTris, 0xF0);
extern SkinTris gSkinBoneTris;

// Skin.c: SKN_CloseModule frees gSkinFrameBuf and clears all three.
extern void* gSkinFrameBuf;
extern s32   gSkinFrameBufUsed;
extern s32   gSkinFrameBufSize;

// SkinPart.c, as FE_CrAPDB.c uses it: find a part (or set) by id, a variant by id or name, and
// pick a part's (or set's) variant.
void  SkinPart_ChooseBodySet(Character* pChar, int nSet, int nVariant, int nOption);
void  SkinPart_ChoosePartVariant(Skin* pSkin, int nPart, int nVariant);
void  SkinPart_ChooseSet(Skin* pSkin, int nSet, int nVariant, int nOption);
u8*   SkinPart_GetSetOptionData(Skin* pSkin, int nSet, int nVariant, int nOption);    // SkinSetOption.aRecolor, or NULL
s32   SkinPart_FindPart(Skin* pSkin, u64 uId);
s32   SkinPart_FindPartVariant(Skin* pSkin, int nPart, u64 uId);
s32   SkinPart_FindSet(Skin* pSkin, u64 uId);
s32   SkinPart_FindSetByName(Skin* pSkin, const char* pName);
s32   SkinPart_FindSetVariant(Skin* pSkin, int nSet, u64 uId);
s32   SkinPart_FindSetVariantByName(Skin* pSkin, int nSet, const char* pName);
s32   SkinPart_FindSetOption(Skin* pSkin, int nSet, int nVariant, u64 uId);
void  CharSlider_UpdateCharacterBasedOnSliderValues(CharSliderDefs* pDefs, CharModel* pModel, Skin* pSkin, int nSliders, u8* aValues,
                  struct SKABlendNode* pNode);
                                        // applies slider values (the definitions at Character.pSliderDefs)
void  CharSlider_Free(CharSliderDefs* pDefs);   // CharSliders.c: frees slider definitions
CharSliderDefs* CharSlider_CreateDefinitionsFromMem(u8** ppData);
void  SkinPart_SetupMaterials(Skin* pSkin, SkinTarget* pTarget);
void  SkinPart_ApplyBodyChoices(Character* pChar, SkinChoices* pChoices);
void  SkinPart_ChooseBodySetByName(Character* pChar, char* pSet, char* pVariant, char* pOption);
void  SkinPart_ApplyClubChoices(Character* pChar, SkinChoices* pChoices);
void  SkinPart_ChooseClubPartVariant(Character* pChar, int nSkin, u64 uPart, u64 uVariant);
void  SkinPart_ChooseClubSet(Character* pChar, int nSkin, u64 uSet, u64 uVariant, u64 uOption);
void  SkinPart_SetClubsLeftHanded(Character* pChar, u8 bOn);
void  SkinPart_DropUnusedTextures(Skin** apSkins, int nSkins, struct DynTex* pTex);
void  SkinPart_QueueMissingTextures(Skin** apSkins, int nSkins, struct DynTex* pTex, u64* aIds, int nIds);
void  SkinPart_DropSetVariantTextures(Skin* pSkin, int nSet, int nVariant, int nOption, struct DynTex* pTex);
u8    SkinPart_GetChangeAllCopies(void);

// SkinPart.c, as SkinBurn.c uses it: the part count, a part's variant and option, the channel
// iterator and an entry's copy.
s32   SkinPart_GetNumParts(Skin* pSkin);
s32   SkinPart_GetPartVariant(Skin* pSkin, int nPart, int nCopy);
s32   SkinPart_GetPartOption(Skin* pSkin, int nPart, int nCopy);
void  SkinPart_MarkAllOptions(Skin* pSkin);
s32   SkinPart_ApplySetsToMaterialEntry(Skin* pSkin, SkinMaterialEntry* pEntry, u8** ppOut, s32* pnOut,
                                        int nCopy);
u8    SkinIter_IsValid(SkinIter* pIter);
void  SkinIter_Next(SkinIter* pIter);
SkinChannel* SkinIter_GetMesh(SkinIter* pIter);
s32   SkinIter_GetIndex(SkinIter* pIter);
SkinIter* fn_80113B34(u8* pBuf, SkinIterArgs* pArgs);
void  fn_80113BAC(SkinIter* pIter);
SkinIter* fn_80113910(u8* pBuf, SkinIterArgs* pArgs);   // hwsRender_Gc.c: the channel iterator
void  fn_80113A7C(SkinIter* pIter);     // and its end
u8    fn_80112C04(void);                // hwsRender_Gc.c: 0 on course 14's hole 11 with four players
u8        fn_80112B80(void);
void      fn_80112C64(int bSplit);
void      fn_80112CEC(void);
void      fn_80112D20(void);
void      fn_80112DA0(void);
void      fn_80113774(int nPart, int nVariant, int nOption);
void      fn_8011387C(void);
void      fn_8011389C(void);
void      fn_801138CC(SkinDesc* pDesc);
void      fn_801138D8(HwsOverrideTable* pTable);
SkinIter* fn_80113A9C(u8* pBuf, SkinIterArgs* pArgs);
void      fn_80113B14(SkinIter* pIter);

// SkinPart.c, as Skin.c uses it.
u64   SkinPart_GetPartId(Skin* pSkin, int nPart);
void  SkinPart_FreeChoices(Skin* pSkin);
s32   SkinPart_FindPartByName(Skin* pSkin, const char* pName);
void  SkinPart_BeginDraw(Skin* pSkin, int n);
void  SkinPart_DrawPart(Skin* pSkin, int nPart);
void  SkinPart_EndDraw(Skin* pSkin);
void  SkinPart_ShutdownSkin(void);
void  SkinPart_BurnBodySkin(Character* pChar);
void  SkinPart_Init(void);
void  SkinPart_Shutdown(void);
s32   SkinPart_GetNumSets(Skin* pSkin);
void  SkinPart_AllocChoices(Skin* pSkin);
s32   SkinPart_GetMaxOptionsSize(Skin* pSkin);
void  SkinPart_UpdateMarks(Skin* pSkin);
void  SkinPart_InitSkin(void);
void  SkinPart_UpdateSkin(void);
s32   SkinPart_ListAllTextures(Skin** apSkins, int nSkins, SkinListEntry** ppList);
void  SkinPart_CopyChoices(Skin* pSkin, int nFrom, int nTo);
void  SkinPart_SetChangeAllCopies(u8 b);
void  SkinPart_InitTextures(void);
void  SkinPart_FixupDesc(SkinDesc* pDesc);
s32   SkinPart_FindDescPart(SkinDesc* pDesc, u64 uId);

// SkinMorph.c: the morph targets a skin description needs.
s32   SkinMorph_GetNumTargets(SkinDesc* pDesc);
void  SkinMorph_SetTargetWeight(Skin* pSkin, int nMorph, f32 fWeight);
void  SkinMorph_CreateBlended(Skin* pSkin, HwsMemBlock** ppBlock, HwsOverrideTable** ppTable);
void  SkinMorph_Destroy(Skin* pSkin);
void  SkinMorph_FreeBlended(Skin* pSkin, HwsMemBlock* pBlock, HwsOverrideTable* pTable);
void  SkinMorph_Create(Skin* pSkin);
void  SkinMorph_Update(Skin* pSkin, int nView);
s32   SkinMorph_GetBlendSize(Skin* pSkin);
void  SkinMorph_UpdateAllTargets(Skin* pSkin);

// hwsMaterial_Gc.c: a skin description's materials.
void  HwsMaterial_SetupMaterial(SkinMaterialEntry* pEntry, SkinMaterial* pMaterial, TexBank* pBank);
void  HwsMaterial_Create(SkinDesc* pDesc);
void  HwsMaterial_Destroy(SkinDesc* pDesc);

// hwsOverride_Gc.c: an override table and a memory block for a skin description's
// channels of flag 0x100000.
HwsMemBlock* fn_801128EC(SkinDesc* pDesc, s32 nSize);
void  fn_80112910(HwsMemBlock* pBlock);
HwsOverrideTable* fn_80112A34(SkinDesc* pDesc, s32 nMeshes);
void  fn_80112A58(HwsOverrideTable* pTable);
void* fn_80112A80(HwsMemBlock* pBlock, HwsOverrideTable* pTable, int i, u8 bKeep);
HwsMemBlock* fn_801128C8(SkinDesc* pDesc, s32 nSize);
HwsOverrideTable* fn_80112A10(SkinDesc* pDesc, s32 nMeshes);
void         fn_80112B18(HwsOverrideTable* pTable, int i, void* p);
void         fn_80112B34(void);

// hwsBurn.c: pfn is called with pSkin on each SkinDesc.pMaterialEntries entry the burn copies; HwsBurn_Burn
// makes the burnt skin's description.
HwsBurn* HwsBurn_Create(SkinDesc* pDesc);
void  HwsBurn_Destroy(HwsBurn* pBurn);
void  HwsBurn_SetMaterialCallback(HwsBurn* pBurn, void (*pfn)(Skin* pSkin, SkinMaterialEntry* pEntry),
                                  Skin* pSkin);
void  HwsBurn_SetPartVariant(HwsBurn* pBurn, int nPart, s32 nVariant);
void  HwsBurn_SetPartOption(HwsBurn* pBurn, int nPart, s32 nOption);
void  HwsBurn_SetOverrideTable(HwsBurn* pBurn, HwsOverrideTable* pOverride);
void  HwsBurn_DropMorphTarget(HwsBurn* pBurn, int n);
SkinDesc* HwsBurn_Burn(HwsBurn* pBurn);

// SkinBurn.c: burns a skin (aParts and aList each end with -1).
void  SkinBurn_BurnSkin(Skin* pSkin, s32* aParts, s32* aList);
void  SkinBurn_CheckSignatureFile(void);
extern s32* gBurnNewMtxBits;               // the new number of each matrix (SkinBurn_RenumberMeshBits)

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
f32   Vec4_Dot(f32* pA, f32* pB);      // dot product

// DynChain.c
void      fn_80113E60(void);
void      fn_8011407C(void);
void      fn_80114080(void);
void      fn_801141F8(DynChain* pChain, CharModel* pModel);
DynChain* fn_80114270(CharModel* pModel, int nBone, s32 nType, s32 n10);
void      fn_80114398(DynChain* pChain);
void      fn_8011443C(CharModel* pModel, DynChain* pChain, f32 fDelta);

#endif
