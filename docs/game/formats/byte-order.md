Byte order of the game's data formats
=====================================

Every format the game reads from disc or the memory card, with its byte order and whether the code
lays a struct straight over the bytes. Most data is the GameCube's native big-endian; the animation
formats are little-endian on disc and swapped at load.

How the columns were filled:

- **Handler**: every `Stream_RegisterLoadChunkCallback` call in the DOL (63; tag and function recovered from
  the call's `r3`/`r4` in the assembly, C or asm alike).
- **Swap**: *swapped* = the handler reaches one of the two byte-swap routines, `BYTESWAP_SWAPDATA` (swap a
  run of values) or `ByteSwap_Records` (swap by a field-format table), within four calls; the path is
  given; "little-endian on disc" below is inferred from that swap. *none seen* = no such call within four calls and no `lwbrx`/`lhbrx`. A "none seen" format
  is used as big-endian as far as the code shows; a deferred swap further away (as for `BNK `) is
  possible, so "none seen" is not proof.
- **Overlay**: *yes* = the C copies the bytes into a struct or reads them through a struct pointer
  (the layout must match the file byte for byte); *bytes* = text or byte data, order-free; *asm* = the handler is not
  in C yet, not checked. Only formats with C handlers are marked yes/bytes.

The stream container
--------------------

`.hog` / `.gcb` / `.ngc` files, read by UStream.c (format: [formats/ctrl-container.md](ctrl-container.md)).

| Part | Where | Byte order | Overlay |
|---|---|---|---|
| chunk header (tag, length, sub-tag, SHDR fields) | `Stream_ParseBufs`, `loadStreamChunk` (`StreamChunk`, include/ustream.h) | big-endian, read through the struct | yes: `StreamChunk`; the SHDR fields from 0x14 are copied into `TStreamData` (engine.h) |
| `SDAT` payload | `Stream_ParseBufs` | the object's own format (below) | copied unchanged |
| `Rdat` payload | `UStream_Decompress` | piece size: big-endian u32, read with `BE32` (include/endian.h); command words read a byte at a time, order-free | no |
| `SONO` sound (`shdr` / `samp`) | `Stream_ParseBufs` | header fields big-endian, through `StreamChunk`; sample data handed to the audio code as-is | yes: `StreamChunk` |
| `SWVR`, `MPG2`, `DSPM`/`VAGM`/`XADP` | `Stream_ParseBufs` | passed on to the movie and audio code (LLVideo.c, hlaudmovie.c, both C; their reads not checked here); the `SWVR` test on a read buffer uses `BE32`. The `RPNS` base (gRPNSBase) is the kept object's data address, not a value read from the stream | not checked |

Objects delivered by UStream
----------------------------

| Tag | Handler | Unit | Swap | Overlay / notes |
|---|---|---|---|---|
| `txf2` | FEtm_vStreamCallback | asm | none seen | asm |
| `load` | FEtm_vLoadScreenStreamCallback | asm | none seen | asm |
| `Cnet` | Network_DownloadDataPNB | asm | none seen | asm; dispatches the course's sub-chunks to the loaders registered with `Network_RegisterLoadNetworkCallback` (below) |
| `txf ` | TG_vStreamCallback | asm | none seen | asm; `TXG ` texture groups, [formats/txg-textures.md](formats/txg-textures.md) |
| `sfn ` | FO_LoadFontStreamCallback | sweep | none seen | asm |
| `SAC ` | Character_LoadSacFromStream | char.c (sweep block) | swapped: SKALIB_LoadSacClips > SKA_SwapClip > BYTESWAP_SWAPDATA | little-endian on disc |
| `CLB ` (2) | Character_ClubStreamCallbackIG, Character_ClubStreamCallbackFE | char.c (asm) | swapped: Character_CreateClubSkinSet > BYTESWAP_SWAPDATA | little-endian on disc |
| `CHR ` (2) | Character_GolferStreamCallbackIG, Character_GolferStreamCallbackFE | char.c (asm) | swapped: Character_LoadTextures > BYTESWAP_SWAPDATA | little-endian on disc |
| `SKLO` | SkeletalObject_StreamCallback | char.c (sweep block) | swapped: Character_CreateFromMem > BYTESWAP_SWAPDATA | little-endian on disc |
| `MAL ` | MtaLib_LoadBankCallback | sweep | swapped: MtaLib_LoadBank > ByteSwap_Records | little-endian on disc |
| `SAL ` | SKALIB_LibraryStreamCallback | skalib.c | swapped: SKALIB_LoadLibrary > ByteSwap_Records | little-endian on disc; swapped by field tables (`SwapField`); yes: `TSKALibrary`, `ClipRecord` and `TSkeletonAnimation` are then read in place, their offsets turned into 32-bit pointers. |
| `BNK ` | SKALIB_BankStreamCallback | skalib.c | swapped later | the handler only stashes the file; `SKALIB_InstallBank` > `SKALIB_LoadBank` swaps it (`SKALIB_SwapBankHeader`, SKA_SwapClip per clip); yes: `TSKABank` is used in place, its clip offsets turned into 32-bit pointers. |
| `stat` | GolferStats_StreamCallback | GamePlayer.c | swapped: GolferStats_ByteSwapClubNames > BYTESWAP_SWAPDATA | yes: copied over `gGolferTable[34]` (`GolferData_t`); only 0x98..0x140 of each record is swapped, in 8-byte units; the u32 at 0x90 is not. A |
| `rcrd` | RECORDS_LoadFromStream | globals.c | none seen | yes: copied straight over `gSession.aCourseRecord`, big-endian |
| `ter ` | Ter_HoleDataLoadCallback | GoTerrain.c | none seen | asm |
| `tgd ` | Ter_CourseLoadCallback | GoTerrain.c | none seen | yes: the course's collision data; `Ter_InitTGD` (Ter_InitTGD, GoTerrainCollision.c) lays `TGD_TerrainInfo` (ball.h) over it and turns its offsets into pointers in place (`TER_RELOCATE`, 32-bit); `TGD_Cell`, `TGD_PolygonReference`, `TGD_ObjectInstanceInfo` and the vertex list are read in place |
| `tLOD` | Ter_LODLoadCallback | GoTerrain.c | none seen | asm |
| `CAMS` | DynamicCam_LoadCAMSfromStream | GoDynamicCam.c | swapped: BYTESWAP_SWAPDATA | little-endian on disc |
| `CAMV` (2) | DynamicCam_LoadCAMVfromStream, DynamicCam_LoadCAMVfromStreamFE | GoDynamicCam.c | swapped: DynamicCam_CopyScriptData > ByteSwap_Records | little-endian on disc |
| `CAMA` | DynamicCam_LoadCAMAfromStream | GoDynamicCam.c | swapped: DynamicCam_CopyAnimPairData > ByteSwap_Records | little-endian on disc |
| `TEO ` | DynObj_LoadPropModelfromStream | GoDynObj.c | none seen | yes: `LLObj_CreateModel` (LLObj_Gc.c) reads the model's chunks in place (`UObjChunk`, `UObjModelHead`, `UObjMeshInfo`) |
| `BALL` | DynObj_LoadBallLogos | GoDynObj.c | none seen | yes: a texture bank, parsed in place by `TX_spDownloadData` (LLTex.c) |
| `Cact` | Kernel_DownloadActors | UKernel.c | none seen | asm; its DYNOBJ_TYPE_BALL_SPOT objects go to PlayNow_LoadBallSpot (PlayNowMode.c), which reads a challenge's ball spot in place through `ChallengeSpotRecord` |
| `CAMC` | StaticCam_LoadCAMCfromStream | GoStaticCam.c | swapped: ByteSwap_Records | little-endian on disc |
| `sscr` | SitDev_LoadScripts | SitDevFile.c | swapped: SitDev_SwapTables > ByteSwap_Records | little-endian on disc |
| `BIO ` | FE_CharBios_LoadBIOfromStream | FE_Manager.c | none seen | asm |
| `LITE` | FE_lite_vStreamCallback | FEgolferanim.c | swapped: ByteSwap_Records | little-endian on disc |
| `DATS`, `TXFS`, `FONS`, `GRPS`, `MPCS` | UI_LoadFileCallback, UI_LoadTexturesCallback, UI_LoadFontsCallback, UI_LoadPicturesCallback (two tags) | uiLoadFile.c | none seen | asm |
| `MCI `, `MCB ` | MC_LoadIconCallback, MC_LoadBannerCallback | MC_Gc.c | none seen | the handlers only keep the object |
| `eagm` | fn_800A1D4C | MC.c | none seen | asm |
| `sfxd` | PsMgr_LoadTextureNamesCallback | PsMgr.c | none | plain text: the particle textures' names |
| `LEGL` | Startup_LoadLegalPictureCallback | startUp.c | none seen | asm |
| `TEO ` | FETEO_LoadDatfromStream | sweep | none seen | asm (a second `TEO ` handler) |
| `BALF` | FEObj_LoadBallTexfromStream | sweep | none seen | asm |
| `TRAX`, `TRXT` | UI_vEATraxLoadfromStream, UI_vEATraxLoadLogoFromStream | sweep | none seen | asm |
| `CRI `, `CMPS` | GM_CourseInfo_LoadCRIfromStream, GM_CourseInfo_LoadCMPSfromStream | CourseInfo.c | none seen | yes: copied over `gCourseInfo` (`CourseData[21]`) and `gCompilationCourses` (`GM_CompilationCourseData_t[7]`), include/game.h |
| `ERN ` | EarningsInfo_LoadERNFromStream | Earnings.c | none seen | yes: copied over the prize table `lbl_80200538` (`EarningsTable`, include/game/earnings.h) |
| `PLY ` | Locale_PlayNowMode_LoadPLYfromStream | PlayNowMode.c | none seen | yes: copied over `gPlayNowChallenges` (`Challenge[83]`, include/game/modes/challenge.h) |
| `PLYs` | Locale_PlayNowMode_LoadPLYsfromStream | PlayNowMode.c | none seen | bytes: a string block, copied |
| `PGAc`, `PGAt`, `PGAp` | fn_800EDF34, fn_800EDF60, fn_800EDF90 | GameModeDriver_PGATour.c | none seen | yes: copied over `gPgaData.calendar`, `.tournaments`, `.sponsorships` (`GM_PgaTour_EventSlot_t`, `Tournament_events_t`, `GM_PgaTour_SponsorshipSlot_t`, include/game/modes/pgatour.h) |
| `PGAn` | fn_800EDFC0 | GameModeDriver_PGATour.c | none seen | bytes: names, copied |
| `RTEc`, `RTEs` | GameModeDriverRTE_Locale_LoadRTEcFromStream, GameModeDriverRTE_LoadRTEsFromStream | GameModeDriver_RealTimeEvents.c | none seen | yes: copied over `gRTEs.aEvents`, `.aChallenges` (`CalendarEntry_t`, `Challenge`, include/game/modes/rte.h) |
| `RTEn` | GameModeDriverRTE_Locale_LoadRTEnFromStream | GameModeDriver_RealTimeEvents.c | none seen | bytes: names, copied |
| `TCM ` | Locale_LadderedMode_LoadTCMfromStream | LadderedMode.c | none seen | yes: copied over `gLadderEvents` (`LadderEvent[25]`, LadderedMode.c) |
| `TCMS` | Locale_LadderedMode_LoadTCMStrfromStream | LadderedMode.c | none seen | bytes: text, copied |
| `CR_A` | FE_CrAP_LoadAssetsFromStream | FE_CrAPDB.c | swapped: CrAPAssetsByteSwap > ByteSwap_Records | little-endian on disc |
| `CR_S` | FE_CrAP_LoadStringsFromStream | FE_CrAPDB.c | none seen | asm |
| `PGST` | PGATourSimulation_LoadPGSTFromStream | sweep | none seen | asm |
| `gras` | Grass_LoadStreamFile | GoGrass.c | none seen | asm; GoGrass.c has a swapping function (Grass_LoadNetworkData) the handler does not reach within four calls: probably swapped later (inferred) |
| `EASI` | EASBio_LoadEASIfromStream | EASportsBio.c | none seen | asm |

The course file's sub-chunks (`Cnet`)
-------------------------------------

`Network_RegisterLoadNetworkCallback(n, fn)` adds a loader to the table (`gNetworkLoaders`) that the `Cnet`
handler walks; each loader of the network's type gets the `TNetwork*`.

| Sub-chunk | Loader | Unit | Swap | Overlay |
|---|---|---|---|---|
| 0: AI targets | AI_TargetsLoad | AI_Core.c | none seen | yes: `TNode` (ball.h) and `AITargetRules` (golfer.h) laid over the chunk, count an s16 at +2 (read with `BES16`, include/endian.h); the loader also writes into the chunk (a self-link becomes -1); `gAITargets[i].pNode` points into it. A |
| 1: out-of-bounds outlines | Ter_OOBNetworkLoadCallback | GoTerrainCollision.c | none seen | yes: `TNetwork` (ball.h) pointers into the chunk |
| 4: free-drop outlines | Ter_FreeDropNetworkLoadCallback | GoTerrainCollision.c | none seen | yes: `TNetwork` pointers into the chunk |

The memory card
---------------

| Data | Code | Swap | Overlay |
|---|---|---|---|
| the save profile (`SaveProfile`, include/game/save.h, 0x10600 bytes, with raw replays) | MC_Gc.c: `CARDReadAsync` (MC_LoadFile), `CARDWriteAsync` (MC_CardWrite), `CARDRead` (MC_ReadFile) | none seen: nothing in MC_Gc.c or MC.c calls a swap routine | yes: read and written as the struct's bytes (`gpSaveData`). The load and store are in MC_Gc.c |

Other byte-order facts
----------------------

- llEASB.c: `gEASBBitMapFileHeader` is a BMP header (128x128, 8-bit), little-endian as in any BMP.
- A MAD chunk's header is little-endian: MAD_ReadNextChunk (rcmp_mad_codec.c) swaps a movie's rate,
  width and height in place, and PictInt_Decode (LLPictInt.c) swaps a picture file's and swaps them back.
- Other callers of the swap routines, not reached from a handler above: AnimStream.c (SKA_UnpackSwappedName),
  Skeleton.c (SKEL_LoadFromMem), Skin*.c (SKN_SwapMatrixLists ..), CharSliders.c
  (CharSlider_CreateDefinitionsFromMem), GoGrass.c (Grass_LoadNetworkData).
