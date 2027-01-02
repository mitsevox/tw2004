# The map of the game's source

What each part of Tiger Woods PGA Tour 2004 (GameCube) does, and which files in `src/` make it.
Every file's first comment says what it does; this page groups them and says where each name comes
from. Anything not proven is marked *(unverified)*.

Not EA game code, and not mapped here: the Nintendo SDK, the MSL C library, the Metrowerks runtime
and MetroTRK are built from public decomps in `extern/` (the `progress_category="sdk"` libraries in
`configure.py`); `src/dolphin/gba/` is the SDK's GBA library.

## Start here

| To see | Read |
|---|---|
| The entry point | `main()` in `Main.c`: the boot list, `GoEntry.c`'s loop, the shutdown list |
| The game's state machine | `GoEntry.c` `MA_vMain`: a switch on `gSession.nGameType` (table below) |
| One frame | `gomainloop.c`: `GO_vRunMainLoop` is the frame loop, `GO_DrawGameTypeFrame` picks the game type's frame, `GO_vRenderInGame` draws a round's frame, the `GO_Run*Hooks` functions run the shader types' hooks at each point of a frame |
| A shot, start to finish | `gomainloop.c` calls `STATEMAIN_Update` (`statemain.c`) each frame, which runs `GOLFERSTATE_Update` (`StateGolfer.c`): each player's golfer state (`stateFunc.c`, `STATEFUNC_*`). `STATEFUNC_Swing*` drives `Swing.c`, which launches the ball with `Physics_ShotImpact` (`Physics.c`); `GM_BallHit` and `GM_Update` (`GameMode.c`) keep the round's turns and strokes |
| A round's rules | `GameModeCore.c` `GM_SetModeType` fills `gpGame`'s callbacks (`GameState`, `include/golfer.h`) with defaults, then calls the game mode's own setup (`GameMode*.c`) |
| The menus | `uiProcessInterface.c` runs the UI; the screens run on EA's UI Studio library (`UIStudio.c` is the core, `UISStack.c` `UISStackProcess` the script interpreter); menu messages land in `FE_MessageTable.c`, a round's in `GameUICommands.c` |
| Loading anything from disc | `UStream.c` (the chunked `.hog`/`.gcb` streamer; `docs/game/formats/ctrl-container.md`), handlers registered per chunk type, file lists in `StreamManager.c` |
| Shared headers | `include/engine.h` (services), `include/game.h` (round, modes), `include/golfer.h` (players, golfers, `GameState`), `include/character.h`, `include/camera.h` |

`gSession.nGameType` (the outer loop in `GoEntry.c`; `GAME_MODE_e` in `include/golfer.h`): 0 boot
decision, 1 start-up screens, 10 start the front end, 3 front end, 4 start a round (`GO_vInitIG`), 5 load a hole (`GoHoleLoader.c`),
6 play (the frame loop), 7 after the frame loop ends (back to 5 when another hole load is asked
for, else 8), 8 shut the round down, 12 reset the console, 13 leave, 9 an error (no code sets 13 or 9). Each type's
step is a call into `gomainloop.c` (`GO_vInitFE`, `GO_vInitIG`, `GO_vRunMainLoop`...).
The game *mode* (stroke play, skins...) is a different number, `gpGame->nMode` (`GM_GetModeType()`);
see [Game modes](#game-modes).

## Glossary

| Term | Meaning |
|---|---|
| `LL` | EA's low-level layer: the GameCube side of display, files, textures, fonts, pictures, video (`LLDisp_Gc.c`, `LLFileIO_Gc.c`...). `_Gc` marks a GameCube-specific file (EA's own suffix) |
| `U` | EA's utility layer (`UStream`, `UMemPool`, `UKernel`, `UObject`, `UFont`...), in EA's 2002 source tree too. What the letter stands for is *(unverified)* |
| `Go` | EA's prefix on the golf engine's files (`GoEntry`, `gomainloop`'s `GO_vInitIG`, `GoTerrain`, `GoCamera`...; TW06 keeps them under `golf/`). The meaning of the letters is *(unverified)* |
| `GoShaderObject*` | the "shader objects": course geometry drawn by type through a table of hooks (`gSDShaderObjectInterfaces`, engine.h), one row per type (prelit/UV-animated, particles, glows, rain, grass...) |
| `hws` | EA's prefix on the skin-description files (`hwsBurn`, `hwsRender_Gc`...); meaning *(unverified)* |
| `ska` / `SKA` | the skeletal animation code (`skalib.c`, `ska_shared.c`, `TSKABlendData`) |
| CrAP | Create-A-Player, the golfer editor (`FE_CrAP*`, `fe_craputils.c`) |
| SitDev | the situation scripts: commentary, sounds and music triggered by what happens in a shot (`SitDev*.c`) |
| UIS / UI Studio | EA Tiburon's IStudio menu library (`UIS*.c`, `UIStudio.c`) |
| EASB | EA Sports Bio, EA's cross-game player profile on the memory card |
| `fn_8XXXXXXX`, `lbl_8XXXXXXX` | a function or global not named yet, by its address |
| `n290`, `pfn3C`, `u04`, `b0F` | struct fields not named yet: a type letter and the field's offset. `unkXXX` is space no code touches |
| `// fake match:` | a compiler trick that reproduces EA's bytes (a filler function, a dead store, a register pin); logic unchanged, tagged so it can be removed later |
| Generated units | `AXComp.c` and `DSPCode.c` (SDK data) and the game's asset fragments are generated from your own `main.dol` at build time (`tools/build/gendata.py`), never committed (`docs/workflow.md` "Units generated from main.dol") |
| *(... unverified)* | a file boundary that nothing proves: the functions there went to the neighbour the evidence favours, and the commit that moved them gives the evidence for and against (`docs/audit-process.md`, "Folds and other code moves") |

In the file tables, **Name** says where the file name comes from: **EA** EA's own name in this
binary (an assert or file string); **T6** / **T7** EA's file name in Tiger Woods 2006 / 2007, whose
functions match these; **T03** / **T05** a source path in Tiger Woods 2003 / 2005 (EA's file string
there); **M03** Madden NFL 2003's debug symbols; **ours** a name we chose for what the file does;
**ph** a placeholder named after its address (`CodeXXXXXXXX.c`), its original file unknown.
Files are listed in link order (address order) within each group.

## Subsystems

- [Boot and game flow](#boot-and-game-flow)
- [Core services: memory, math, files, streaming, input](#core-services)
- [Rendering](#rendering)
- [Shader objects and effects](#shader-objects-and-effects)
- [Cameras](#cameras)
- [The course: terrain, objects, collision](#the-course)
- [Ball physics](#ball-physics)
- [Golfers: players, AI, swing, golfer states](#golfers)
- [Characters: models, skeletons, animation](#characters)
- [The round](#the-round)
- [Game modes](#game-modes)
- [Career: PGA TOUR season, calendar, ladder, money](#career)
- [Situation scripts and commentary](#situation-scripts-and-commentary)
- [Front end and UI](#front-end-and-ui)
- [EA UI Studio library](#ea-ui-studio-library)
- [Movies](#movies)
- [Audio](#audio)
- [Save data, memory card, EA Sports Bio, GBA link](#save-data)
- [Disc](#disc)

### Boot and game flow

`main` initialises the systems, runs the outer loop in `GoEntry.c` and shuts everything down.
The outer loop moves between start-up screens, the front end and rounds (`gSession.nGameType`);
`gomainloop.c` starts and stops every system for each of those and runs the frame loop.

| File | Name | What it is |
|---|---|---|
| Main.c | T7 | `main()`, with the boot-time init list it calls first and the shutdown list it calls last |
| GoEntry.c | EA | the outer loop over `gSession.nGameType` |
| GoSignature.c | T6 | the start-up check for the disc's signature file `Signat.sig` (linked late, before SkinBurn.c) |
| globals.c | T7 | the session: its start values, the default options, the players' golfers and styles |
| gomainloop.c | T6 | the main loop: every system's start-up and shut-down, the frame update, the render passes |
| GoHoleLoader.c | T7 | the hole loader: streams a hole's files in and sets the systems up for it |
| Demo.c | T7 | the demo round the menus start (`DEMO_Start`: four fixed set-ups) and the two-minute count of the E3 show demo, which nothing turns on |
| ScreenClear.c | ours | darkens the screen with a black full-screen quad over 1, 2 or 30 frames as the start-up state ends |

### Core services

Memory, math, random numbers, the file and stream loading, the controllers and the clocks: the
services the rest of the game calls (most are declared in `include/engine.h`). Most of it sits
early in link order (0x80005628-0x80013720), between the LL rendering files.

| File | Name | What it is |
|---|---|---|
| LLMem_Gc.c | ours (after TW06 `llmem_xbox.c`) | memory copy, fill and compare |
| LLMem.c | T7 | the main-memory heap made from the OS arena |
| LLFileIO_Gc.c | EA | disc file reads, from a queue run by a reader thread |
| MathQuat.c | T7 | quaternion rotations (slerp, products, matrices, Euler angles); the float sin, cos, acos, asin and sqrt |
| UCirc.c | T7 | the game's own heap (one ~20 MB block, sorted free spans, blocks from either end) |
| UMatFlt.c | T7 | 4x4 float matrices (copies, transposes, Euler angles, inverses, the projections) and four-float vector helpers; atan2f, fabsf, fabs |
| UMath.c | T7 | the math module's start-up and shut-down (a log2 table nothing reads); logf |
| UMemPool.c | EA | pools of fixed-size nodes carved from one block of the game's heap |
| urandom.c | T6 | three random-number streams (lagged Fibonacci), uniform and normal floats |
| URes.c | EA | the resource list: the stream objects kept once delivered, found by type and id |
| FETextureMgr.c | EA | the front end's `'txf2'` texture banks, found by a texture's name; the loading bar's texture and the loading screen's picture (`'load'`); `GM_GetModeType`, `FEtm_PackName` |
| UStream.c | EA | the streaming asset loader (CTRL/SHOC/SONO chunk files `.hog`/`.gcb`), async DVD reads into 18 buffers |
| ObjCounter.c | ours | counters of the live course objects made from an actor; nothing makes one, so they never count *(unverified which file)* |
| RPN.c | ours | the interpreter of the byte-code scripts in stream files: which objects to load, what a hit or released course object does *(unverified which file)* |
| StreamManager.c | T6 | the stream manager: a file list per kind of stream (round, front end, loading screen, menu golfer, global data, start-up, hole), the chunk handlers each kind registers, and streaming a list behind the loading screen |
| LLInput_Gc.c | ours (after TW06 `llinput_xbox.c`) | the four controllers: buttons, sticks, triggers, rumble |
| LLInput.c | T7 | the game's own buttons and the pad button each one is |
| UByteSwap.c | T7 | copies little-endian disc data while swapping byte order |
| LLTime.c | T7 | the clock and its stopwatch counters (`TI_*`) the main loop times frames with |
| LLMath_Gc.c | ours (after TW07 `LLMath_PS3.c`) | paired-single vector and matrix helpers used everywhere |
| LLRTClock_Gc.c | ours (after TW07 `LLRTClock_PS3.c`) | the console's date and time, read from the OS clock as numbers |
| LLRTClock.c | T7 | the console's date and time as one line of text, for the front end |
| GoARAM.c | EA | audio RAM: set-up, heap and the DMA queue (front end, memory card and animation park data there) |

### Rendering

Setting up the display, render cameras and viewports, textures and fonts, and drawing the course,
lights, shadows and screen effects through the GameCube's GX. Characters' skins are drawn by the
files in [Characters](#characters).

| File | Name | What it is |
|---|---|---|
| LLDisp_Gc.c | EA | the display: video mode, image buffer, CPU/GPU sync, copying each frame out |
| LLObj_Gc.c | EA | a model's mesh tree from its stream data; bounding-sphere visibility tests; the parts' type-function dispatch and the camera getters *(its last two functions: file unverified)* |
| LLTex.c | EA | texture banks from `'txf '` objects; the GPU stages that draw with a bank's texture |
| LLTexGrp.c | EA | the list of loaded texture banks; find a texture by its packed name |
| LLFont.c | EA | the font renderer (`'sfn '` fonts); the wrappers for `GXBegin` and `GXEnd` |
| UFont.c | EA | the text layer over LLFont.c: six font slots, queued or immediate text |
| RenderAccessors.c | ours | a viewport's rectangle, a render context's viewport; the depth and alpha test setters and the flush that hands them to GX *(unverified which file)* |
| GoRenderCtx_Gc.c | EA | the render contexts: a lens, a frame buffer and the part of it drawn into, with their matrices; the 2D view's color and quad helpers |
| LLDisSt_Gc.c | ours (after TW06 `lldisst_xbox.c`) | the display state: depth, blending, fog, matrices and texture, sent to the GPU when they change; a pool of display-list buffers |
| LLPrims_Gc.c | ours (after TW06 `llprims_xbox.c`) | the 2D view (viewport, screen size, scale) and the primitives drawn in it |
| GxUtil.c | ours | the alpha mask (a half-size copy of the screen's alpha), rectangle alpha clear, texture object set-up |
| GoRenderSurface.c | EA | the render surfaces: the screen's and the screen copy's buffer |
| GoTerrain.c | EA | the terrain renderer: the hole's ground and objects in draw lists by distance and LOD; animated trees, crowd, flag |
| GoPostFx.c | EA | screen effects over each view: fade, blur, focus (vignette), dimming, and the copy of the screen they use |
| DepthField.c | T6 | depth-of-field blur |
| UObject3D.c | EA | a model from a stream object; a recorded display list of renderer state |
| GoFrameBuf.c | EA | a frame buffer's size and scale |
| GoLighting.c | EA | the scene's lights: a pool of 25, loaded into GX (four directional lights and an ambient one) |
| GoFog.c | T6 | the distance fog, blended by the camera's heading |
| GoCamera.c | EA | a render camera's lens: field of view, position, target, matrices |
| GoViewport.c | EA | a viewport (13 floats) |
| GoLightFogEnv.c | T7 | the light-fog environments: a fog and five lights each, filled from the hole's data (`LF_*`) |
| goballfx.c | T6 | the ball markers: a quad in each player's color, on the ground under the ball |
| GoBallShadow.c | T7 | the balls' shadows: a gray quad with the "shadow" texture on the ground under each ball |
| SunFlr_Gc.c | EA | the sun flare's GameCube part: depth around the sun, how much is visible |
| GlowMgr.c | T7 | the glows' set-up, shut-down, per-view update and drawing, for gomainloop.c |
| SunFlr.c | T7 | the sun flare: its description tables, set-up, each view's update (nothing draws it) |
| SFXGlow.c | T05 | a list of glows that change size, fade and are freed; nothing adds one |
| GoGreenGrid.c | EA | the grid drawn over the putting green |
| shadow.c | EA | the golfers' and skeletal objects' shadows, each drawn into a 256x256 texture with its own camera, then over the ground |
| BallGlow.c | T6 | the glows round each view's ball in speed golf |
| GoBreakLine.c | EA | the putt's break line on the green |
| LLDynTex.c | EA | textures rewritten while shown (golfer models, user logos), streamed in from the character file |
| GoGrass.c | EA | the grass: its stream handler, parameters, a 256x256 grass texture drawn with its own camera |

### Shader objects and effects

Course geometry is drawn as "shader objects", a table of hooks by type
(`gSDShaderObjectInterfaces`, engine.h). Particles, rain and the ball's effects sit here too.

| File | Name | What it is |
|---|---|---|
| weather.c | T6 | the hole's weather: picked from the option and the course's odds; starts and stops the rain (PsMgr.c) and the wet turf *(last two functions' file unverified)* |
| GoShaderObjectContainer_OBFData_Gc.c | EA | a model's vertex arrays, copied from its file's chunks; the static hooks of the prelit textured type *(the last three functions' file unverified)* |
| GoShaderObject_PrelitTextured_Gc.c | ours (after TW06) | its dynamic hooks: a prelit, textured mesh on a dynamic rendering buffer |
| GoShaderObjectCommon_DynamicRenderingBuffer_Gc.c | ours (after TW06) | the vertices of meshes their owners rewrite as they are drawn; the static hooks of four shader types (EA's header name `GoShaderObjectCommon_DynamicRenderingBuffer_Gc.h`) *(first function's file unverified; TW06 has a file for each of the four types)* |
| GoShaderObject_PrelitRGBAUVAnimation_Gc.c | ours (after TW06) | its static hooks: a display list whose texture scrolls *(last function's file unverified: the split from the next file follows TW06's file per shader type, not this game's data)* |
| GoShaderObject_PrelitTexturedMorph_Gc.c | ours (after TW06) | its static hooks: a display list whose vertices morph *(first function's file unverified, as above)* |
| GoShaderObject_PrelitUVAnimation_Gc.c | EA | prelit geometry with scrolling textures; the shader object system's start and shutdown, and its table of hooks |
| GoShaderObjectCommon_ShaderObjectsData_Gc.c | EA | builds the display lists that draw shader objects |
| GoShaderObjectCommon_TexAnimManager_Gc.c | EA | scrolling-texture matrices |
| GoShaderObject_Particle_Gc.c | EA | the particle shader object: the particles' buffers, emitting, aging and drawing them |
| GoShaderObjectCommon_MorphAnimManager_Gc.c | EA | the manager of the morph animations, which move vertices of model parts |
| GoShaderObject_Glows_Gc.c | EA | the glows' shapes and drawing |
| GoShaderObjectCommon_RenderingMethod_Gc.c | ours (after TW06) | the vertex format and the GX primitives of the shader objects' dynamic meshes *(TW06's file is `goshaderobjectcommon_renderingmethod_xbox.c`)* |
| ColGlow.c | T6 | the list of glows to draw this frame, drawn through a glow shader object |
| UFstPart.c | EA | particle emitters |
| PsMgr.c | EA | weather particle effects (only the rain on GameCube) |
| PsBallFx.c | EA | the ball's particle effects and sand trail |
| GoShaderObject_Rain_Gc.c | EA | rain streaks and splashes |
| GoShaderObject_Grass_Gc.c | EA | the grass shader object: rows of upright grass over the terrain |
| GoShaderObject_PrelitTexturedLine_Gc.c | ours (after TW06) | its hooks: PrelitTextured's, but a fill with no draw list is a line strip (the green's grid) |

### Cameras

Each view on screen has a camera controller. The golf cameras pick a mode for each moment of a
shot, and camera scripts move the camera between the shots and sequences the dynamic-camera files
describe; static cameras and fly-bys come from the course data.

| File | Name | What it is |
|---|---|---|
| GoViewCont.c | T6 | the four views: render camera and camera controller each |
| GoDynamicCam.c | EA | camera shots, sequences and choices from the camera files, picked by situation |
| GoCamScripts.c | T7 | camera scripts: move from shot to shot, keep above ground, aim at ball and pin |
| GoCamCont.c | T6 | each view's camera controller: camera mode, idle state |
| GoStaticCam.c | EA | the course's static cameras and fly-by routes (`'Cact'`, `'CAMC'` objects) |
| GoCamTuningVars.c | EA | the camera tuning values |
| GoComicCam.c | EA | the comic-book camera: the shot shown in panels |
| GoGolfCam.c | EA | the golf cameras: each mode's init and per-frame process |
| CamUtils.c | T6/T7 | the camera paths' maths: Catmull-Rom splines through shots, a fly-by's timing curve, points between two points or swung round a centre |

GameEffects.c (the GameBreaker letterbox and slow motion) is in [The round](#the-round).

### The course

The hole's ground, its objects (trees, crowd, animals, course objects) and its collision data,
all arriving as stream chunks when a hole loads.

| File | Name | What it is |
|---|---|---|
| UNetwork.c | T7 | the hole's networks (out of bounds, free-drop areas, commentary zones, the AI's aim points, the grass) from `'Cnet'` objects, handed to the loader registered for their type; outline tests |
| GoDynObj.c | EA | the per-frame update and draw of the course's dynamic objects, and what play puts on the course: the players' balls with their logos, shadows and markers, the tees, divots, divot holes and pitch marks, the target games' targets; their models' stream handlers (`'TEO '`, `'BALL'`) |
| UObject.c | EA | a drawable object: three matrices, a model with up to four LODs |
| UKernel.c | EA | the kernel's list of the course's dynamic objects |
| GoDynObjBase.c | ours | the base type of dynamic object, the one that turns at a steady speed, and each type's handler |
| GoAnimalActors.c | T6 | the animals on the course |
| GoDynObjTypes.c | ours | the handlers of dynamic object types 6 (pin) and 9 (sound), which no object reaches |
| GoTerrainCollision.c | T6 | the ground as collision data: drops, heights, normals, surfaces; the ball against ground, pin and objects |
| TerrainGround.c | ours | the ground strips under the golfer's shadow; the supporting triangle, its height and surface under a point |
| CourseInfo.c | EA | the course table (`'CRI '`: 18 holes' par, wind, tees) and the compilation courses (`'CMPS'`) |

Also here by subject: `GoTerrain.c` (drawing it), `GoGrass.c`, `GoHoleLoader.c` (the hole loader).

### Ball physics

The ball's flight, bounce and roll, in yards and ticks of 1/60 s, against the surface table.

| File | Name | What it is |
|---|---|---|
| MaterialTypes.c | T6/T7 | the surface table `gSurfaceTypes` and a surface's row in it (`MaterialTypes_getMaterialID`) |
| Physics.c | T6/T7 | the strike, flight, roll, collision, the cup, simulation (`Physics_*`) |
| Wind.c | T7 | the wind |
| DynObjBallHit.c | ours | the ball against the dynamic objects' bounding spheres (`DynObj_FindBallHit`, for Physics.c) |

### Golfers

The players and their golfers: the CPU's shot planning, the clubs, the human's swing, aiming and
ball placement, and the golfer state engine that steps each player through a shot
(`GOLFERSTATE_*`, `STATEFUNC_*`: pre-shot, set-up, swing, watching the ball, the green...).

| File | Name | What it is |
|---|---|---|
| ai_brain.c | T6 | planning a shot (`AIBrain_*`): the club, kind and power for a target; a CPU's attributes for the shot, its rehearsal (`AIBrain_Think`) and the error its skill adds (`AIBrain_ScrewItUp`) |
| AI_Core.c | T7 | where a golfer aims: the hole's aim points (`AI_Targets*`), the CPU's choice among them (`AI_ChooseTarget`), setting and nudging a target |
| Expert.c | T7 | planning a shot (`EXPERT_*`): the clubs for a shot kind and their reach, the kind, club, stance, power and aim; the lucky-shot odds (`EXPERT_Perfect`) |
| GamePlayer.c | T7 *(unverified)* | the golfers' table and the round's players (`PLR_*`): who controls them, their bags; the phantom (`AICore_Phantom*`), the CPU's try at a human's shot behind the caddie's putt tip and the lucky shot |
| Swing.c | EA | the stick swing: phases, miss, power, attributes; club trail, boost display |
| StateGolfer.c | T7 | the golfer state engine: each player's state stack (`GOLFERSTATE_*`) |
| statemain.c | T7 | the main state machine (`STATEMAIN_*`): front end or in-game; in-game runs `GOLFERSTATE_Update` |
| stateFunc.c | T7 | the golfer states' enter/update/exit callbacks (`STATEFUNC_*`, 27 states) |
| Target.c | T7 | the aim marker, aim-point and ball-placement controls, where a ball may be placed |
| emotion.c | T6 | the golfers' emotions, from setting up a shot to the reaction they play after it, and the crowd's suspense meter |
| Replay.c | EA | shot replay / take-back: saves player and conditions before a shot |
| CaddieTips.c | T7 | tips shown as a swing starts |

### Characters

The animated golfer on screen: building the character from its file, its skeleton, IK and bone
chains, skinned meshes and their parts and morphs, the animation libraries, blending and clip
choice, and the golfer's streamed textures and clothes.

| File | Name | What it is |
|---|---|---|
| char.c | EA | the character object: built from `'CHR '`, animation, bones, ground placement, leg IK, textures and clothes |
| char_tex_manager.c | T6 | `#include`d into char.c: puts the user logos on a golfer's model |
| mtalib.c | EA | the morph animation libraries: the `'MAL '` banks, setting a pose's morph weights; the bone names |
| SKA.c | EA | a function that frees a clip; nothing reaches it in play |
| ska_shared.c | T6 | decoding clip frames into bone rotations, blending; loading a clip from disc |
| skalib.c | EA | the animation library: SAL libraries and BNK clip banks in three slots, clip choice |
| Skeleton.c | EA | the skeleton: IK chains and weights, per-bone factors |
| CharRend.c | T6 | drawing the characters: a skin posed for the frame, its lights, its parts and its shadow *(where the file ends is unverified)* |
| Skin.c | EA | a skinned model: made from its file, its rest pose, bone matrices and morph weights, and freeing it; the screen copy's globals *(where the file starts and ends is unverified)* |
| AnimBlender.c | EA | blend trees (`TSKABlendData`) and the animation player (`TSKATime`) |
| char_state.c | T6 | the golfer's animation state: clip-group blends, idle and emotion updates, queued state changes |
| char_skin.c | T03 | in a single view, which golfer's body skin has its render data; six empty hooks *(where the file starts is unverified)* |
| AnimStream.c | EA | reading the pre-shot and reaction clips from disc as they play (always turned off); packed name codes |
| SkinPart.c | EA | a skin's parts (e.g. the glove), variants, options and sets |
| CharSliders.c | EA | the created golfer's body and face sliders: definitions, bone scales and morph-target weights |
| hwsBurn.c | EA | "burns" a skin description into one block |
| hwsMaterial_Gc.c | EA | a skin's materials and their textures |
| hwsOverride_Gc.c | EA | per-channel overrides of a skin's channels |
| hwsRender_Gc.c | EA | the GameCube skin renderer |
| DynChain.c | EA | bone chains that swing on their own (ponytail, chest, trouser legs, sleeves) |
| SkinMorph.c | EA | morph targets applied in a 16.16 fixed-point work area |
| SkinBurn.c | EA | "burns" a skin down to its chosen look: drops the matrices it no longer uses, packs its model |

### The round

A round's bookkeeping and flow: turns and strokes, hole set-up, the HUD's flow, messages to the
front end, statistics, the hole contests and the GameBreaker effects. From GameHoleContests.c on,
these files and the game modes sit together (0x800D9E14-0x80102AC8).

| File | Name | What it is |
|---|---|---|
| AnalysisUtilities.c | T7 | per-player round analysis: what holing the ball would do, distances, counts and runs of holes by score |
| GameHoleContests.c | ours | longest drive, closest to the pin, hole-in-one contests |
| GameEffects.c | T6 | slow motion, the GameBreaker, heartbeat rumble, time rate |
| GameMode.c | T7 | turns, strokes, mulligans, post-shot reaction, walking to the ball (`GM_*`) |
| GameModeCore.c | T7 | the round's rules and state: a game mode's set-up, courses and holes, scores, stroke limit, mixed-course rounds |
| GameUI.c | T7 | the in-round display flow: HUD messages, end-of-hole and end-of-round screens |
| GameMessages.c | ours | the game's messages to the front end (a message id plus values) |
| SpudUI.c | T7 | the HUD's special statistic display: which statistic to show, and the numbers per player |

### Game modes

Each mode fills `gpGame`'s callbacks (`GameState`) from `GameModeCore.c` `GM_SetModeType`. Modes by
number (`gpGame->nMode`); several reuse another mode's callbacks.

| Mode | File | Name | What it is |
|---|---|---|---|
| 0 | GameMode_Stroke.c | T6 | stroke play (modes 9, 12..17, 22, 23 reuse some of its callbacks) |
| 1 | GameMode_Match.c | T6 | match play with sudden-death playoff |
| 2 | GameMode_Skins.c | T6/T7 | skins |
| 4 | LadderedMode.c | T05 | the 25-event ladder's matches |
| 5 | PlayNowMode.c | T03/T05 | the Play Now challenges: 83 (`'PLY '`); also run by mode 24 |
| 6, 7 | GameMode6.c, GameMode7.c | ours | two-player speed golf, at match play (6) and on event points (7); their setup, on GameMode8.c's code |
| 8 | GameMode8.c | ours | speed golf (time plus 3 per stroke) |
| 9 | GameMode_Practice.c | T7 | practice: chosen holes, the ball placed by hand for each new shot |
| 10 | GameMode_Replay.c | T7 | replaying a saved shot |
| 11 | GameMode11.c | ours | the lessons |
| 12 | GameMode12.c | ours | stroke play with points for special surfaces |
| 13..17 | GameMode_SkillZoneBase.c | T7 | the code the target games share |
| 13 | GameMode_SkillZoneTimed.c | T7 | the timed target game |
| 14 | GameMode_SkillZoneCapture.c | T7 | a two-player target game (claim 5 targets) |
| 15 | GameMode_SkillZoneHorse.c | T7 | HORSE on the targets |
| 16 | GameMode_SkillZoneTarget.c | T7 | 20 balls at the targets in any order |
| 17 | GameMode_SkillZoneTargetToTarget.c | T7 | the targets in order with 5 balls |
| 18 | GameMode_Stableford.c | T6 | modified Stableford |
| 19 | GameMode_BestBall.c | T6 | two-against-two best ball stroke play |
| 20 | GameMode_FourBall.c | T7 | two-against-two best ball match play |
| 21 | GameMode_AlternateShot.c | T7 | two-against-two alternate shot |
| 22 | GameMode22.c | ours | long-drive contest |
| 23 | GameModeDriver_PGATour.c | T6/T7 | the PGA TOUR season (see [Career](#career)) |
| 24 | GameModeDriver_RealTimeEvents.c | T6/T7 | real-time events on the calendar (see [Career](#career)) |
| 25 | GameMode_Battle.c | T7 | two-player match play; the hole's winner takes a club |
| 26 | GameMode26.c | ours | two-player long-drive race |

Link order in the block: AlternateShot, Battle, BestBall, FourBall, Match, 5, 9, DriverPGATour,
RealTimeEvents, Replay, GameTargets, 14, 15, 16, 17, 13, 2, 6, 7, 8, Stableford, 12, Stroke, 11, 4;
GameMode26.c and GameMode22.c sit later.

### Career

The long-term modes and their menus: the PGA TOUR season and its simulated field, the career
calendar with its real-time events, the ladder map, and the money and trophy balls in the save profile.

| File | Name | What it is |
|---|---|---|
| Calendar.c | T7 | dates for the tour season: day numbers, weekdays, today's date, date strings |
| Earnings.c | EA (TW2003 source tree) | money and trophy balls: prize table (`'ERN '`), payouts and multipliers, bonus rules, saved replays |
| CalendarScreen.c | ours | the career calendar screen's callbacks |
| FE_Calendar.c | T7 | the calendar's per-mode driver tables and the month grid |
| PGATourSimulation.c | T6 | the tour field, entrant scores, season statistics and rankings |
| fe_stats.c | T6 | the PGA TOUR statistics screen |
| FE_CalendarPopups.c | T7 | the panel of a calendar day's event details |
| GameMode4Menu.c | ours | the ladder map screen's messages |
| LadderMap.c | ours | the ladder map's rules: regions, nodes, cursor moves |

Also: GameModeDriver_PGATour.c, GameModeDriver_RealTimeEvents.c, LadderedMode.c (the ladder), PlayNowMode.c
(challenges) in [Game modes](#game-modes), and FE_PGATourMessages.c in the front end.

### Situation scripts and commentary

When something happens in a shot, `event.c` runs that event's handler; most queue the moment for
the situation scripts, which test the situation (lie, score, mode, zones) and fire commentary
lines, sounds and music. The SitDev files sit together at 0x800BB0A8-0x800BD894.

| File | Name | What it is |
|---|---|---|
| event.c | T6 | the game's event handlers (`EVENT_Trigger`) |
| SitDev.c | T7 | the commentary scripts' state block, their loaders, and the event queue they react to |
| SitDevMisc.c | T6/T7 | the struck ball's watcher, the emotion flags, draws without repeats, the event place and mode bit |
| SitDevFile.c | EA | loading the situation scripts: byte-swapping them and binding their tables |
| SitDevCommentaryZones.c | T6/T7 | the hole's commentary zones and the zone test |
| SitDevStateVector.c | T6/T7 | the values the scripts test (golfer, shot, ball, hole) |
| SitDevTrigger.c | T6/T7 | running a situation's actions (commentary, crowd reactions, GameBreakers, the golfer's emotions) |
| SitDevSignedValues.c | ours | data only: which state values the scripts compare as signed |

### Front end and UI

The menus (front end) and the in-round screens. `uiProcessInterface.c` runs the loaded UI file;
screens send numbered messages that `FE_MessageTable.c` (front end) or `GameUICommands.c` (in a
round) answer. The menu screens themselves run on the [EA UI Studio library](#ea-ui-studio-library).

| File | Name | What it is |
|---|---|---|
| fe_craputils.c | T6 | the Create-A-Player data in a save profile, unlocks, name lists |
| FE_Manager.c | EA | the front end's manager: set-up, movies, the profile being edited, the created golfer |
| FE_MessageTable.c | ours | the menus' message table (770 slots) |
| GameUICommands.c | ours | the commands the UI sends during a round (214 slots) |
| FEgolferanim.c | EA | the golfer animated on the menu screens |
| uiLoadFile.c | EA | loads the menu UI's files |
| uiProcessInterface.c | EA | runs the UI: controllers, commands, fades, number formatting |
| uiPicture.c | ours | decodes and frees the pictures in the UI file's picture table *(both ends unverified)* |
| uiProcessPolygon.c | T7 | the UI's polygon element, the loading screen and its progress bar, the start-up movies |
| uiText.c | ours | the UI's text element *(last function's file unverified)* |
| uiTransform.c | EA | the UI's transform stack *(first function's file unverified)* |
| uiObject.c | T7 | 3D objects the in-round UI draws: the power boost and spin display |
| StartupMessages.c | ours | the start-up screens' messages (23 slots): card checks, built-in sounds, the disc change |
| uiEATrax.c | T03/T7 | the EA Trax music display (song names sliding in) |
| FEObject.c | T7 | the ball models and logo on the Create-A-Player golfer (`'TEO '`, `'BALF'`) |
| uiArc.c | ours | a UI arc or circle element |
| FE_CrAPDB.c | EA | the Create-A-Player database (`'CR_A'`, `'CR_S'`) |
| fe_hints.c | T6 *(unverified)* | sends the menus the messages that fill the EA Sports Bio screens *(where the file starts and ends is unverified)* |
| FE_CrAPMessages.c | T6/T7 | the Create-A-Player screens' message handlers |
| FE_PGATourMessages.c | EA | the PGA TOUR menus: leaderboard, schedule, wrap-up, wins |
| FE_TrophyRoom.c | ours | the trophy room: which awards are won, and when; sits just before GameMode22.c |
| FE_LogoDesign.c | EA | the logo editor, and a logo laid out as a texture |

### EA UI Studio library

EA Tiburon's IStudio library (TW2005's paths: `Code/Tiburon/IStudio/`), the runtime the menu
screens are built on: loaded screens, an action stack, byte-code scripts, rate functions. Built
with one library-wide flag set (`UIS_CFLAGS` in `configure.py`). Header: `include/frontend/uistudio.h`.

| File | Name | What it is |
|---|---|---|
| UISActionProcess.c | M03 | the action stack: screen loads, activations, events and hints queued to run later |
| UISError.c | M03 | the error callback |
| UISEvent.c | EA | the rate functions: each moves a screen variable to a target over time, or only runs a script at a set rate |
| UISStack.c | M03 | the script interpreter (`UISStackProcess`) |
| UIStudio.c | EA | the core: set-up, loading, activating, drawing and unloading screens; sending events |
| UISUtils.c | M03 | finding screens and handlers, running a handler, text formatting, hints |

### Movies

The movie player (intro, credits, golfer bios) and EA's MAD picture and movie format.

| File | Name | What it is |
|---|---|---|
| LLPict_Gc.c | EA | the pictures the menus, loading screens and movies show: a MAD picture or movie frame into I8 textures |
| LLVideo.c | EA | the movie player: MPG2 chunks queued for the decoder |
| LLPictInt.c | EA | decodes a `"MADk"` picture file |
| maddec.c | EA | the MAD block decoder: bit reader, code tables, macroblocks |
| maddeca.c | EA | the MAD decoder's coefficient (run and level) decoder |
| madidct.c | EA | the MAD decoder's inverse DCT |
| rcmp_mad_codec.c | EA | the MAD movie decoder's frames: chunks read, each decoded into a frame, frames handed out |

Also: `hlaudmovie.c` (a movie's sound), `uiProcessPolygon.c`.

### Audio

EA's sound engine: a table of playing sounds, emitters placed in the world, tracks that are
either sequenced or streamed from disc, voices on the GameCube's hardware, and the game's side
that drives it all. The block sits at 0x800A3E3C-0x800AF324 (uiObject.c among it), with the
GameCube's side of it (AudHwVoice.c, AudAram.c, AudBootSound.c) right after and AudLock.c, UAudMemStack.c and UAudMem.c a little later. Headers: `include/core/gameaudio.h`, `audtrack.h`, `audcontainers.h`, `audhardware.h`.

| File | Name | What it is |
|---|---|---|
| AudEngine.c | ours | the engine as a whole: its start-up, pause, mutes and submix volumes. Its start (Aud_InitOnce) is unverified |
| AudMic.c | ours | the game's side of the listeners: their count and reverb presets. Its start (Aud_MicInitOnce) is unverified |
| GameAudio.c | T7 | the game's side of the sound engine: the swing and the ball, the crowd, the commentary, the music, the weather |
| AudSession.c | ours | the game's calls for stream choice, a movie's sound, the built-in sounds and the sessions. Its start (Aud_EmiSetTrackStream) is unverified |
| hlaudemitter.c | T6 | 256 sound sources, one per emitter instance; 3D volume, pan and doppler |
| HLAudMaster.c | T7 | master settings: 32 submix volumes and mutes |
| hlaudmic.c | T6 | listeners: their count and reverb preset |
| hlaudmovie.c | T6 | a movie's stereo sound on two voices |
| hlaudsession.c | T6 | sessions; sound banks, stream file and buffer |
| hlaudtrack.c | T6 | 32 tracks, priority list for stealing |
| hlaudtrackseq.c | T6 | the sequencer (event-played tracks) |
| hlaudtrackstm.c | T6 | streamed tracks (music, long sounds) through ARAM |
| hlaudvoice.c | T6 | voices over AudHwVoice.c's hardware voices |
| hlaudemitterpool.c | T6 | 256 emitter instances |
| UAudContainers.c | T6 | list, queue and pool containers |
| AudReverb.c | ours | the aux A effect: reverb or delay |
| AudHwVoice.c | ours | the 50 hardware voices, and the mixer callback that hands their settings to the GameCube's sound library |
| AudAram.c | ours | DMA into the audio RAM (ARAM), and the sound engine's ARAM heap. Its start (the AudDma_ functions) is unverified |
| AudBootSound.c | ours | the two sounds built into the program. Its start (BootSound_InitModule) is unverified |
| startUp.c | EA | the boot memory-card checks and the `'LEGL'` pictures |
| UAudVector.c | T7 | the sound engine's vector length estimate without a square root (hlaudemitter.c's distances) |
| AudLock.c | ours | the sound engine's mutex and semaphore |
| UAudMemStack.c | EA | the sound engine's stack allocator |
| UAudMem.c | T7 | the sound engine's memory: 384 KB of main memory run as a stack |

### Save data

Save profiles and their unlocks, the memory card, EA's shared file library (tag files with CRC32
and an XOR cipher), EA Sports Bio, and the Game Boy Advance link.

| File | Name | What it is |
|---|---|---|
| user.c | EA | the save profiles: their memory, a new profile's set-up, and the cheat codes' unlocks |
| MC_Gc.c | EA | the GameCube memory card layer (CARD library) |
| MC.c | EA | the game's side of the memory card: find, load, save |
| TibExt.c | EA | the game's memory and clock for EA's libraries |
| SharedFileIOCallbacks.c | EA | the memory-card callbacks EA's shared file library calls |
| gbacable.c | EA | the GBA link cable: link state and commands |
| EASportsBio.c | EA | the game's side of EA Sports Bio |
| EASBStorage.c | ours | the lower half of the EA Sports Bio library: its records, the Bio's level, the memory-card operations (may be several EA files) |
| EASB.c | ours (the library's file tag) | EA Sports Bio's public calls |
| NGC/EASB/llEASB.c | ours | EA Sports Bio's GameCube part: describes its save file, a picture's BMP header |
| Common/Checksum/ChecksumCRC32.c | EA | EA shared file library (ProDG GCC build): CRC32 |
| Common/Crypt/CryptXOR.c | EA | EA shared file library: the XOR cipher that scrambles the save's records |
| Common/SharedFileIO/SharedFileIO.c | EA | EA shared file library: the cross-platform save I/O |
| NGC/SharedFileIO/llSharedFileIO.c | EA | EA shared file library: its GameCube layer |
| Common/TagFile/TagFile.c | EA | EA shared file library: the tag-file save container |

The `Common/` and `NGC/` files are built with SN ProDG (GCC 2.95), unoptimised, as EA's
`EASharedFileLib` library in `configure.py`.

### Disc

| File | Name | What it is |
|---|---|---|
| DiscError.c | ours | draws the disc-error screens' box and text straight into the frame buffer with an 8x8 font |
| DiscErrorMessages.c | ours | the disc-error messages, drawing the one for a drive status, the wait until the drive is fine |
| SwapDisc.c | T05 | which of the two discs is in the drive, which courses and holes each holds, disc changes |
