Decompilation notes: CodeWarrior and GameCube
=============================================

General lessons that apply to any CodeWarrior / GameCube matching decompilation.
Game-specific knowledge goes in [`tw2004-notes.md`](../game/tw2004-notes.md).

Each entry says where it came from:

- **[verified]** - we tested it ourselves and saw the result.
- **[observed]** - we saw it happen but have not tested the rule in isolation.
- **[other project]** - learned while working on another decomp (Metroid Prime, CodeWarrior 1.3.2, C++).
  May not carry over unchanged.

Add to this file whenever something costs more than a few minutes to figure out.

How matching works
------------------

- The goal is byte-identical output. The build compiles our C, links it in place of the original
  machine code, rebuilds the whole game, and compares the SHA-1 with the retail `main.dol`.
- If the bytes match, behavior is identical by definition. We can never know whether the C is
  what the original programmers typed; many spellings compile to the same bytes.
- Anything not yet decompiled is linked from the original binary, so any function can be worked
  on at any time. A roadmap is a priority order, not a dependency chain.
- The build re-verifies every matched function on every run. A wrong setting cannot silently
  corrupt anything; it shows up as a function that stops matching.

Evidence and false positives
----------------------------

- **[verified] The wrong compiler can produce the right bytes.** MSL `mem_funcs.c` matched this
  game only under a compiler built two years after the game shipped. Different source plus a
  different compiler landed on the same bytes. If a result is impossible (dates, versions),
  treat it as a red flag, not a puzzle to explain away.
- **[verified] Most code cannot tell compilers apart.** Across 1,765 functions, only about 4%
  compiled differently between neighbouring CodeWarrior versions. A match on a simple function
  is weak evidence. Only functions where candidates disagree carry information.
- **Rules for a fair compiler test:** write the natural C once; compile it unchanged on every
  candidate; do not tune the C per compiler; count only functions where the candidates differ;
  test several different kinds of code.
- **[verified] Calibrate a scanner before trusting "zero hits".** Run any pattern search on code
  you compiled yourself with each candidate first. Our first fingerprint scanner had a bug that
  made it blind; calibration caught it. Zero hits can also mean the programmers simply did not
  write that kind of code.
- Keep a list of things that looked like evidence but were not (see `compiler.md`).

CodeWarrior versions (GameCube)
-------------------------------

| Package | Compiler | Built |
|---------|----------|-------|
| GC/1.2.5 | not checked | not checked |
| GC/1.3.2 | 2.4.2 build 81 | May 2002 |
| GC/2.0 | 2.4.7 build 92 | Sep 2002 |
| GC/2.5 | 2.4.7 build 105 | Feb 2003 |
| GC/2.6 | 2.4.7 build 107 | Jul 2003 |
| GC/2.7 | 2.4.7 build 108 | Jul 2004 |
| GC/3.0a3+ | 4.1 | Dec 2005 onward |

- **[verified]** `mwcceppc.exe -version` prints the real build and date. Check dates against the
  game's release date.
- **[verified] Function opening (prologue).** GC/1.2.5 and older: `mflr r0; stw r0,4(r1); stwu r1,-X(r1)`.
  GC/1.3.2 and newer: `stwu r1,-X(r1); mflr r0; stw r0,X+4(r1)`. Counting styles across a binary
  separates "1.2.5 or older" from "1.3.2 or newer" without writing any C.
- **[verified] Float copies.** Copying three floats: GC/1.3.2 loads and stores one at a time;
  GC/2.0 - 2.7 interleave (load, load, store, load, store, store); GC/3.0 loads all then stores all.
  The interleave needs a `const` source: `vec4flt_Copy3(f32* pSrc, f32* pDst)` gave load/store in turns
  and the linked DOL failed; `(const f32* pSrc, f32* pDst)` matched (LLObj_Gc.c `vec4flt_Copy3`).
- **[verified] Null pointer compare.** GC/2.x and older use an unsigned compare (`cmplwi`), GC/3.0 a signed one (`cmpwi`).
- **[verified] GC/2.0 vs 2.5+.** Differ when a byte-sized value is masked and then used as an
  index, and in bit-field packing. GC/2.5, 2.6 and 2.7 never differed from each other in our tests.
- **[verified] No help:** switch statements, 64-bit integer math, simple compare loops.
- **[verified]** Under `-proc gekko`, every version from GC/1.3.2 up saves callee-saved float
  registers twice in the prologue (`stfd` plus `psq_st`). This is not vector math.
- **[verified]** `-O4,p` (speed) and `-O4,s` (size) produce different code for loops, identical
  code for straight-line functions.
- **[verified]** CodeWarrior does not generate paired-single (vector) math from plain C. Real
  paired-single math in a binary is hand-written assembly or intrinsics.

Reading compiler output
-----------------------

Rules for reading CodeWarrior output while matching, grouped by topic. Start with the checklist.

### Try these first

The fixes that come up most often. Each points to its full entry below.

- **Read EA's later source first, when there is one.** A debug build of a later game from the same
  studio and engine keeps EA's own declarations. For this game, TW07's PS3 debug info is split per
  source file in `references/tw07-ps3/cu/` (a machine
  pairing of our functions with TW07's is `references/tw07-ps3/pairs.tsv`). The compiler
  differs, but the programmers' style carried over three years, and it decides register
  allocation. **[verified]** on 16 functions, in five patterns:
  - **EA's types:** a player index typed as EA's enum `PlayerNumber_t`, not `int`/`s32`, made four
    Earnings functions exact; one `s32` -> `int` parameter fixed a PGA Tour loop. An array of players
    and the local that swaps them, both `PlayerNumber_t`, replaced a pointer trick in the GetHonors of
    GameModeBestBall and GameModeFourBall.
  - **EA's local order:** `i` before `bMoved` (DynTex compaction), the quaternion maths, a music
    track update, a terrain line test.
  - **EA's temporaries, and only EA's:** a named helper local (`numSeconds`, `roundParScore`)
    matched; dropping a decompiler-invented local (`fWeight`: EA had one float and one int)
    matched two camera sequence pickers; a buffer plus counter instead of a walking pointer
    matched a string cleaner.
  - **EA's scope:** a counter declared inside the loop body.
  - **EA's parameter order:** `Quat_EulerAngles(yaw, pitch, roll, pOut)` with the output pointer
    last made its CALLER exact (a prototype change: rebuild every linked user).
  About half of the TW07 attempts do not help (the code moved on in three years): treat it as the
  first hypothesis, never as a fact, and never copy a name or comment from it into the source
  without reading the function against it.

- **Every float constant: read its hex from the original's data and write the exact expression
  EA wrote.** EA writes fractions and unit conversions, not decimals: `1.0f / 72.0f` (0x3C638E39),
  `59.94f / 60.0f` (0x3F7FBE76), `0.92f / 36.0f`, `1.0f / 65536.0f`, `DEG(x)`, `PI / 180.0f`. A
  decimal like `0.0138889f` is a few bits off. objdiff masks constant values, so the function
  still reads 100% while the value is wrong: a real parity bug in a port, and a common reason a
  unit won't link. Decimals are right only when the hex round-trips exactly (0.5, 0.25, 20.0).
  `tools/quality/constcheck.py` (when present) lists every mismatch and suggests the fraction. How
  the expression is written can also change the code (`x * (1.0f/65536.0f)` gives `fmuls`,
  `x / 65536.0f` gives `fdivs`). See [Floating point](#floating-point).

- Only register numbers differ: swap the declaration order, then try moving initializers out of
  the declarations. See [Registers](#registers-declaration-order-and-the-stack).
- Register numbers still off after reordering: make the loop counter `long`. See
  [Registers](#registers-declaration-order-and-the-stack).
- An unexpected `clrlwi`/`extsb` before a call: cast at the call site, or change the prototype's
  parameter type in this file. See [Calls](#function-calls-and-parameters).
- Only stack offsets differ: swap the declarations (stack locals go in reverse declaration
  order). See [Registers](#registers-declaration-order-and-the-stack).
- A `+= const` is folded in one build and in place in the other: switch the local between `int`
  and `s32`. See [Types](#types-casts-and-sign-extension).
- `lwzu`/`stbu`/`lbz 0(rN)` on a player field: write `gPlayers[n].field` out each time, no
  pointer local. See [Structs](#structs-arrays-and-pointers).
- A player loop with separate base and offset registers: use the `PLAYER(i)` byte-offset form.
  See [Structs](#structs-arrays-and-pointers).
- A loop over a global array: index it (`gTable[i].x`), don't walk a pointer. See
  [Structs](#structs-arrays-and-pointers).
- Runs of identical stores: write the loop, not the stores. See [Loops](#loops-and-unrolling).
- `bne`/`beq next; b end` where one branch was expected: a one-case `switch` with
  `default: return`. See [Returns](#returns-early-exits-and-switch).
- Several tests branching to one shared return: combine them, `if (a || b || c) return;`. See
  [Returns](#returns-early-exits-and-switch).
- A float compare with the wrong branch shape (`cror` vs a plain `blt`/`bge`): match the source's
  operator, e.g. `!(x < c)`. See [Compares](#compares-and-conditions).
- The wrong product fused into `fmadds`: compute the addend into a local first. See
  [Floating point](#floating-point).
- Integer registers off around an array read, or a small expression repeated: try a one-line
  `static inline` helper. See [Inlining](#inlining-and-inline-helpers).
- The original has a helper's body pasted in: write the body out (no automatic inlining in game
  code). See [Inlining](#inlining-and-inline-helpers).
- Call order looks wrong around a comparison: the right side is evaluated first. See
  [Evaluation order](#evaluation-and-statement-order).
- Every function at 100% but the DOL hash fails: check the unit's data sections, `.sdata2`
  constants and `splits.txt`. See [Data](#data-constants-and-symbols).

### Loops and unrolling

- **[verified] Two tests on players n and n + 1 can be a two-pass loop.** When the second
  address is `off + 0xEF8` added to the first, the source was `for (i = 0; i < 2; i++)` with an
  `s32 i` (unrolled); `int i` recomputes `(n + 1) * 0xEF8` (91.5%). Golfer `PLR_IsAITeam`,
  `PLR_IsHumanTeam`: 78.95% -> 100.
- **[verified] CodeWarrior -O4,p loop shapes.** A byte/halfword copy loop written as
  `while (n > 7) { eight explicit copies through temporaries; p += 8; n -= 8; }` followed by
  `while (n--) *d++ = *s++;` comes out as: count = n >> 3 into `mtctr`, the block unrolled 2x with
  all eight loads before the stores, `n += -(count << 3)` after, then the remainder loop
  auto-unrolled 8x. Interleaved load/store pairs mean the copies did *not* go through
  temporaries (the compiler assumed aliasing). A `do { } while (--n)` is *not* unrolled at all.
- **[verified] Unrolled loops: the guard tells you the counter's type and the bound's form.** CW
  unrolls counted loops and puts a guard in front. With an `int` counter and a constant bound the
  guard folds away; declared `s32` (a `long`) it stays as `li rX, 0; cmpwi rX, N; bge`
  (skalib.c `SKALIB_BuildMergedLibraryCallback`, `SKALIB_InitModule`). With a variable bound, `for (i = 0; i < p->n; i++)`
  inside an `if` followed by more code gives `cmpw i, n; bge`, while the original's
  `cmpwi n, 0; ble` came from the bound held in a local or written `p->n > i`
  (`SKALIB_SetBudgets`, `SKALIB_FreeWorkCopies`). Tested in isolation.
- **[verified] Runs of identical stores are unrolled loops.** CW at -O4 fully unrolls small
  constant-count loops (10 link checks, 12 attribute stores, 19 flag bytes - the last as 18
  stores plus a one-iteration remainder loop) and unrolls a 34-iteration loop by two. Writing
  the loop, not the stores, is what matches (`AI_TargetsLoad`, `GolferStats_PostLoad` exact).
- **[verified] `while (i < N) a[i++] = v;` and `for` unroll differently.** Clearing an 18-entry
  array (GameMode2 `fn_800F8B08`), the `while (h < 18)` form unrolls by 9 and the `for` form by
  6; count the stores per iteration to tell which one EA wrote. Likewise a five-player reset in GameMode16
  `GameModeSkillZoneTarget_ClearPerHoleData` matched only as `i = 0; while (i < NUM_PLAYER_SLOTS) gPlayers[i++].ballsHit = 20;`, not as a `for`
  or a pointer walk.
- **[verified] `x = f(); if (x == NULL) { while (x == NULL) {...} }` gives CodeWarrior's "test the result,
  then jump to the loop test" shape** (`cmplwi r3,0; bne end; b test`). UCirc.c's Circular_CreateBuffer 96.15 ->
  100.
- **[verified] A count-down fill `n = count; i = 0; while (n-- > 0) a[i++] = v;` gives
  `cmpwi n,0; ble; srwi. n,3; mtctr ... andi. 7`.** A `for (i = 0; i < n; i++)` gives `cmpwi n,8; subi`
  (49%); plain `while (n--)` gives `beq`. Over players, try a plain
  `for (i = 0; i < gNumPlayersSetUp; i++)` with `PlayerNumber_t i` first: it gives the count-down's code too
  (GameHoleContests HoleContest_InitForHole).
- **[verified] A loop over a global table with a dead `li r7,0; cmpwi r7,13; bge` before the unrolled body
  wants an `s32` counter.** Glows fn_80098740: `int i` 77.4, `s32 i` 100.
- **[verified] `if (n > 0) do {...} while (--n > 0);`** gives `mr. rN; ble ... subic. rN; bgt` (char
  ByteSwap_Records 91.7 -> 100).
- **[verified] In a loop whose condition loads `*p`, write `*p = *p + 1`, not `(*p)++`**: the original
  reuses the loaded value (EASBStorage EASB_CheckWideString 95.0 -> 100).
- **[verified] A value compared inside a loop is often computed into a local as the loop's first
  statement** (GoARAM fn_800B5E88 94.3 -> 100).
- **[verified] A call result kept in a named local and copied into the loop counter** (`nFirst = f(); for
  (n = nFirst; ...)`) matches where initialising the counter directly does not (FE_CrAPDB FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum,
  FE_CrAP_IsItemEquipped).
- **[verified] A `const` source pointer lets CW hoist an unrolled copy loop's loads above its stores**;
  drop the `const` when the original alternates load/store (DynRenderBuffer_AddIndices 83 -> 100).
- **[verified] `do {} while (++i < 4)`** for a 4-step loop with no ctr and the test at the bottom (UKernel
  Kernel_PostPairToObject 80.5 -> 100).
- **[verified] The order of a for-loop's increments sets the order of the `addi`s** (hlaudmovie
  Ses_ProcessSampleData, hlaudemitter Emi_UpdInstance).
- **[verified] Set every loop cursor and end pointer as plain statements at the head of the loop**, in the
  original's order; an end pointer can double as the backward cursor (hlaudvoice ResetModule 78 -> 100).
- **[verified] A counted skip loop written counting down** gives CW's ctr loop with no index register
  (Grass_Gc Static_Render 92.5 -> 96.5).
- **[verified] Constants and a string address loaded into saved registers at entry, before any call:**
  EA's body sits in a loop, even `for (j = 0; j < 1; j++)` over one-entry arrays (PsBallFx_InitModule
  43 -> 100).
- **[verified] Runs of written-out zero stores were loops in EA's source:** the compiler unrolls a small
  constant loop fully, with other registers than hand-written stores (SitDev_SetupStateVector 23 diffs ->
  exact with two `for` loops).
- **[verified] How the calls before a loop are written can change how the loop unrolls:** TARGET_Init
  19 diffs -> 0 from passing a call's result through a `u64 textureID` local (EA's TW07 name) alone.
- **[verified] `for` and the equivalent `do/while` load their loop constants in a different order**
  (Glows _CreateStarSmooth: do/while -> `for (j = 0; j <= 4; j++)` 95.78 -> 100; `j < 5` is not exact).
- **[verified] The frontend's goto/label cleanup runs only for small functions and inlined code**:
  it moves loop preheaders to the function's end (EA's layout in UISScreen fn_8016B844). A few extra
  statements anywhere turn it off; the 'd'/'x' cases as inlines brought it back (226 -> 189). The
  same function: `while (nCount < nPad) { nCount++; *p++ = ' '; }` gives EA's single `ble` and the
  counter's final value on the ctr loop's exit path (any `if (n > 0)` around a counted loop keeps
  two branches).
- **[verified, EA form] One loop with an invariant `if` is unswitched into two copies that share
  every temp**: LogoTexture FE_LogoDesign_CopyLogoTexturePixels, the two copy loops written as one with `if (bToTexture)`
  inside (nBase 38 -> 29 neighbours) and the tile base inline in the index (a plain nBase local is
  reassociated: `shl + (nBase + x%8)`): 144 -> 0 aligned, no fake.
- **[verified, EA form] A small constant loop is unrolled after the first CSE**, so its copies'
  constants are not merged with earlier ones: DepthField DF_vDrawBufferToScreen, the two vertices
  as `for (j = 0; j < 2; j++)` (97.88 -> 100). `#pragma opt_unroll_loops off` on one function hands
  the unroll to the backend (srwi scheme instead of cmpwi 8). A `PlayerNumber_t` counter does the same
  without a pragma: GameMode22_DecideWinner.
- **[verified, fake-match class] A copy in the loop condition extends a parameter's life without a
  copy**: `for (i = 0; i < (pLib = (MtaLib*)(void*)pData)->nRecords; i++)`, statements before the
  loop on pData: pData and pLib get one register, the copy vanishes, the entry block keeps EA's `li` first
  (char MtaLib_SwapAndLink 2 -> 0). Without it the nearest is a `void*` parameter with `MtaLib* pLib =
  pData;` as the first local: only that `li` and the `addi` after it trade places.

### Registers, declaration order and the stack

- **[verified] A value computed before a call and kept in a saved register gets its own local.**
  `nMoney *= 2;` puts the shift after the following call (58.5%); `s32 nPaid = nMoney * 2;` is
  exact (Earnings `GM_Earnings_AwardDoubleMoney`). Reusing locals for a second value swaps float registers
  (Earnings `GM_Earnings_ComputeBonusModifiers`, 99.9% until separate locals).
- **[verified] Locals take the higher volatile registers in declaration order; compiler
  temporaries take the lower ones.** In GetHonors' sort all 5040 orders of 7 variables gave two
  outcomes: only the relative order of `nScore` and `nHigh` mattered.
- **[verified] Declaration order picks the saved registers.** Register order for callee-saved
  locals follows declaration order (first declared gets r31). Two loop counters in SW_vUIUpdateBlurBuffer
  came out swapped (r27/r28) until their declarations were swapped. Try this first on any diff
  that is only a register permutation. Parameters used as working pointers come after the
  locals; to make `pEnd` r31 and the destination r30, declare `pEnd` first and copy the
  parameters into locals declared after it. A `u8 v = (u8)value` local declared *before* the
  pointer local gets the `clrlwi` in place.
- **[verified] Register numbering, declared-first-highest in some functions.** In SW_vUIRender3D the
  earliest-declared local took r30 and later ones descended; one `s8` (instead of `u8`) on a
  colour byte fixed the last permutation. When the lowest-first order does not help, try the reverse.
- **[verified] The declaration-order rule for callee-saved registers does not hold in
  `AI_ChooseTarget`** (0x8002C2DC, 20 live variables, a loop with eight calls): no ordering tried
  reproduced the original assignment, and hand-hoisting values into named locals made it worse.
  The function is left at 92.7% with only register numbers differing. Something else (spill
  cost, loop weight) drives allocation once a function is this large.
- **[verified] An initializer in the declaration changes register assignment.** `f32* p = &x;`
  at the top of the function got r28 while the same pointer declared bare and assigned on the
  next line got r31 (the original). When a function is otherwise exact but the callee-saved
  numbers are off, try moving initializers out of the declarations (and vice versa).
- **[verified] A parameter can be copied to a local.** `SKALIB_LoadBank` kept its data pointer in the
  lowest saved register only when the parameter was copied into a local declared last.
- **[verified] One variable, two jobs.** When the original reuses one FPR for two unrelated values
  (a distance, later a blend step), the source reused one local. A local reused as a temporary
  can be the reason for a register mismatch: the original stored a sqrt into the distance local
  before scaling it (`Ball_Tick`).
- **[verified] Stack locals go in reverse declaration order** (the last declared gets the lowest
  `r1` offset), so the order locals are declared in changes where they sit on the stack.
  Symptom: a function at ~99% where the only differences are stack offsets swapped between two
  variables. Fix: swap the declarations. Twelve 16-byte vectors in SW_vUIUpdateBlurBuffer matched once
  declared highest-address first.
- **[verified] Taking a parameter's address puts it on the stack at the parameter's slot**;
  copying it to a local first gives a different slot order (GUI_StartPostShotUI, GameMsg_Send3Ints).
- **[verified] An initialiser placed after early exits is in an inner block.** A local array copied
  from `.rodata` only after the function's first checks means `if (ok) { u32 aPad[4] = {0}; ... }`,
  not a declaration at the top (`SKALIB_LoadSacClips`).
- **[other project]** Register choice rules seen on CodeWarrior 1.3.2: a temporary goes in the
  lowest free register; a variable that is modified in place keeps its own register; a value
  used once gets folded into the instruction that uses it. A single wrong register with all else
  right can be extremely hard to fix and may need a different way of expressing the same logic.
- **[verified] A `long` loop counter can fix the register order.** `GameModeSkillZoneTimed_CheckShotAwards` (GameMode13)
  stayed at the same score with every declaration order; the permuter found the fix: the inner
  counter declared `long j` instead of `int j`. Try `long`/`s32` on counters when register
  numbers are off and reordering does nothing.
- **[verified] Parameters are copied to saved registers in declaration order, across int and float
  registers**; swapping `(f32* pOut, f32 fAngle)` flips `fmr f31,f1` / `mr r31,r3` (MathQuat Legacy_Quat_BuildFromYaw
  92.0 -> 100). Only reorder when the callers' asm agrees.
- **[verified] The stack frame does not fix a local char buffer's size** (GoDynamicCam fn_8003C9D0 exact
  with 12..0x18 bytes): size it from what the code stores in it.
- **[verified] A local `int` copy of an `s32` parameter survives as its own register** (an s32 copy is
  merged away). MC_Gc's CARD waits: `int nChan = nPort;`, 8 functions 73-99 -> 100.
- **[verified] Keep a call result in a named local when it is an index, a compare operand or an argument
  inside an iterator loop.** It sets the `mulli`/`add` order (GoDynObj DynObj_LoadBallLogos, also for `Rand % n`
  in GoStaticCam fn_80064F7C) and the `cmplw` operand order (char Character_GolferStreamCallbackIG; swapping the operands does
  not help), and it matches inside iterator loops (hwsBurn HwsBurn_MarkOption). A `u8` flag argument computed
  before intervening float tests also goes in a local first (AnimBlender SKABlender_BlendLinear 65.6 -> 98.2).
- **[verified] A parameter reused as the running pointer** is the parameter itself, not a new local (char
  Character_SwapTexEntries 95.3 -> 100).
- **[verified] Keep call results in named locals** before passing them on (uiProcessInterface
  UI_FindTexture 93 -> 100), before using them as a base pointer (DynamicCam_GetLocation), and put a loop
  bound read through a pointer in a local to get the ctr loop (uiProcessInterface UI_FindColorTable 58 -> 97).
- **[verified] Zeroing: a variable that already held a value gets its zero by `mr` from another zeroed
  register; a variable set for the first time gets its own `li r,0`.** So when the original has two `li`s
  and ours `li; mr`, give the second zero a fresh variable (a new loop counter), and the reverse for one
  `li; mr` (Earnings HighScoreRecords_GetEndOfGameRecord, hwsBurn HwsBurn_BuildDesc, GameMode5 PlayNow_StartChallenge, GameHoleContests
  HoleContest_DrawHoles; `a = b = 0`, types and statement order make no difference). A search written as an
  inline helper hands its index back by `mr`; the same loop written in the caller gets `li` (UISEvent
  fn_80165D2C, fn_80165D90).
- **[verified] Some register rotations need a type change AND a declaration move together;** each alone
  scores no better, so one-change sweeps miss them. Sweep the pair (type x declaration order): GameMode26
  GameMode26_ScoreShot 39 diffs -> 0 (parameter as `PlayerNumber_t`, nLead after nLength), GoDynObj DynObj_DrawGolfBalls
  38 -> 0 (`s32 i`, pLogoA before pLogoB).
- **[verified] An identity read inside a declaration's initializer** (`int n = fn_X_Read(p->n38);`)
  fixes a register order that the same read as a statement does not (hwsBurn HwsBurn_CopyGeoms: 5 diffs ->
  0; leversweep's statement-level levers stopped at 5).
- **[verified] One local per job**: reusing a counter or pointer for a second job merges registers
  EA kept apart. SkinPart SkinPart_ListChosenTextures 9 -> 0 (new `v`/`m` loop counters), char
  Character_PlaceFeetOnGround 3 -> 0 (an `fH` local), UISApi fn_80168FC8 7 -> 0.
- **[verified] The opposite also happens: route subexpressions through EXISTING multiply-assigned
  locals**; fresh single-assignment locals are copied back into the expression and change nothing.
  UNetwork Network_LineIntersection 4 -> 0; Ball Physics_HandleCollision 92 -> 31 aligned diffs.
- **[observed] Ball Physics_HandleCollision keeps one register per float variable for the whole
  function**, which `#pragma opt_lifetimes off` reproduces (171 -> 22 aligned); not kept (objdiff
  lower), a lead for the plain-C shape.

### Evaluation and statement order

- **[verified] A three-term sum is reordered by the compiler.** `return c + a*10000 + b*1000000;` adds
  the products first in every term order; `int n = c; n += a * 10000; n += b * 1000000; return n;`
  matched (FE_Manager `FE_DateToInt`).
- **[verified] Call results as arguments.** `f(g(), p->x, p->y)` loads the other arguments first and
  keeps them in saved registers; `t = g(); f(t, p->x, p->y);` calls first (FE_LogoDesign
  `FE_LogoDesign_LoadClut`, 76.2 -> 100).
- **[verified] Shift the parameter once.** `(s16)(n >> 1)` written at three uses scored 90.7;
  `n >>= 1;` then plain uses gave the original's `extsh` then `srawi`/`extsh.` (AudHwVoice `HwVoice_VolumeToDb`).
- **[verified] A pointer local to a global struct**, `T* p = &gX; p->a++; ...`, can be what the
  original did even though the address could be reused anyway (PGATour `GameModeDriverPGATour_PrepareForTeeOff`, 80.5 -> 100
  with its other locals).

- **[verified] The right side of a comparison is evaluated first.** `f(0) < f(1)` calls `f(1)`
  first. So the call order in the original tells you how the comparison was written: m2c's
  `t = f(1); if (f(0) < t)` is the source `f(0) < f(1)` (GameModeAlternateShot).
  Additions go left to right, so `a = f(x) + f(y)` calls `f(x)` first.
- **[verified] `a()->arr[b()].f`** evaluates `b()` first and scales the index before calling
  `a()`; splitting `b()` into a local first moves the shift after the call.
- **[verified] `(fn() & uMask)` operand order.** `and. r0, r3, rM` (call result first) comes from
  the mask call inline: `if (Input_ReadControlPad(x) & Input_uiMap(k, m))`. A `uMask` local assigned
  first gives `and. r0, rM, r3`, and swapping the operands in the source changes nothing. Applied
  to every single-use mask in Swing.c (States 04/05/08/09/10 exact, 06/12/14/22 closer).
- **[verified] Statement order among plain stores matters**: `a[i] = 1; x = 0; y = 0;` and
  `x = 0; a[i] = 1; y = 0;` give different register use (GUI_PostShotUIStart). And a call made for an
  argument that was never used (`GUI_ClearSpecialHUDCounters(lbl)` vs
  `GUI_ClearSpecialHUDCounters()`) changes the code.
- **[verified] Chained assignment stores backwards.** `a[0] = a[1] = a[2] = 0` stores 2, 1, 0;
  the original wrote four statements in order.
- **[verified] ...but a chain gets its zero register first.** A run of zero stores whose only
  difference is the loop's volatile registers (the zero in `r7` instead of `r4`, pointers shifted
  by one) matched as one chain written last field first, so the stores still come out in field
  order: GameMode2 `fn_800F8880`, 96.9% -> 100 (in field order the chain scores 94.8). The
  permuter's 30 exact variants all made the zero one shared value. It is per function, not EA
  style: the same seven stores in `fn_800F8B08` and GameModeMatch `fn_800EA548` match only as
  separate statements.
- **[verified] Nested call arguments are evaluated last argument first.** In
  `f(g(), GM_GetCurrentHoleIndex())` the hole index is fetched before `g()`. Writing it into a local
  first keeps the same call order but a different saved register (GameMode2 `fn_800F8EDC`,
  99.93% -> 100 with the call inline).
- **[verified] A call result used once stays inline.** `n = f(); x = 0; y = 0; p->a += n;` and
  `p->a += f(); x = 0; y = 0;` schedule the same, but the local changes the scratch registers
  (GameMode2 `fn_800F8EDC`, 99.56% -> 99.93).
- **[verified] A table read before its range check was a local.** When the original loads
  `table[n]` before testing `n`, the source read it into a local at the top:
  `u16 nSound = lbl_80192BA8[nEvent]; if (nEvent >= 37 || nSound == 0xFFFF) return;` (GameMode8
  `SpeedGolf_PlayEventComment`, 71.7% -> 93.9, then exact with the or-chain). Check the table is big enough for
  every index the callers pass; if not, it is an EA bug: list it in `game/ea-bugs.md`.
- **[verified] Front-end `MsgArg` handlers read every argument into locals before the first store.**
  GameMode4Menu LadderMenu_SetNodePos: `p->fX = pArgs[1].f` -> `f32 fX = pArgs[1].f; ...; p->fX = fX;`, 49.4 -> 100
  (LadderMenu_GetNodePos 79.9 -> 100, LadderMenu_GetFirstAndCursorNodePos 67.1 -> 100).
- **[verified] Operands that are both calls are evaluated right to left.** `fn(5) + fn(4)` calls `fn(4)`
  first; for arguments, `f(g(), h())` calls `h()` first. To call in source order, use a temporary.
  CourseData GM_GetTotalPar, sweep_800D3208 (99.87 -> 100).
- **[verified] Split long arithmetic into statements to keep EA's grouping.** `(a + b - 1)` is regrouped
  as `a + (b - 1)`; `u = a + b; u = (u - 1) & ~(a - 1);` keeps it (UMemPool CreateMemPool 84.0 -> 98.9). A
  `+`/`-` chain of divisions gets reordered the same way (EASBStorage EASB_SecondsToDate 96.7 -> 100, five
  statements). `d - (d/365)*365` is `d % 365`.
- **[verified] A ternary loads its else-value first.** `(u > m) ? m : u` -> `(u <= m) ? u : m` when the
  original is `mr r0,m; bgt; mr r0,u` (UStream Stream_StreamLoadFixedSize 99.57 -> 100).
- **[verified] A call or global load on the right of a comparison is evaluated first**: write
  `f(n) + 1 < rec`, not `rec > f(n) + 1`, when the original calls first (AnalysisUtilities GameAnalysis_IsShotForRecord 78.7 ->
  98.8).
- **[verified] Stores after a divide-by-w are scheduled z first**: write `z = 0` before x and y (GoDynObj
  DynObj_GetBallPixels).
- **[verified] Calls inside a later argument can run before a call in an earlier one**: write the
  expression inline as the argument (GoTerrain Ter_DrawView 96.7 -> 100).
- **[verified] Two calls multiplied: the right-hand one runs first** (`f(a) * f(b)`; Skeleton SKEL_ItterateIKChain,
  GoRenderCtx RenderState_SetViewport). `f = call(); f *= c;` puts the call result first in `fmuls`; `call() * c` puts
  the constant first (GoCamCont CameraController_LagSideVector, TexAnimManager TexAnim_Update).
- **[verified] A global read twice with no store in between** (once as a player index, again for a call):
  the global and the callee's parameter are both EA's enum `PlayerNumber_t`; either one as `int` or `s32`
  gives one read (GameHoleContests HoleContest_GetWinnerShotKind, exact with no `*(volatile T*)&gGlobal`).
- **[verified] `a[i] = a[i] + base` with value and offset in each other's registers:** three statements
  through a local, `x = a[i]; x += base; a[i] = x;` (uiLoadFile UI_RelocatePictureList 97.67 -> 100, UI_LoadFontsCallback).

### Structs, arrays and pointers

- **[verified] The `(u32)` index habit applies to other global arrays too:** a loop over
  `gSwingStacks` with a separate base and 6-byte offset is `gSwingStacks[(u32)i]` (Swing
  `fn_8005CD94` 84.2% -> 100, `GOLFERSTATE_Update` 86.6% -> 100).
- **[verified] Other global arrays follow the gPlayers rule.** `gSwingStacks[n].nState[
  gSwingStacks[n].nTop]` written out each time, not `SwingStack* p` / `s8* pTop` locals (Swing
  `GOLFERSTATE_Pop` 98.53% -> 100; the permuter found it).
- **[verified] A load the original does before a store to the same struct was a local.**
  `n = p->n60; p->f68 = 0.0f; fn(n, p);` keeps the load first; reading `p->n60` in the call
  moves it after the store (GoGolfCam `GolfCamera_InitFlyByCamera`, 94.6% -> 100).
- **[verified] A typed struct-pointer global indexes differently from a cast byte pointer.**
  `extern Profile* gpSaveData; gpSaveData[n].f` gives `addis base; add; lwz off`;
  `((Profile*)u8ptr)[n].f` gives `addis idx; addi; lwzx` (GameMode23 `GameModeDriverPGATour_GetUsersCurrentEventID` 83.75% -> 100).
- **[verified] `a[x - 1]` folds the -1 into the displacement; `n = x - 1; a[n]` keeps a `subi`.**
  Per function: GameMode23 `GameModeDriverPGATour_StartGamePreData` needs the local, its neighbour `fn_800EFA9C` does not.
- **[verified] Pointer-to-index with `mulhwu` is a byte difference divided by `sizeof`.**
  `p - base` divides signed (`mulhw; srawi`); `((u8*)p - (u8*)base) / sizeof(T)` divides
  unsigned (`mulhwu; srwi.`), because `sizeof` is unsigned (MaterialTypes `MaterialTypes_getMaterialID`,
  82.69% -> 100).
- **[verified] In a leaf loop, reading a field each time instead of a local copy moves the
  volatile registers**, though the field is still loaded once (GoTerrainCollision
  `Ter_CalcLowestPlayableWorldHeight`, 97.21% -> 98.69%, then exact by declaration order).
- **[verified] `a[k] = x; k++;` and `a[k++] = x;` compile differently.** The split form gives
  walking pointers (`&a[k]` stepped by `addi 4`, and `&a[0]` kept for a later loop); `k++` in the
  index gives `stwx` with a scaled index; a `*p++ = x` walk gives one pointer. GameMode0
  `fn_800FF894`: the split form took it from 94.9% to 99.6%.
- **[verified] The `lwzu`/`lfsu` idiom is a repeated field access, not a pointer local.** When the
  same `gPlayers[n].field` is read again after a call, CodeWarrior makes a pointer to the field
  itself and folds the first read into `lwzu rD, off(rP)`; later reads are `lwz rD, 0(rP)`. An
  explicit `s32* p = &gPlayers[n].field; ... *p` local blocks that shape (`addi rP; lwz` from the
  base). Write the field access out each time. Applied to 33 functions of `Swing.c`, 10
  became exact. Exception: pointers that are indexed
  (`pViews[k]`) or passed as pointers stay pointers. Likewise `lwzu` / `stbu` / `lbz 0(rN)` on a
  player field means EA repeated `gPlayers[n].field`; a local `Player* p` or `s8* pField` gives
  `lwz 0xOFF(rN)` instead, and the add comes out in a different place (GameMode10 GameModeSkillZoneBase_SetCup,
  GameModeSkillZoneBase_SetCup_AlignGolfer, GameModeSkillZoneBase_SetupBonusBall).
- **[verified] One function can use both.** When the original keeps `&gPlayers[n]` in one saved
  register for the first statements and computes the player offset afresh after the calls, the
  source used a `Player* p` for the first part and `gPlayers[n].field` at the end (GameMode8
  `SpeedGolf_RunInit`, 77% -> 100; `p` throughout gives 83.7%).
- **[verified] `Player* p = &gPlayers[n]` vs `gPlayers[n].field`** pick different address shapes:
  the pointer form gives `mulli r5; addi r0, rB, sym@l; add r3, r0, r5`; direct indexing gives
  `mulli r0; addi r3, r3, sym@l; add r3, r3, r0`. Match whichever the original has per function.
- **[verified] Reading a field several times vs once.** If the original loads a byte once and keeps
  it in a register, the source used a local variable. Re-reading `src->index` in each statement
  produces a reload each time. The other way round: a load repeated inside a loop (`lwz` of the
  same field every iteration) means the source read the field through a pointer or by name each
  time; copying it into a local hoists it, which the original did not do.
- **[verified] Extra spilled address temps mean array indexing, not a pointer.** Four more stack
  words holding `&table[n].field` addresses went away only when `pStats->x` was written
  `gUnreadClipBankStats[nSlot].x` (`SKALIB_PlanBank`, frame 0x140 -> 0x150 like the original).
- **[verified] Struct array through a typed local.** `ShotObj* pObj = (ShotObj*)h; pObj->events[i].f`
  gives `add; lfs off(r)`; the same through raw pointer arithmetic gives `addi; lfsx`.
- **[verified] Check struct sizes against the multiply.** Array indexing shows the element size:
  `slwi r,r,4` is 16 bytes, `mulli r,r,0x44` is 0x44 bytes. If ours has `mulli` by a different
  number, the struct is the wrong size (we had three function pointers in a two-pointer entry).
- **[verified] Three equality tests on one field: pointer vs indexed decides the range trick.**
  `if (gPlayers[n].nLie == 6 || ... == 7 || ... == 8)` became `subi; cmplwi 1; ble` (a 6..7 range)
  plus one compare; the same chain through `Player* p` (`p->nLie == 6 || ...`) gave the original's
  three plain `cmpwi/beq` (`Lie_AllowsFullSwing`, exact). A `switch` with the three cases was
  wrong both ways. The other direction: `pShot->pNext->nInterpType == 6 || == 8 || == 9 || == 10` on a
  field read through a pointer gave the original's one `subi 8; clrlwi; cmplwi 2; ble` (8..10);
  copied into a `u8` local first, the same chain gave an 8..9 range plus a compare with 10
  (GoGolfCam `GolfCamera_InitZoomToAimCamera`). Which spelling makes the range depends on how the
  value is read, so try the field, the local and the pointer form.
- **[verified] An address used twice: keep the index, not a pointer.** `f32* pPin =
  &pCourse->pin[Game_CurrentPinSet()].x;` used twice swapped two registers in every declaration
  order; `nPinSet = Game_CurrentPinSet();` with `&pCourse->pin[nPinSet].x` written at each use
  matched (GoGolfCam `GolfCamera_ProcessGreenRollCamera`, 98.52% -> 100).
- **[verified] A loop over a global array: index it, don't walk a pointer.** `T* p = gTable;
  for (...; p++)` gives `addi r0, r3, gTable@l; mr r31, r0` for the pointer; `gTable[i].x` in the
  loop body (CW strength-reduces it to the same walking pointer) gives the original's direct
  `addi r31, r3, gTable@l`. Two functions went 93/95 -> 100 (`AI_TargetsClear`,
  `GolferStats_ByteSwapClubNames`). A local set at the top of each iteration, `pSlot = &gTable[i];`, is
  as good as indexing and gives the same direct `addi` (skalib `SKALIB_FreeFileCopies`, 96.0 -> 100;
  fully indexed was worse there).
- **[verified] A loop over the players with a separate base and offset register** (`addi rB,
  gPlayers@l` before the loop, `add rP, rB, rOff` inside, `addi rOff, rOff, 0xEF8`) comes from
  byte arithmetic: `(Player*)((u8*)gPlayers + i * sizeof(Player))` (the `PLAYER(i)` macro in
  `golfer.h`). Every other spelling (`&gPlayers[i]`, `gPlayers + i`, a local base pointer, an
  unsized array, other counter types) walks one pointer instead. Found with ten-line test
  functions: `GM_RestartHole` exact, `GM_ClearDataForNewGame` 85 -> 98%, `GM_GolferConcede_Hole`
  85 -> 99.6%. Not every player loop uses it (`GM_CheckForAIConcede` got worse).
- **[verified] An unsigned index gives a plain array the PLAYER(i) byte offset**: in a loop next to
  `PLAYER(i)`, `arr[(u32)i]` indexes by byte offset where `arr[i]` walks a pointer, so
  `*(u32*)((u8*)arr + i * sizeof(u32))` is not needed (GameMode_Battle.c, the two club-setup loops).
- **[verified] `addi r0, rOff, 0x1E4; lwzx r0, rBase, r0`** (the field offset added to the player
  offset, then an indexed load from a base that already holds `gPlayers + h*4`) comes from an
  unsigned player index: `gPlayers[(u32)i].modepoints[h]` (GameModeMatch `fn_800E9F90`, found by
  the permuter as `i & 0xFFFFFFFFu`).
- **[verified] GetHonors shape (all four match modes):** one variable for "best" and "other",
  the pin read as `pCourse->pin[nHole].x` (not through a pointer), and the ball through the
  Player (`*(f32*)(PLAYER(i)->ball + 8)`), not a PhysicsBall_t* cast. GameModeMatch GetHonors 85 -> 100%.
- **[verified] Take a pointer to the array element before the first store when a loop both reads fields
  and calls with the element.** UIStudio fn_80168B80: `pScreen = &p->pScreens[i]; bOut = 0; ...`,
  41.5 -> 100. UISScreen fn_8016C5C4 (77 -> 100). The opposite also happens (Emotion_ResetSuspenseMeter wants
  `gX[n].field` written out), so try both.
- **[verified] Chained stores `p->a->pPrev = p->a->pNext = p->a;`** give load, store to itself, reload,
  store (GoARAM fn_800B5C40 99.6 -> 100). Popping a list head re-reads through the head field:
  `pHeap->pSpare = pHeap->pSpare->pNext` (fn_800B5F4C 92.8 -> 100).
- **[verified] Read fields into locals before a run of matrix stores**, or CW reloads them after each store
  (Glows _RenderGlow 80.6 -> 94.5).
- **[verified] EA's message-list macro is `aMsgs[n] = x; n++;`**, not `aMsgs[n++] = x` (GameMode26
  GameMode26_ScoreShot, GameMode22 GameMode22_ScoreShot 91.4 -> 94.1). `PLAYER(i)->` instead of `gPlayers[i].` fixed both
  twins' loops (GameMode26_ClearPlayerStats, GameMode22_ClearPlayerStats, about 73 -> 100).
- **[verified] Pointer plus integer always puts the pointer first in `add`**; adding as integers
  (`(u8*)(n + (uptr)p)`) flips it (UMemPool CreateMemPool).
- **[verified] `&a[i]` indexing matches where hand-walked pointers don't** (fe_movies UIPoly_Draw,
  ActAnimal_SetWorldMatrix, SitDevFile SitDev_InvokeAction 74.7 -> 98.8).
- **[verified] `p = arr; p += n;` instead of `&arr[n]`** keeps the element address, not the index
  (Stream_Progress 98.8 -> 99.8, File_ReadAsyncEx 93.8 -> 99.6).
- **[verified] Copy a real struct member, not a cast byte array:** the struct copy keeps the original's
  load/store order (FE_MessageTable GM_vShowAwardReplay 86 -> 100 with `SaveProfile.aReplay` as `REPLAY_MOMENT_t[5]`).
- **[verified] Indexing a struct's array through a `u8*`** (`&((u8*)p->data)[p->uPos]`, not
  `&p->data[p->uPos]`) adds the index to the struct pointer first and folds the array offset into the
  loads (Stream_ParseBufs exact).
- **[verified] A list walked with a signed index gets folded into one walking pointer; EA's code keeps the
  list start and a byte offset apart.** An index of an enum type brings EA's form back, and so does a cast,
  `list[(u32)i]`; declaring the variable `u32` does not (GoTerrain Ter_DrawPatchPass and Ter_DrawPatchLayer3
  with a `DC_EClippingMethod`, GameHoleContests HoleContest_RankResults with a `PlayerNumber_t`).
- **[verified] Write index loops, not pointer walks**: EA's pointer registers come from CodeWarrior
  strength-reducing `p[i]`. LLFont FO_WordWrapString 7 -> 0 (`pLine[n]` instead of a `pCut` walk),
  LLDynTex DynTex_RecolorTexture 123 -> 105 (`pIndices[i]`).

### Types, casts and sign extension

- **[verified] `u32` bit-fields compile to EA's byte and halfword accesses** (`lbz`/`extrwi`/
  `rlwimi`/`stb`, and `lhz`/`sth` for a field that crosses a byte). A single `stw 0` over the whole
  word needs a union with a `u32` member (AudHwVoice voice flags). A test written on the shifted value,
  `if (p->nAttack * 16 == 0)`, gives an in-place `rlwinm.` mask test where `== 0` gives `extrwi.`
  (AudHwVoice `HwVoice_SetEnvelope`).
- **[verified] A `u8` return changes the epilogue order.** `return p != NULL;` as `int` restores r31
  after the `srwi`; as `u8` before it, like the original (AudHwVoice `HwVoice_Acquire`).

- **[verified] `int` vs `s32` matters for parameters too.** PGATour `fn_800EE6A0(s32 nPlayer)` is
  exact; as `(int nPlayer)` it gives `addis r3, r4, 1; add r3, r3, r29` instead of the original's
  `addis r0, r4, 1; add r3, r0, r29` (99.81). Its neighbours were unaffected either way.

- **[verified] An enum-typed local holding 0 is not folded into an index multiply.** EA's
  `PlayerNumber_t nPlayer = PLR_1_e; gpSaveData[nPlayer]` gives `li rX, 0; mullw`; a literal 0,
  any integer local, a const global, an inline helper and `(Enum)0` all fold the multiply away
  (GameMode24 `GM_RealtimeMode_GetNEventsWon`, 82.9% -> 100; 12 times in GameMode23). EA style, no fake-match
  comment; the type is TW06's.
- **[verified] Two neighbouring words handled with 64-bit operations are one `u64`.** When the
  code ORs, ANDs and tests two adjacent words together (`and`/`xor`/`or.` on both halves, an AND
  with `li -1` for the upper word), declare one `u64` field. Player 0xC48/0xC4C as two `s32`s
  could not match in any statement order; as `u64 uC48` GameMode8 `SpeedGolf_TradeEventPoints` went 93.3% ->
  99.2%, then exact with statement order.
- **[verified] Taking a field's address on a cast pointer reuses the base register.**
  `((PhysicsBall_t*)gPlayers[n].ball)->lastLocation` gives `addi r4, r3, 0x10` where the original computes it
  afresh from `(f32*)(gPlayers[n].ball + 0x10)` (Swing `STATEFUNC_PreShotUpdate`, 96.14 -> 96.01).
- **[verified] The ball position is read as bytes of the Player, not through a `PhysicsBall_t*`.**
  `*(f32*)(gPlayers[n].ball + 0)` / `+ 8` matches; `((PhysicsBall_t*)gPlayers[n].ball)->location[0]` and
  `((f32*)gPlayers[n].ball)[0]` add an `addi r3, r3, 0xa90` pointer temp (GameMode8
  `SpeedGolf_OnBallAtRest`, 99.66%). Same rule as the GetHonors shape above, for `gPlayers[n]`. It is the
  one sanctioned raw offset until `Player.ball` gets a real type that matches.
- **[verified] `int` vs `long` changes the code.** For an `int` local CodeWarrior folds
  `n += 3` into every later use (`addi r5, rN, 3` at a call, `addi r0, rN, 3; cmpwi r0, 8`, ...),
  even when that costs instructions, and treats `n += *p` / `n = n + *p` as an in-place update.
  For a `long` (`s32`) local the promoted operand (`int`) needs an int-to-long conversion node,
  the statement is no longer the pure-`int` update pattern, and the adds stay in place:
  `addi rN, rN, 3` followed by plain `mr r5, rN` / `add rD, rD, rN` uses. `UStream_Decompress`
  went from 184/189 to exact by changing one declaration from `int nLen` to `s32 nLen`; nothing
  else in the function moved. Same size, same signedness, different type - so when a `+= const`
  is folded in our build but in place in the original (or the reverse), try the other of
  `int`/`long` before restructuring anything. The two are different types to the front end even
  though both are 32-bit. (What does *not* work: `register`, `#pragma optimization_level 3`,
  `optimize_for_size`, any placement of the add, a separate result variable, a ternary, a cast
  to `int` or `u8` - those are no-ops the front end drops - and every GC/2.x version behaves the
  same. A cast to `u32`/`s32` on one operand of `n = n + x` also blocks the fold, which is how the
  rule was found: `s32` is `long` in `game_types.h`.) The same choice decides loop hoisting: in
  `GameModeStableford_EndHole`, `int par` had `par + 2` hoisted into its own saved register before
  the player loop (one saved register more than the original); `s32 par` keeps the `addi` in the
  loop body. All 8 `int`/`s32` combinations of the other locals with `s32 par` are exact, all 7
  with `int par` stay at 75.4%. The `long j` counter in GameMode13 `GameModeSkillZoneTimed_CheckShotAwards` is the same rule.
- **[verified] What else forces an in-place `+= const`:** the post-add value flowing into a phi
  with another definition of the same variable - a loop that decrements it, or a redefinition in
  one branch plus a use after the join. Even a *dead* decrement inside a later loop does it (the
  compiler deletes the decrement but has already given up folding). A dead write outside a loop
  does not. This costs a copy, though: the first definition is computed into a scratch register
  and moved (`extrwi r3; mr r28, r3`), so it is not what the original did here.
- **[verified] A signed array element returned as `s8` needs no `extsb` in the callee** (the caller
  extends). A `u8` element returned as `s8` gets one. (`GOLFERSTATE_GetPreviousState`: `nState` is `s8[5]`, and
  `GOLFERSTATE_GetCurrentState` reads it as `(u8)` to keep its own shape.)
- **[verified] `(s8)call()` into an `int` vs an `s8` local.** `extsb` register numbering followed
  `int a = call(); int b = load; s8 c = a;` (the cast as a separate s8 local after the load).
- **[verified] `u8` returned from an `int` local** gives `clrlwi r3, rX, 24` at the return; a `u8`
  local gives a plain `mr`.
- **[verified] Array index cast to `u32` moves the hoisting.** In the GameMode2 (Skins) honors
  loop (`fn_800F8278`), `gPlayers[(u32)i].field[h]` is what gives the original's base + h*4
  hoisted out of the loop; the plain `int` index computes it differently. The same `(u32)` index
  matched in GameMode_Match.c and in `GameModeStableford_EndHole`: it is EA's habit (likely from a
  macro of theirs), so it is written without a fake-match comment.
- **[verified] Writing a float's bits through a union drops an earlier dead store; a pointer cast
  (`*(u32*)&f = ...`) keeps it.** urandom Misc_RandFuncf 88.2 -> 100.
- **[verified] `(old & 0xFFFFFF) | (v << 24)` gives `slwi` + `rlwimi` into old; the other operand order
  inserts v the other way** (SFXGlow SFXGlow_Update 96.7 -> 100). A bitfield store gives `stb` instead.
- **[verified] Test one flag bit as `(u & bit) >> n`, not `(u >> n) & 1`** (same `extrwi`, different
  epilogue order; FE_MessageTable GM_vMCIsCardPresent 99.3 -> 100).
- **[verified] `(uptr)` casts give the same code as `(u32)` for address arithmetic**: use them, they are
  64-bit safe (Terrain_HeightAt).
- **[verified] Copy a `u16` field to a `u32` local before shifting** it into a pointer offset: plain `slwi`
  instead of `clrlslwi` (SkinMorph SkinMorph_StoreChannel 95 -> 100).
- **[verified] A 64-bit id packed from u16s**: `u <<= 16; u |= p[i];` gives `slwi; or`
  (ShaderObjectsData ShaderData_ProcessTextureCmd 67.7 -> 100).
- **[verified] `int` and `s32` allocate differently, in both directions**: an `s32` parameter where `int`
  fails (GoDynObj DynObj_DrawTargetModels 94 -> 100), `int` locals where `s32` fails (GM_vGetPar5EagleDate 92 -> 100).
- **[verified] EA's abs is `(v + (v >> 31)) ^ (v >> 31)`** (`srawi; add; xor`); MWCC's `__abs` gives
  `xor; subf` (ShaderObjectsData ShaderData_ProcessPrimitiveCmd).
- **[verified] A cast that changes nothing still changes the code:** `(u8)` on a u8 field read reorders
  CodeWarrior's instructions and registers (hlaudtrackseq OnKeyOn, OnPitchRamp: 2 diffs -> 0
  each; the permuter found `& 0xFFu` and `(unsigned int)`, which also work).
- **[verified, EA form] A byte swap in C, mask first**, `((v & 0xFF000000) >> 24) | ((v & 0xFF0000)
  >> 8) | ((v & 0xFF00) << 8) | ((v & 0xFF) << 24)`, stays rlwinm/rlwimi through allocation and the
  post-RA peephole makes it `stwbrx`: LLPictInt PictInt_Decode 93.26 -> 100 (the shift-first
  spelling is not recognised at one swap). Mask-first also fixed maddec madinit's
  `MAD_MakeEntry` (`((u32)v & 0x3FF) << 22`).
- **[verified, EA form] CodeWarrior's cast-lvalue post-increment keeps a moving cursor**:
  `pSection = ((TX_SFileChukHeader*)p)++;` is not folded by the IRO (`((char*)p) += n` and helpers are):
  LLTex TX_spParseTextureGroupFromStream 111 -> 106.
- **[verified] A `long` (s32) passed to an `int` parameter inside a loop makes the frontend hoist
  `(int)x` into loop-invariant copies** (spilled): `int nSet` gave EA's single register
  (GoShaderObject_Grass_Gc SD_vShaderObject_Grass_Static_Init 265 -> 231). Its last miss was a
  temp's live range: sched750's first-pass model ranked 7628 statement orders by that range, a
  climb from the best reached 0 (plain C, in an order found by search).

### Function calls and parameters

- **[verified] A parameter's type moves saved registers, in the callee and in callers.** AudAram
  `AudDma_ToAram`: `u32 uLen` -> `int nLen` (98.75 -> 100). PGATour `GameModeDriverPGATour_SimCurrentTournament`: the callee's
  prototype `GameModeDriverPGATour_GetCurrentBracket(PlayerNumber_t)` -> `(s32)` fixed the CALLER (98.65 -> 100; `int` did not).
- **[verified] A leftover argument can be an old value still in r4.** GameModeCore `GM_ClearDataForNewGame`:
  `GM_ClearGameBonusStats(i, 0)` was really `GM_ClearGameBonusStats(i)`; the callee sets r4 itself, and the original's r4 = 0
  was the zero shared by earlier stores (97.85 -> 100). Sign: a `li rX, 0` for an argument the
  original lacks, and the callee overwriting that register before reading it.

- **[verified] Pass the expression, not the variable just stored.** `p = x + n; f(p);` gives
  `add r30; mr r3, r30`; `p = x + n` used later with the call written `f(x + n)` gives the
  original's `add r3; mr r30, r3` (skalib `SKALIB_LoadBank`, 99.76 -> 100).
- **[verified] Assign-then-fix each global in turn.** `a = x; a = align(a); b = y; b = align(b);`
  and `a = x; b = y; a = align(a); b = align(b);` schedule the same, but only the first gives the
  original's temporary registers (skalib `SKALIB_InitModule`, 98.54 -> 100).
- **[verified] A wrong prototype can hide the real call shape and still score in the 80s-90s.**
  Check each prototype against the real definition, then check r3/r4 are set or kept live
  before each `bl`: `PostFx_SetScreenDimmingPercentage(CameraController_t*, f32)` was really `(int nView, f32)` (Swing
  `STATEFUNC_GreenMorphExit` 94.8% -> 100); `GM_BumpBallForObstructions(void)` really takes
  `nPlayer` (`STATEFUNC_ShowYardageExit` 88.8% -> 100). The routine at 0x8000AE94 is
  `double fabs(double)` (it was first taken for `fabsf`): an `f32` declaration changes Swing's
  calls (`SW_vAdjustVibrationFromAttribute` 99.5% -> 100 with `double`). The real `fabsf` is 0x8000AD9C, which
  calls it and rounds with `frsp`.
- **[verified] A callee that ignores r3, called while r3 still holds the caller's first
  parameter, takes that parameter.** `Lessons_GetShape()` -> `(nPlayer)` (Golfer
  `AI_FaceVector` 99.72% -> 100). Likewise a callee starting `clrlwi. r0, r3, 24` has a `u8`
  first parameter, and its callers pass a `u8` without `clrlwi` (Swing `GameEffects_SetHalfTime/5558`).
- **[verified] `fn(15, (u8)a, b)` and `fn(15, a & 0xFF, b)` differ for an int parameter `a`.**
  The original's `mr r0, r3; clrlwi r4, r0, 24` comes from `a & 0xFF` (or a `u8` parameter passed
  on); `(u8)a` gives `clrlwi r4, r3, 24` (GameMode11 `Lessons_ShowSwingHint`, 57.9% -> 100).
- **[verified] A redeclaration with different parameter types is an error.** `void f(int, s32*);
  void f(int, int);` (also int vs s8, int vs long) gives "identifier redeclared", so a file that
  includes the header cannot declare its own variant; cast the argument at the call site instead.
- **[verified] A function that leaves r3 alone before a call passes its own first parameter on**,
  and a `clrlwi` before the call gives that parameter's type. GameModeBattle `fn_800E7ABC`:
  `u8 fn(int a) { fn_800EA548(a); }` adds a `clrlwi`; `u8 fn(u8 bCheck)` is exact.
- **[verified] A `u16` return stored into an `s16` costs an `extsh` at the caller; `s16` does not**
  (GameMode5 `PlayNow_EndGame`: `fn_800D2994` as `u16` drops 93.93 -> 92.96).
- **[verified] m2c turns a register holding half of a constant into an extra argument.** When the
  next call's argument register already holds `lis rN, 'PG'` for a later constant, m2c passes it
  on. `Stream_RegisterLoadChunkCallback('PGAc', fn, 'PG\0\0')` was really two arguments: GameMode23
  `fn_800EDE7C`, GameMode24 `fn_800F0518`, GameMode5 `PlayNow_RegisterStreamClients` all went exact once it was
  dropped. Check each extra argument m2c shows against the callee's definition.
- **[verified] An unexplained `mr r3, r4` before the first call** means an unused first
  parameter: the function takes something in r3 it never reads (`Physics_GetFeetAngle_RightLeft(PhysicsBall_t*, f32, f32*)`).
- **[verified] 64-bit arguments skip r4.** `fn(handle, 0, k)` sites where the original sets r5 and
  r6 but never r4 are `fn(handle, (unsigned long long)k)`: a 64-bit integer goes in an aligned
  register pair (r5:r6). The animation-event lookups (`Character_GetTagTime`, `Character_IsTagValid`,
  `Character_CheckTag`, `Character_ResetTag`) take the 64-bit event id that `FEtm_PackName` packs.
- **[verified] A function that returns its pointer argument** keeps r3 untouched and works on a
  copy in another register (`mr r6, r3`); a `void` function advances r3 directly.
- **[verified] The caller's cast and the prototype's type decide the extension.** A `clrlwi` on
  an argument before a call means the call site casts, e.g. `fn((u16)x)`: a `u16` parameter alone
  does not produce it. Whether the caller emits `extsb` depends on the prototype the translation
  unit sees (`s8` vs `int` parameter), so declare the prototype per file to match what that
  file's callers do (GameMode8, GameMode10).
- **[verified] Callbacks with another return type are assigned through a cast.** When a function
  stored in a callback slot returns a different type from the slot (a `u8` function in an `s32`
  slot), EA assigned it with a cast, e.g. `p->pfn = (u8 (*)(int, int))fn;` (GameMode15). Changing
  the function's own return type to fit the slot changes its code and loses the match.
- **[verified] A `u8` result that the caller stores without `clrlwi` means the callee returns `int`/`s32`.**
  CodeWarrior masks a `u8` return at the call site. The reverse also holds: an `int` local returned from a
  `u8` function gives `clrlwi r3` at the return (`u8 b` there gives `mr r3`). FE_MessageTable GM_vEASBioGetLevel
  (91.25 -> 100 with an `s32` callee), GameMode4Menu LadderMap_IsRegionFinalNode (92.5 -> 100 with `int b`),
  GameModeDriver IsAMonthAhead and 5 others.
- **[verified] MWCC treats `s32` (long) and `int` as different types when redeclaring, and an empty `()`
  prototype clashes with one whose parameters are promoted (u8, s8, u16, s16, f32).** `void f(); void
  f(int)` compiles; `void f(); void f(u8)` does not. `tools/matching/declcheck.py` finds these before a fold.
- **[verified] When every caller masks a result with `clrlwi`, declare the callee `u8`** even if its body
  shows no mask (Stream_Progress: callers FEgolferanim FE_StreamFunc_SkinUpdate 97.0 -> 100). The callee's own score
  does not decide it; the callers do.
- **[verified] A call made in every branch of an if-chain is one call after it**, with the arguments
  picked per branch (GoFog FG_BlendFogForCamera 91.3 -> 98.75). `(f32)sqrt(...)` must be cast before
  multiplying by a float constant, or the multiply is done in double.
- **[verified] `li r3/r4` missing before a call is not a missing argument**: CW reuses a still-live
  argument register (char Character_SetClubsAndClothes).
- **[verified] A `(u8)` cast on each argument to an `int` parameter is computed once (CSE)**; a `u8`
  parameter masks at every call (Particle_DrawParticles 91.3 -> 96.4).
- **[verified] A call whose result EA ignores is a bare call statement**; assigning it to a later-overwritten
  pointer keeps a dead `mulli`/`add` (FEgolferanim FE_CharPositionOverwrite).
- **[verified] `const` on read-only pointer parameters changes argument-load order** (EASBStorage
  EASB_MergeTotals 94.4 -> 100, EASB_MergeProduct 90.2 -> 100, EASB_AddProductToTotals 83.8 -> 100).
- **[verified] A constant left in r5..r8 at a call is not always an argument**: it can be left over from a
  store just before (fe_craputils UserInfo_UnlockGolfer, EASB_RunRecountTotalsStep, BallGlow BallGlow_Draw). Check before
  adding parameters.
- **[verified] A caller's `extsb` on a result means the callee returns `s8`** (AICore_PhantomPuttMe); a `u16`
  parameter fed `(s16)(s8)f()` gives `extsb; clrlwi 16`.
- **[verified] `static const` locals for constant struct arguments** load just before each call where
  initialised locals load at entry; pass a global struct field by value directly, not through a local
  (LLDisSt_Gc.c RenderState_Apply).
- **[verified] EA's vector-scale helpers take the scale first** (TW07 `LLMath_Scale3(float, const float*,
  float*)`): Vec3_Scale / LLMath_Scale fixed in 149 calls; Physics_BallFlying became exact.
- **[verified] The late `void*` parameter copy also fixes argument-setup order** (hlaudtrackstm
  Stm_SendSilenceToVoices 84.5 -> 100: memset's `li r4,0` ahead of its size). Its plain form is a `void*`
  parameter: `f(void* pTrack) { TPerf* pperf = pTrack; ...`.
- **[verified, negative] Parameter order does not move StaticCam_GetFlybyInformation** (all 364
  float placements).
- **[verified] A callee's parameter order sets its callers' argument schedule**, even when every
  register stays the same. GoTerrain Ter_DrawPatchGround 98.46 -> 100 and Ter_BuildObjectDrawLists 83.6 -> 100 from
  Ter_AddObjectDraw's parameters in Ter_ObjectDrawData's field order. Worth a look wherever only the
  argument order differs.
- **[observed] A `const` pointer lets loads move past stores through another pointer**; EA's code
  kept each load after the previous store, so EA's parameters were not const. UISScreen fn_8016C270
  aligned 191 -> 153 (non-const pArgs through the whole script-call chain).
- **[verified] EA's late parameter copy (`mr r0,r3 ... mr rN,r0`): copy the parameter into a local
  through `void*`**: `TCharacter* pChar = (TCharacter*)(void*)pArg;`. A plain copy or a same-type cast
  is coalesced back into the parameter; the `void*` detour survives. Where the copy is declared
  matters. char Character_BeginLoadTexturesCallbackFE 22 -> 0, Character_BeginSwapTexturesCallbackFE 23 -> 0, Character_BeginLoadTexturesCallbackIG 21 -> 0 diffs.

### Compares and conditions

- **[verified] Nested `if`s vs one `&&`, and a flag vs a direct return.** `if (A) { if (B) x = 1; }`
  and `if (A && B) x = 1;` get different saved registers (PGATour `fn_800EE5B4`, 99.75 -> 100). A u8
  function's `bWin = 0; if (A && B) { if (C) bWin = 1; } return bWin;` was really
  `return A && B && C;` (`fn_800EE6A0`, 99.44 -> 100; no order of the flag form matched).

- **[verified] `return !(x == -1);` and `return x != -1;` end in a different instruction order**
  (GameMode11 `Lessons_PlayLine`, 93.9% -> 100).
- **[verified] A two-value choice `h = (n == 2) ? 6 : 7` compiles branch-free (`subi/nor/srawi`);**
  the original's `li 7; bne; li 6` is `h = 7; if (n == 2) h = 6;` (GameMode11 `Lessons_Update`).
- **[verified] A function that returns an enum keeps the branch**: `if (n == 12) return 5; return 6;` is
  branch-free in an `int` function and `li 6; bnelr; li 5` when its return type is an enum (Earnings
  `EarningsManager_ConvertLieType`, exact).
- **[verified] A boolean chain assigned to an `int` keeps the original's register order where
  `if (...) b = 1;` does not**: `bDown = (A || B) && (C || D) && (E || F);` (GameMode8
  `SpeedGolf_IsStartXYHeld`, 98.9% -> 100).
- **[verified] `n ? 0 : 1` and `n == 0` give the same instructions, different saved registers.**
  GameMode8 `SpeedGolf_TradeEventPoints`: `nOther = nPlayer ? 0 : 1;` put `nOther` in the original's register
  (91.7% -> 93.1); `nOther = nPlayer == 0;` and `!nPlayer` (89.4%) did not.
- **[verified] Float compares.** `if (a < b) return;` gives `fcmpo; blt`; `if (a >= b) return;`
  gives `fcmpo; cror eq,gt,eq; beq` (the NaN-safe form). When the original has a plain `bge`,
  the source was `if (a < b) { ...rest... }` - a block, not an early return.
- **[verified] `!(a >= b || c > d)` vs `a < b && c <= d`.** The original's float compares follow
  the source's operator: `>=` gives `cror eq,gt,eq; beq`, `<` gives `bge`, `> d` taken-branch-away
  gives a bare `ble`, `<= d` gives `cror eq,lt,eq`. Match the operator, not just the logic.
- **[verified] `x >= c` in an `&&` chain gives `cror; bne`; the original's plain `blt` is
  `!(x < c)`.** Same for `if (!(h2 < -60000.0f) && ...)`. (`fn_8005418C`, `fn_80055324`.)
- **[verified] `if (f)` on a float** compiles to `fcmpu cr0, fX, f0` (variable first) against a
  loaded 0.0; `if (f != 0.0f)` and `if (0.0f != f)` both give the constant first. Same test,
  different operand order. (`fn_800512BC`.)
- **[verified] Three identical branches after one compare** (`cmpw; blt; blt; blt`) are
  `(a >= b && a >= b && a >= b)`: a comparison macro written for several fields that are all
  the same value here (`RECORD_AT_LEAST` in `GameMode.c`).
- **[verified] `x ? 0 : 2` compiles branch-free** (cntlzw/neg/andc); EA's code has
  `a = 2; if (x == 0) a = 0;`. A flag from `(a || b) ? 1 : 0` adds a `neg/or/srwi` normalising
  step that a plain `a || b` does not.
- **[verified] Clamp as nested ternaries.** `x = (x < lo) ? lo : ((x > hi) ? hi : x)` gives the
  original's `bge; b; ...; ble; b` layout (fn_8005AD20).
- **[verified] A shared tail** (`beq L; lfs; fmuls; L:` where ours has two copies of the
  multiply) is one `if` with the conditions merged: `if ((a && b) || (rand & 1)) x *= -1;`.
- **[observed] A redundant test is really in the source.** `if (a == 5 || a != 5 && x < y)`
  compiles to an extra compare and branch that looks like dead code (GameMode2 `fn_800F8624`,
  exact); when the original has a
  second test of the same variable right after the first, write the redundant form out.
- **[verified] `bResult = a && b;` shares the `li rX,0` of an earlier zero store and narrows later;
  `bResult = 0; if (a && b) bResult = 1;` doesn't.** Emotion_UpdateSuspenseMeter 98.2 -> 100.
- **[verified] A range test on a state written as an unsigned byte: `(u8)(n - 2) <= 2`** gives
  `subi; clrlwi 24; cmplwi 2`. target TARGET_RenderMarker 92.8 -> 98.0.
- **[verified] Comparing a call's result with a field: the inline form puts the field first (`cmplw r0,r3`);
  a local for the result puts it first (`cmplw r3,r0`).** MC MC_SaveGameIsValid 99.69 -> 100.
- **[verified] `!(u & bit)` as an argument gives `rlwinm; cntlzw; srwi 5`; `(u & bit) == 0` gives
  `extrwi; xori`** (UKernel Kernel_ReleaseObject 91.9 -> 100).
- **[verified] A param compare gives `cmpwi` only when both the parameter and the field it is stored to
  are `int`** (GoARAM fn_800B65C0: u32 99.3, int param only 97.2, both int 100).
- **[verified] `!(a ^ b)`** gives the original's `xor.` where `a == b` gives `cmpw` (u8 field vs int
  parameter; Glows _RenderGlows).
- **[verified] Float tests: `if (f)` / `!f` put the value first in `fcmpu`**; `f != 0.0f` and `0.0f != f`
  both put the zero first (GoTerrain Ter_CourseLoadCallback, UNetwork Network_DownloadDataPNB, GoPostFx PostFx_DrawScreenDimming). A float
  `!(x < c)` gives a plain `blt` where `x >= c` gives `cror` (GoCamCont CameraController_PostEvent).
- **[verified] `b = b != 0;`** before a test reproduces `clrlwi; neg; or; srwi.` (char Character_PreRenderAll).
- **[verified] A local pointer to the array element flips `cmpw` operands** where swapping the `==`
  operands doesn't (GoTerrain Ter_DrawGrassGroundLayer3); `if (x) return 0; return 1;` in a `u8` function gives
  `cntlzw; srwi` where `return x == 0;` adds a mask (hwsRender_Gc HwsRender_IsGrassAllowed).
- **[verified] A caller's `cmpwi` on a returned pointer means EA tested it as a signed number**:
  `(s32)f() != 0` (GoPostFx PostFx_Reset).

### Returns, early exits and switch

- **[verified] A dispatch that tests the top case first can mean one more (empty) case.** With cases
  1 and 3 the compiler splits on a compare with 2; adding `case 4: break;` made it test 3 first,
  then 1, as the original does (FE_Manager `FE_GetBIOMovieName`, 97.6 -> 100). The asm shows a compare
  with the extra value when the case is there.

- **[verified] A byte test compiled `cmplwi; beq body; b end` is the last term of an or-chain of
  early exits**, not a switch: `if (a && b || PLR_IsAIPlayer(n) || gSession.nSplitScreen) return;`.
  A `(u32)` switch gives the branch shape with `cmpwi`; the or-chain gives the original's
  `cmplwi` (Golfer `AICore_PhantomThink` 99.03% -> 100, `AICore_CreatePhantom` 97.86% -> 100).
- **[verified] An explicit `case 1: break;` leaves a second unconditional branch after the
  dispatch** (`b end; b end`); `default:` in any position does not (GameMode8 `SpeedGolf_RunUpdate`).
- **[verified] Loop early exits: `for (...) { if (a[h] != 1) break; n++; }`** gives the
  original's test-at-the-bottom layout; `&& a[h] == 1` in the loop condition does not (GameMode8
  `SpeedGolf_HoleOverInit`, 92.5% -> 99.95%).
- **[verified] One shared `return` means one combined condition.** Four separate
  `if (...) return 2;` lines each get their own return sequence. If the original has several
  tests all branching to a single shared return, the source was `if (a || b || c || d) return 2;`.
- **[verified] The same rule from the other side: `bge skip; b end` at the last test.** Two early
  returns that became one `bne; b` are one `||` test:
  `if (pBall->bHoled || pBall->state == 2) return;`. Three early returns written as separate
  `if (...) return;` lines gave `beq end; beq end; blt end`. The original had
  `beq end; beq end; bge body; b end` - the last term of an or-chain gets the inverted branch
  over an unconditional one. `if (a || b || c) return;` matched (`EXPERT_ClubUp`,
  `EXPERT_ClubDown`).
- **[verified] A branch over a branch is a one-case `switch`.** `bne next; b exit` over an early
  return, `beq next; b end` in a chain of tests, or `beq L1; b L2; L1:` (instead of one
  `beq exit`) comes from structure the optimiser doesn't collapse:
  `switch (f()) { case 0: break; default: return; }` (fn_800E7828,
  GameModeBattle/BestBall/FourBall EndGame, a `Game_GetCourse() != 7` test), or
  `if (x == 0) { return -1; } else { return y; }` with an explicit `else` (PlayNow_GetMedalMark).
  `if (fn() != 8) { switch (fn()) { case 9: break; default: return; } }` matched SW_vUIRender3D's
  gate exactly; `if`, `||`, `&&` and `goto` spellings all fold to a single `bne end`. A plain
  `if (x) return;` always collapses, and an `if (x == 0)` gives a single `bne`; an empty
  then-block is optimised away. The compare is `cmpwi` for a `u8` switch operand; the
  original's `cmplwi` is usually the or-chain rule above (a `cmplwi` in a branch-over-a-branch
  means the test is the last term of an `||` chain of early exits, and that chain can take in an
  enclosing `if`). GameEffects DB30C/DBA50: `if (A && !b && !c) { if (!gpGame->b285) return; ...}`
  had `cmplwi; bne body; b end`; `if (!A || b || c || !gpGame->b285) return; ...` matched both
  (99.49%/99.08% -> 100).
- **[verified] A one-case `switch`** on a call result gives `cmpwi; beq case; b default` and the
  default path returns the value still in r3; an `if (x != 8) return x;` gives a single `bne`.
- **[verified] A return through the common exit is a `goto`/single `return`.** An early
  `return nRet;` (known 0) compiles to `li r3, 0`; the original's `beq end` that reloads the
  variable at the shared epilogue came from `goto done;` with `done: return nRet;`.
- **[verified] `goto` is fine.** A repeated "fail early, otherwise keep testing" pattern matched
  first time written with `goto done;`. Do not assume it must be nested `if`/`else`.
- **[verified] One result variable for every return.** A lookup whose float registers would
  not settle matched once both returns went through one local: `p = k * (i - 1); p = k * t + p;
  return p; ... p = 1.1f; return p;` (`Physics_EstimatePuttPower`, found by the permuter).
- **[verified] A boolean result** `return a && b;` (u8 function) gives `li r5,0 ... mr r5,r3` where
  r3 still holds the constant 1 used in the test; nested ifs setting a flag do not.
- **[verified] A draft that "falls off the end" still has real returns.** m2c sometimes shows a
  non-void function whose last path returns nothing, because the value is already in `r3`. The
  original still returned it explicitly: `SpeedGolf_TickRunDelay` (GameMode8) matched as
  `if (gPlayers[nPlayer].nC38 <= 0) return gPlayers[nPlayer].nC38; return 1;`. Leaving the return
  out is undefined behaviour; `lint.py` reports it (`ub-missing-return`), and no unit has one.
- **[verified] A lone `cmpwi` with no branch at the end of a void function is `if (nErr != 0) return;`.**
  An empty `if (...) {}` is removed entirely. SharedFileIOCallbacks SFIO_vFlushCallback 68.8 -> 100.
- **[verified] A string copy that walks a copy of its destination returns the destination** (r3 untouched
  on every path): `char* f(dst, ...) { ...; return szDest; }` (EASBStorage EASB_CopyString 94.3 -> 100).
- **[verified] A lone flag test before a non-void return is `if (flag) return X; return X;`** (the void
  rule above, for value returns; FE_CrAPDB FE_CrAP_GetAssetIndexFromCategoryAndSubCategoryIndexAndEntryNum 88.7 -> 94.0).
- **[verified] Two null tests that each go straight to the exit are two `return`s, not `||`** (`beq end;
  lwz; cmplwi; beq end`; AnimBlender SKABlendData_Shutdown 98.8 -> 100).
- **[verified] A `switch` inside a loop lays out its case bodies in source order**, not case-value order
  (GoStaticCam StaticCam_CheckHotZone).
- **[verified] A `u8` function returning an `int` local** gives the `li; li; clrlwi` join; a `u8` local lets
  CW use `bnelr` (LLDynTex DynTex_IsAsyncLoadingDone 80 -> 100).
- **[verified] A command reader returning the advanced pointer** wants the advance in its own local or as a
  post-increment in the `switch` (ShaderObjectsData ShaderData_ProcessTexAnimCmd, ShaderData_ProcessBlendModeCmd).
- **[verified] Early exits:** `if (A || B) return;` compiles B as `bcond; b exit` while separate ifs
  branch straight out (GoCamCont CameraController_CameraCollision); a `blt` to a return block placed after the fall-through
  code is a `goto` to a label after that code (char GetTerrainHeightAndNormal); a duplicated tail is
  written twice (`if (n < 30) { if (x) return 1; return t; } return t;`, fe_craputils UserInfo_IsGolferAvailable).
- **[verified] A switch's compare tree shows its empty cases**: add `case 0: case 3: break;` to get it
  (GoAnimalActors ActAnimal_Update, GoLighting LI_vUseLightingEnvironment); a one-case switch with default gives `beq A; b B`
  where if/else gives `bne` (char_state UpdateSKAState).
- **[verified] Block-scoped locals per switch case** allocate differently from one function-level local
  (EventInfo PGATourPopup_GetRow_EventInProgress); case labels merged into `default` (`case 3: default:`) reshape the compare
  tree or jump table (event EVENT_PlayerEmotionUpdated, NextShotType), and extra empty cases make the tree test a value
  first (LLInput_Gc Input_vUpdate: `case -2: case -3: break;`).
- **[verified] Return a local instead of an expression** so the register restores come before the last
  arithmetic (LLDynTex DynTex_GetMipmapBytes 90 -> 100); round up through a local written back
  (`n = a + *p; n = (n - 1) & ~(a - 1); *p = n;`, hwsBurn HwsBurn_CopyAligned); a round-up division only matches
  as `(size - 1 + n) / size` (MC_Gc MC_MountCard).

### Inlining and inline helpers

- **[verified] A type change inside an inline helper moves the caller's first loads.**
  GameModeFourBall_TeamBestPossibleScore matches when the helpers that pick the team's players return an
  EA enum constant as `int` (`return teamNum == 0 ? PLR_1_e : PLR_3_e;`); with plain
  `int` values it does not match. (`const int` as the return type does the same, but is a trick.) The neighbouring functions
  only match with the same choice written out: decide per function.

- **[verified] An inline helper that reads a global itself, rather than being passed it,
  changes register choice** (GameMode11 `Lessons_Update`'s hint helper).
- **[verified] An inline helper that takes a value by pointer changes register choice.** The
  GetHonors sort append matched only as `static inline void GM_AddPlayerIfScore(s32* aList, int* pnCount,
  ...) { if (...) { aList[*pnCount] = nPlayer; (*pnCount)++; } }` (Stableford `fn_800FE3FC`,
  Stroke `fn_800FF894`, 99.6% -> 100). GameMode12's used-up check likewise needed `s32* pPoints`
  copied into a local inside the helper. By value, or a plain append helper, stays at 99.6%.
- **[verified] No automatic inlining in game code.** Calling `GOLFERSTATE_Kill()` from a later
  function stays a `bl`; where the original has the body pasted in, write the body out.
- **[verified] Automatic inlining.** With `-inline auto` the compiler pastes small functions into
  callers that come after them in the same file. Symptom: a caller is much longer than the
  original and contains a copy of a helper's body; the original has a plain `bl helper`.
- **[other project]** `-inline deferred` makes functions come out in the reverse of source order.
- **[verified] A clamp whose result lands straight in the argument register** (`lfs f1, lo;
  fcmpo; bge; b call`) is an inline function returning early: `static inline f32 Clamp(x, lo,
  hi) { if (x < lo) return lo; if (x > hi) return hi; return x; }` used as the call's argument.
- **[verified] An inline accessor changes integer registers.** Reading `pRow->fDist[i]`
  directly swapped two integer registers; the same reads through a one-line
  `static inline` accessor matched (`Physics_EstimateShotPower`, found by the permuter), and so do two
  plain locals, `minDistance = pRow[i - 1]; maxDistance = pRow[i];`. When only integer registers
  around an array read are off, try locals, then an accessor.
- **[verified] An inline helper with early returns replaces a `goto` between two switches.** In
  `Physics_GetShotData` the inner switch's other clubs run the outer `default:` code. As a helper
  whose cases store through a pointer and `return`, the inner switch has no default and falls into
  the outer one; a helper that returns the value put it in another float register.
- **[verified] Repeated small expressions can be inline helpers.** `(f32)(1 - pBall->n84)`, used
  twice, matched as a one-line `static inline` (`Physics_GetSpinShare`, `fn_800539F8`); a value scaled
  in place (`x = pBall->sideSpinOverride; x *= k;`) matched where `pBall->sideSpinOverride * k` did not.
- **[observed] `mr r0, r3; ...; mr rN, r0` around a call's result** (the value passing through r0
  before its home register) is the mark of an inlined helper's return value. Seen in SW_vUIUpdateIK with
  the unexplained `beq L; b L` pairs there; a bool or void inline helper did not reproduce them.
- **[verified] A store whose value is forwarded, done twice, can be an inline `return a = b;`.**
  GameMode10 fn_800F1424 stores `gReplayData.nPinSet` into the session in a loop and once more at
  the end. It only matched as `static inline s8 f(void) { return gSession.x = gReplayData.y; }`,
  called in the loop and once as a statement. The same code written inline, or as two statements
  in the helper, keeps the wrong registers.
- **[verified] An inlined helper keeps its own shape**: `&&` conditions in the inlined copy can match while
  the real function needs nested ifs (GoStaticCam fn_8006509C / fn_8006596C).
- **[verified] A field reloaded at every use of a small formula** means EA used a macro, not an inline
  (GoAnimalActors ANIMAL_WAVE 94.4 -> 98.3).
- **[verified] An expression passed to an inline is substituted at each use of the parameter**, so the
  original can build the same value twice and take its bits apart again. Routing it through a static
  inline reproduces that (GoTerrain Ter_DrawObjectList 89.2 -> 99.45).
- **[verified] A pointer local one callee-saved register too low: assign it from a one-line static
  inline that returns the address** (`static inline Player* F(int n) { return &gPlayers[fn(n)]; }`):
  BreakLine_Reset 19 diffs -> 0, gbacable Gba_ReadPads 22 -> 11 (then a declaration swap -> 0), Skin
  SKN_SwapDesc 16 -> 7. The same for a value: `eLayout` read through `static inline u16 ReadU16(u16* p,
  int i)` moved r27 -> r31 (ShaderObjectsData ShaderData_ProcessPrimitiveCmd exact).

### Floating point

- **[verified] `x += c` vs `x = x + c` swap the `fadds` operands**, and which one matches differs
  from function to function (GoGolfCam `GolfCamera_InitGreenZoomToAimCamera` needed `+=`; its
  `fn_800C1D3C` needed `x = x * c` rather than `*=`). Try both.

- **[verified] `x *= c` vs `x = x * c` on an address-taken array element.** `v[3] *= 2.0f` loads the
  element first; `v[3] = v[3] * 2.0f` loads the constant first, as the original did (GoGolfCam
  `fn_800C1D3C`, 4 differing -> 0).
- **[verified] An unwanted fused multiply-add goes away when one local holds the step.**
  `f74 += 0.01f * (fDist - f74)` fused; `fDist = 0.01f * (fDist - f74); f74 += fDist;` kept the
  original's separate `fmuls`/`fadds` (GoGolfCam `GolfCamera_ProcessPostShotCamera`, 99.07 -> 100).

- **[verified] A MIN-style ternary whose result lands in a scratch register is its own
  variable.** `r = a <= b ? a : b;` with `r` separate matched; writing it back into `a` let the
  compiler merge them (GameMode8 `SpeedGolf_RunUpdate`).
- **[verified] A value the compiler CSEs into a callee-saved float register** (e.g. `100 - skill`
  used three times, first computed *after* a call) was a named local in the source, assigned
  right after the call whose result it is combined with: `r = Misc_RandFuncf(0); miss = 100 - skill;
  err = limit * (miss * r) / 100;`. Computing it before the call moves the `fsubs`.
- **[verified] Float locals coalesce by live range, not by name.** Two slopes computed in two
  halves of a function got different registers until they were two variables declared in the
  right place; the product `a *= t; b = p * (k * a)` in place of `p * (k * (a * t))` fixed the
  register numbers of a multiply chain. Integers too: one `s32 nCount` reused for two leaves
  became `nCountA`/`nCountB`, declared in that order (skalib `SKALIB_TrimLeavesCallback`, 99.93 -> 100).
- **[verified] A float parameter reused as the running value.** When the original's product
  lands in a different callee-saved register than ours and the operands of `fmuls` are swapped
  (`f1, f0` vs `f0, f1`), the source overwrote the parameter: `totalTime *= 60.0f; do { ...
  totalTime -= timeInterval; } while (totalTime > 0)` rather than a new `fLeft` local. (`Physics_TimedSimulation_local`.)
- **[verified] `a*a + b*b`** becomes `fmuls` + `fmadds` only when written with the right-hand
  square first in evaluation order, i.e. `dx*dx + dz*dz` where `dz` was computed first; a fused
  `x + y*z` shows up as `fmadds` where the original has separate `fmuls`/`fadds` - use a
  temporary for the product.
- **[verified] `a + b*c` where the original fuses the *other* product.** CodeWarrior evaluates
  the heavier operand first and fuses the last product into `fmadds`; swapping the operands in
  the source changes nothing. To fuse `spin * (...)` and keep `k * speed` as the addend, compute
  the addend into a local first: `t = k * speed; x = spin * (...) + t;`. An inline helper that
  returns the sum does the same, and puts its constants in the pool in argument order
  (`Physics_CalcAirCoefficient` in `Physics_BallFlying`).
- **[verified] `const` on a pointer parameter can move a load.** `Physics_HandleCollision` matches with
  `TGD_MaterialInfo*`; with `const TGD_MaterialInfo*` a load from it moves above a store to a local array.
- **[verified] A squared distance written inline.** `(a[0] - b[0]) * (a[0] - b[0]) + ...` matched
  where every spelling with a named difference was one register off (`Physics_CheckAnimalHit`).
- **[verified] Multiplication operand order.** With two variables, `a * b` and `b * a` produce
  `fmuls` with the operands in source order, so flip the C if only that differs. With a constant,
  flipping the C changed nothing: `x * 0.5f` and `0.5f * x` both came out constant-first.
- **[verified] Divide by a power of two becomes a multiply.** `x / 2.0f` compiles to `x * 0.5`,
  and the binary stores `0.5`, not `2.0`. It differs from a written `x * 0.5f` in two ways: the
  `fmuls` has the variable first, and the constant is loaded first (`lfs f0, 0.5; lfs f2, x`),
  where writing `x * 0.5f` loads them the other way round (STATEFUNC_ShowYardageUpdate). If a
  multiply by 0.5, 0.25 etc. has its operands the "wrong" way round, the source was probably a
  division.
- **[verified] A constant compared both ways as `x < c && x > -c` with `fneg`** comes from a local:
  `eps = 1e-6f; if (y < eps && y > -eps)`. Writing the literal `-1e-6f` loads a second constant.
- **[verified] A hoisted constant is a local.** `x * (1.0f / 128.0f)` with the constant loaded
  into the "wrong" FPR number: the original declared `f32 fInv = 1.0f / 128.0f;` at the top.
- **[verified] `x * (1.0f / 512.0f)` puts the constant first in `fmuls`; `x / 512.0f` puts x first**
  (uiText UIText_Draw 97.0 -> 98.7).
- **[verified] A shared product kept in a local sets the `fmadds` operand order** (UMatFlt mat44flt_EulerAngles).
- **[verified] Angles: write `x / 180.0f * PI`, not `DEG(x)`.** MWCC rounds some `DEG()` products one bit
  off EA's constants (175, -17, -5 degrees); objdiff masks it, constcheck catches it (GoLighting
  LI_vInitLightingEnvironment).
- **[verified] `(int)` before a float-to-u8 conversion** gives `fctiwz` + `clrlwi` (GoComicCam ComicCam_Init9ScreenRapidMode).
- **[verified] `(u32)` of a float held in a local calls `__cvt_fp2unsigned`**; the same cast of a literal is
  folded (DynChain DynChain_CalcSwaySpeed 75.5 -> 95.4).
- **[verified] A divide EA kept (`fdivs` by 1.0)** was a local set to 1.0f (FEgolferanim).
- **[verified] Divide by a power of two, not multiply by the reciprocal**: `/ 2.0f` gives `fmuls` with the
  dividend first (char Character_CalculateClipPoints). A stack vector can need `[4]` though only 3 are used, for the
  offsets after it (char Character_ClipTest).
- **[verified] A one-line float product in the wrong multiply order:** one multiply per statement with
  `*=` (PlaceBall_UpdateMomentums exact).
- **[verified] Late constant load in `c * x` (fmuls const,x):** write the min or ternary into its own
  temp; `0.5f * fTemp` alone still hoists the lfs above it. An unrelated statement between the temp
  and the multiply holds the load back. Here that was taking the address of a field used later
  (`p = &pObj->nMeshChild`, read as `*p` below): UObject.c Object_Render exact, found by an anonymous
  decomp.me user (https://decomp.me/scratch/SOh7Q). The three changes each do nothing or worse
  alone; leversweep.py has them as levers and finds the combination.
- **[verified, EA form] A float join set by if/else into a named block local**, then stored and
  clamped in place (`{ f32 f; if (c) f = E; else f = 0.0f; v[3] = f; } v[3] = v[3] < 0.0f ? ..`):
  GoCamScripts CamScript_Fade 8 -> 0 (store-to-load forwarding gives EA's `frsp`).
- **[verified] `x / c` becomes `x * (1/c)` only for positive powers of two from 2.0 to 1024.0**
  (2048, 4096, 16384, 0.5, 0.25, -128 stay `fdivs`), in every spelling and every compiler 1.0 -
  3.0a5.2. The frontend always hoists a loop test's load; `#pragma opt_loop_invariants off` on the
  function plus the test spelled differently from the divide (`*(const f32*)aStep` vs `aStep[0]`)
  gave CamUtils CamScript_fEvaluateCurve 98.48 -> 100 (labelled).

### Data, constants and symbols

- **[verified] Where EA's globals live: ordinary `.bss`, in link order, so game code builds with
  `-common off`.** The game's `.bss` (0x8019D540 to about 0x80261000) comes before the SDK's
  (0x802611A0 on) and follows the link order of the code that uses it; COMMON symbols would link
  after every `.bss`. With `pool_data off`, `-common` changes no function (all 7,647 scored the
  same both ways). So a shared uninitialised global is defined, non-static, in its owner file, with
  a plain `.bss` split (GameEffects `lbl_80202898`, DOL OK). Inside one object `.bss` is laid out in
  REVERSE definition order: define the file's globals last-address-first. `= {0}` moves a global to
  `.data`; don't. dtk's `common` split attribute is not for this (it turns every later `.bss` split
  into commons).

- **[observed] An all-zero small array in `.sdata` (not `.sbss`) was written with an initializer.**
  `u8 lbl_80281648[2] = {0, 0};` lands in `.sdata` and links (AlternateShot).
- **[verified] Base-last indexing of a big-struct global.** `gpSaveData[n].f` adds the base first;
  `((SaveProfile*)gpSaveData)[n].f`, an inline accessor returning `&gpSaveData[n]`, or a pointer local
  all give the original's `addis idx; addi; lhzx/stwx base` (PGATour `GameModeDriverPGATour_EndGame`, 92.08 -> 100).

- **[verified] objdiff scores a switch 100% even when its jump table points at the wrong case
  bodies**: it masks relocations. GameMode11 `Lessons_NextLesson` had case labels off by one and read
  100%; only the linked DOL (`doldiff.py`) showed it. A function with a `switch` in a unit that is
  not linked yet is not proven: linking is the real check.
- **[verified] An object's `.data` is 8-aligned**, so a `.data` range in `splits.txt` must start on
  an 8-byte boundary; a misaligned start adds padding and shifts all later data. `datamap.py` only
  lists data our object emits; a file that owns tables we still declare `extern` needs its range
  widened to the file's whole data block (GameMode11: 0x80192D20, not 0x801930AC).
- **[verified] A dead-stripped function leaves its constants in the pool.** GameMode12's
  `.sdata2` has 0.0 and 0.5 early, where no remaining function uses them first; an unreferenced
  function using 0.0f then 0.5f at that point makes the unit link. Such a placeholder is a
  compiler trick: tag it `// fake match:` (style.md, "Fake matches").
- **[verified] Float literals are pooled in `.sdata2` in the order they first appear in the
  source**; compiler-made constants (the int-to-float double) follow that function's literals.
  Folded or dead literals (`x * 1.0f`, `if (0)`, unused locals or inlines) get no slot.
- **[verified] A file-scope `const f32` is folded at every use and still emitted, so the value
  appears twice; a one-entry `const f32 x[1]` is loaded from the object instead.**
- **[verified] An unused plain `static` function in a header puts its float constants first in every
  file that includes it; the linker then drops the ones nobody uses.** `static inline`, `inline` and
  `static const` do not. One such 1.0 in game/frontend.h gives the pool order of 17 files.
- **[verified] A constant one bit off after linking can be a folded division.** GameMode8's
  0x3F7FBE76 is `59.94f / 60.0f`; the literal `0.999f` rounds to ...77.
- **[verified] An inline helper moves arithmetic after a call**: `n += SG_Score(t, s)` puts the
  multiply after the second call, where `n += s * 3 + t` computes it first (GameMode8
  `SpeedGolf_GetWinner`, 89.9% -> 98.2%).
- **[verified] An exact unit can still fail the link on function order.** objdiff scores each
  function by name, so a function defined out of address order reads 100% while the linked
  `.text` shifts. GameUI `GUI_SetEndOfGamePending` was defined after `GUI_PauseMenuClosed`; moving it fixed the DOL.
- **[verified] A constant the original has twice means the original was two files.**
  CodeWarrior keeps one copy of each constant per file. GameMode10's code emits one int-to-float
  conversion double; the original has two (`lbl_80284688`, `lbl_802846A0`), each with the
  constants of one half of the unit, so the unit is two original files.
- **[verified] Constants shared with undecompiled neighbours mean the unit is a slice.** char_state
  uses three constants from a pool at 0x80283CD8 that neighbouring code also uses; it can link
  only once the unit is widened to own the whole pool.
- **[verified] An exact unit can still break the linked build.** objdiff compares functions; the
  DOL check also needs the data layout. A unit whose C makes the compiler emit its own data (the
  8-byte int-to-float constant `0x4330000080000000` in `.sdata2`, a string literal, a static)
  adds that data to the link and shifts the original's, so `main.dol` fails although every
  function is 100%. Check each new unit's object for data sections before marking it Matching.
- **[verified] Floating-point constants belong to a file.** Each source file gets its own copy of
  constants like `1.0f` in `.sdata2`. Symptom: every function reports 100% but the final hash
  check fails. Fix: add the constant's address range to the file's entry in `splits.txt`. First
  check that nothing outside the file references that address.
- **[observed]** Constants appear in `.sdata2` in the order the file first uses them. Neighbouring
  constants used by neighbouring functions suggest those functions share a source file.
- **[verified] Short string literals live in `.sdata`.** A literal of 8 bytes or less (`"tball"`,
  `"Glove"`, `"Swing.c"`) is addressed `li rX, sym@sda21`; longer ones `lis/addi`. When the original
  has an sda21 string, write the literal, not `extern char lbl_...[]` (Swing_LoadTuning exact).
- **[verified] Symbol names matter to objdiff.** Naming a global `gFoo` in C while
  `symbols.txt` still says `lbl_...` counts every reference as a mismatch; rename the data
  symbols (with `scope:local` for statics) at the same time as the code.
- **[verified] `volatile` shows up as reloads.** A global that is reloaded before every use in
  one function but loaded once in another is `volatile`. In UStream.c exactly the scalars the
  DVD-read callback writes (`gbReadPending`, `gpReadBuffer`, the ring indices it advances) are
  volatile; the main-thread-only indices are not. That is the author's intent, not noise.
- **[verified] A struct's size can be proved by a `Mem_cpy` of it** (CameraScriptSettings_t 0x118).
- **[verified] `volatile` on a global that interrupt callbacks write** (LLDisp_Gc's DispSync) fixed five
  functions at once; this is real volatile, not a fake match.
- **[verified] `UISEvent.c` was built with `-pragma "pool_data on"`** (strings through one base register).
- **Linking:**
  - A unit's `.data` range ends at its own 8-byte alignment, not the next object's 32-byte alignment
    (GoARAM). The last object in `.sdata`/`.sbss` ends at the true section end, not rounded to 8 (CARD).
  - A linked unit cannot be `--extend`ed over a gap until every gap function is exact (the Matching C
    must define them all).
  - The linker strips functions nothing calls, with their constants and `.sbss`; a misnamed caller can
    make a used function look unreferenced (CARDSetAttributesAsync).
  - A dead instruction after an asm function's tail branch (`b TRK_main; blr`) must be counted in the
    function's `symbols.txt` size. Otherwise dtk makes a `gap_` symbol from it and objdiff scores the
    function below 100 although the DOL links (InitMetroTRK: size 0x94 -> 0x98, 97.3 -> 100).
  - `.bss` definitions go in reverse address
    order, and `.bss`/`.sdata` ranges end at the last symbol's padded size (Trax).
  - lint reports `ub-no-prototype` when a trailing `// comment` sits on a function-definition line: put the
    comment on the line above (SkinBurn SkinBurn_RenumberChannelMatrices).
  - **A unit whose `.sdata2` constants come out in the wrong order** (every function exact, DOL fails) had a
    function EA's linker stripped. Put an unused `static <System>_OrderConstants` that uses the out-of-order
    constants, in EA's order, just before their first user; check with `objdump -s -j .sdata2`. `x * 1.0f`
    is folded away and emits nothing; `x + 1.0f` works. Linked this way: SFXGlow, ScreenClear,
    GoCamCont, GoCamera, GoLighting, char_state. Inlining the callee is not the cause.
  - A string literal lands in `.sdata` where its function is compiled: data defined before that function
    comes first (GoBallShadow). `.sbss` definitions go in reverse address order.
  - A redundant `(T*)a - (T*)b` size in a `memset` is not folded to a constant and breaks the link; use a
    sum of `sizeof`s (`offsetof` is not on the game include path).
- **[verified] Link: `.sbss` defined last-first also flips chained assignments.** With the globals in
  reverse address order, `a = b = c = 0` stores in the opposite order; write the chain low address first
  to keep EA's store order (ShaderObjectsData: the only DOL differences were two chains).
  The reverse also happens: two separate `x = 0; y = 0;` stores can come out swapped (the source order
  does not change it), and only a chain restores EA's order (Stream_InitModule: `gReadyRingHead =
  gReadyRingTail = 0;`). objdiff scored the function exact before: it compares the relocation names,
  and two stores of the same register to two small-data globals swapped only show in the DOL.
- **[verified] Link: a global the code never references is dead-stripped**, so the unit's `.bss` comes
  out short. Declare the used object at the symbol's full size instead (LLFileIO_Gc gDiscFilePaths: 0x2000
  symbol, code uses 0x1000). An opaque SDK stand-in type needs the real type's alignment or the
  padding before it goes missing (OSThread: f64 array for 8-byte alignment).
- **[verified] Unity builds**: char.o's `.data` would start at 0x801870FC, which our 8-aligned
  sections cannot do; `#include "char_tex_manager.c"` into char.c (one TU, as TW07's
  golf2_unity.cpp) links it (char Character_LoadTextures). Suspect one when a unit's data starts
  off 8-byte alignment.
- **[verified] 4-byte `.sbss` gaps before 8-aligned small globals are file boundaries**: LLTex linked
  with `__attribute__((aligned(8)))` on two u8s; split at the gaps into ObjCounter, RPN and LLTex it
  links with plain globals.
- **[verified] Pool order**: a function static (even block-scope) is emitted when its function
  starts, and an int -> float conversion's constant is pooled after the function's literal
  constants; a function that is never called and uses the constants in EA's order fixes both
  (uiArc's UIArc_OrderConstants).
- **[verified] A string pool in `.rodata`** needs `-str reuse,readonly` on the unit (UISEvent: its
  strings sat 0x28 off, behind the switch tables in `.data`).

### Inside the register allocator and scheduler

How CodeWarrior's backend allocates registers and schedules instructions, measured with
mwcc-debugger dumps. These levers reproduce EA's output, not necessarily EA's source, so try EA's own forms first (TW07's declarations, one local per job, the unswitched
loop). Read the compiler's view before guessing: mwccdbg's last pass, a `rasim.py` replay,
`sched750.py`.

Which lever first, by symptom (each has its entry below):

- Only the order inside one block differs, registers right -> `sched750.py deadsearch`, then a dead
  `(s64)(s32)` round trip on the value it names (its srawi takes an issue slot; also reorders float
  ops). Entry-block parameter copies in the wrong order -> a signed 64-bit index product
  (non-power-of-two size). Independent entry `li`/`rlwinm` order -> `#pragma scheduling once`.
- A kept `mr rX,rY` that no copy chain reproduces -> the OR lever (`x | y`, y a separate integer
  local). A call result's `mr r0,r3 ... mr rN,r0` -> the 64-bit shift self-assignment after the call.
- EA copies a different parameter register than ours -> `#pragma optimization_level 1|2`, or the
  late `void*` copy.
- Register order rotated, the candidates sitting at 28 neighbours (rasim trace) -> add one codeless
  neighbour: a dead srawi (inside a block), a 64-bit OR high word (across blocks), a coalesced
  inline-parameter phantom, a `(s64)` call argument. Remove one: a local declared later, a separate
  local per job.
- Float saved-register order wrong (constants or call temps coloured first) -> inline-parameter
  phantoms (two-definition inline parameter), or one-element arrays numbered by first use.
- A value must stay live with no code -> across blocks: a 64-bit OR high word; inside one block:
  only a dead srawi (nothing else extends liveness).
- A local must colour above/below a frontend temp (declaration order cannot do it) -> change the
  webs: a fresh local per job stays a local; a reused variable's later webs become temps.
- A hoisted address or constant folded into its users -> a two-definition phi (if/else, same value).
- EA puts loop preheaders at the function's end -> the code in an inline (goto cleanup).
- A 2-instruction block in the wrong order that our build never schedules -> EA's block had a third
  instruction (a coalesced copy) there.
- Spill slots or spill set wrong -> declaration order (slots follow vreg order).

- **[verified, fake-match class] A kept `mr rX,rY` may be `or rX,rY,rY`** (the same encoding,
  e.g. 7F7EDB78 = `mr r30,r27`). The register allocator only coalesces opcodes flagged "is a
  move" (flag 0x10 in the opcode table; coalescing routine at 0x57b9b0 in GC/2.6 mwcceppc.exe):
  PC_MR has it, PC_OR does not. So an OR whose two operands become one register survives every
  copy-propagation pass and is never coalesced. Write `x | y` with y a separate local holding the
  same value (`int b = bLast; ... = b | bLast;`); `x | x` and `x | Read(x)` fold in the frontend.
  Where the OR sits sets its priority: in the inner loop's store it was a hoisted inner temp and
  took r30 (EA); once at the outer loop level it took r29. UISScreen fn_8016AEEC 99.44 -> 100
  (labelled). Try it first on UIS kept copies that no copy-chain form reproduces.
- **[verified] A spilling function's final registers come from the LAST regalloc pass**: pass 1
  spills, pass 2 recolours. Read the last pass (mwccdbg's summary now marks superseded passes);
  `rasim.py --pass` replays it, including the spill-cost choice (lowest cost / remaining
  neighbours, ties to the last in vreg order) and coalesced (phantom) neighbours.
- **[verified] After a spill, a copy blocked from coalescing in pass 1 can coalesce in pass 2 and
  become a permanent extra neighbour**: Golfer AI_ChooseTarget, a separate local for the governing
  attribute (`nA = EXPERT_AccuracyType(..); nSkill = PLR_GetStat(p, nA, ..)`), 18 wrong
  registers -> 9, 98.66 -> 99.56.
- **[verified] Locals declared after a crowded variable leave the graph first and lower its
  remaining-neighbour count**: CameraScript_LagAimMarker's fMin had 33 (limit 31 for FPRs); the
  reciprocal and a length pulled into locals declared after it: exact.
- **[verified] An empty `if (field) {} else {}` whose condition reads a struct field makes the
  frontend share that field's address** (EA's kept `mr`+`addi` address copies): Swing
  SW_KillVibration exact (labelled fake; possibly a compiled-away assert).
- **[verified] An inline getter's parameter is a frontend variable numbered below the frontend's
  shared temps**: Character_SetupForShot exact (labelled).
- **UIS kept copies (mechanism)**: each copy-
  propagation pass removes only the last link of a copy chain; a surviving copy is still coalesced
  unless both sides interfere; `void** q = &p;` gives EA's copy but adds a store. EA's source form
  is not found; AI_ChooseTarget's last miss (an extsb writing the frontend temp directly) is the
  same class.
- **[verified, fake-match class] `#pragma scheduling once` ... `#pragma scheduling reset` around
  one function runs one scheduling pass instead of two.** With two, the pre-RA pass always puts
  an entry block's `li` after every independent rlwinm (whatever the C order); one pass keeps
  EA's `clrlwi, li, clrlwi`. UISScreen fn_8016C6C4 90.48 -> 100 and fn_8016C614 90.21 -> 100
  (labelled). File-wide it is wrong: 12 other UISScreen functions drop (fn_8016B09C 100 -> 72).
  Worth a try where only the order of independent entry-block instructions differs.
- **[verified, fake-match class] `#pragma optimization_level 1|2` ... `reset` around one function
  keeps a parameter copy that -O4's extra copy-propagation passes fold.** Copy propagation works
  per use; at -O4 uScreen is folded into its incoming r5 before a call's argument setup, which
  forces `extsh r4,r5` ahead of `mr r5,pStudio` and a copy of pStudio instead of EA's copy of
  uScreen (a 3-cycle of argument registers). UISApi fn_80168F5C 88.15 -> 100 with level 1 alone
  (no source change); fn_801694A0 92.97 -> 100 with level 2 plus one u16 local copy each of
  uGroup / uScreen (level 1 alone: 16, level 2 alone: 7). Worth a try where EA keeps a `mr` copy
  of a parameter register and ours copies a different one.
- **[verified, fake-match class] A dead `(s64)` high word adds one register-allocation neighbour
  to everything live at its def, but it disappears only in a call's argument block.** The post-RA
  peephole deletes a dead `srawi` only when a later instruction in the SAME block overwrites its
  register; the argument moves before a `bl` do, so put the `(s64)` on a call argument (the
  parameter converts it back). Anywhere else (a pointer init, a loop condition, a loaded field)
  the srawi stays in the output. UISEvent fn_80165ACC 99.08 -> 100: natural form (no copies) with
  `fn_8016B0F8(pStudio, (s64)*pData, (s64)nArgs, pArgs)` lifts pStudio, uScreen and p from 27 to
  29 neighbours, so they leave the graph in the second sweep and take r31/r30/r29 (rasim replay).
  The deletion rule is "not live out of the block": a srawi whose register
  is dead at the block's end also goes (the fake version of BFX_vRender: r0 before a call), and inside a loop a dead
  srawi is never deleted (GameMode22 GameMode22_DecideWinner lab tests).
- **[verified, fake-match class] An index written as a signed 64-bit product adds an early
  instruction that leaves no trace.** `(u8*)p + (s32)n * (s64)sizeof(T)` in place of `&p[n]`
  makes `li rK,size; mulhw` for the dead high word; the pre-RA scheduler issues the `li` in the
  entry block's cycle 0, which moves the other cycle-0 instruction (a parameter copy) later, and
  both dead instructions are gone after allocation. UISScreen fn_8016B188 99.86 -> 100 (EA copies
  pScreen before pStudio and loads pData into r4). `pNodes[(s64)n]` / `[(u64)n]` do nothing and
  `[(s64)(s32)n]` leaves code (20). Worth a try where only a parameter-copy order in the entry
  block differs.
- **[verified, fake-match class] A dead `srawi` deleted after allocation makes that block get
  scheduled again, on physical registers.** Blocks scheduled before allocation carry a
  "scheduled" flag (mwccdbg `{000c}`) and the post-RA scheduler skips them; when the post-RA
  peephole deletes an instruction in the block (the dead high word of a `(s64)(s32)` round trip
  survives allocation as `srawi r0,rX,31`), the flag is cleared (`{0004}`) and the post-RA
  scheduler reorders the block with the real registers (anti-dependences included). UISScreen
  fn_8016A510 (with nNode as both loop counters, 12): `if (((UISScreen*)(s64)(s32)pScreen)->pData
  != NULL)` gives EA's entry `mr r23,r3; lwz r3,0x10(r4); mr r24,r4` (10), and `add =
  *(UISVec4*)(s64)(s32)fn_8016C18C();` EA's order of a struct copy's loads among fmuls in the
  call block (0). A switch per block: worth a try where only the order inside one block differs.
  Note: an entry block is merged into the prologue block (and rescheduled there) only when the
  prologue saves no FPRs.
- **[verified] The last scheduling pass skips blocks the first pass scheduled unless an
  instruction in the block was inserted or deleted after it; register allocation deleting
  coalesced copies counts** (so does the post-RA deletion of a dead srawi: UISScreen
  fn_8016A510). A block that starts with a call result's copies (`mr r128,r3; mr r35,r128`,
  deleted when the value stays in r3) is always rescheduled after allocation; EA's may not have
  been (hlaudtrackstm Stm_Tick: setting the mark in memory gave EA's block exactly). A real branch
  between the call and the loads keeps the first pass's order but costs its compare: the frontend
  folds every constant condition and no backend pass removes a compare.
- **[verified, fake-match class] Volatile loads keep their order in both scheduling passes**, a
  way to pin independent loads the last pass reorders: Stm_Tick 99.10 -> 100 with
  `((volatile TPerf*)pperf)->u.stm.pStream` / `.uReadPos` and
  `((volatile TStmPlayListEntry*)pStream)->uOffset` (same values), the cap computed first. Needs the exact
  subset: any two of them, or one more (uLength), do not match.
- **[verified, fake-match class] The "load deletion" pass removes an unused `li` only when
  constant propagation changed something in the function.** An OR against a zero word triggers it:
  `(((u64)(u32)p << 32) | (u64)(u32)p) >> 32` is p again, but the zero low word it folds makes the
  pass run, and a leftover `li 0` (from other identity chains) is deleted instead of being reused
  by the second CSE for a later `i = 0`. It also adds copy-propagation passes, so levers that
  count copy-chain links need retuning after it. UISEvent fn_80165E9C 95.59 -> 100.
- **[verified, fake-match class] A copy chain written after an instruction makes a parameter's
  saved copy its LAST link, which fixes the entry order.** `p = (T*)(u32)((u64)(s64)((u64)(u32)p
  << 32) >> 32);` (an identity; six of them in UISEvent fn_80165E9C) keeps copies of p until late
  passes, so the pre-RA scheduler issues the pool base's `addi` before the `mr` of the parameter
  (EA's order). Chain back into the parameter itself: a new local gets a higher vreg and the
  wrong register; signed-shift or `(s64)(s32)` links leave dead srawi readers that pull the chain
  early.
- **[verified, fake-match class] A dead `(u32)(s64)(s32)x` can reorder a whole block through the
  first scheduling pass**, not only add an allocator neighbour: its `srawi` takes an issue slot
  and an integer unit (and the 750's rule that an integer op cannot issue beside a busy unit if it
  touches the register just defined there), so the first pass's order changes, the registers
  follow from the new live ranges, and the srawi is deleted after allocation.
  `tools/matching/sched750.py deadsearch` predicts which value to put it on. GoShaderObject_Particle_Gc
  SD_vShaderObject_Particle_Dynamic_Render 97.89 -> 100: the round trip on n in `if (nLive <= (u32)(s64)(s32)n)` gave EA's
  order and registers (pVerts back to its plain form); the same round trip on nFirst * 36 had given
  every register but left 4 instructions out of order, and one on `n = ...` itself keeps a copy.
- **[verified] Inside a block, only a dead `srawi` extends liveness.** The allocator's liveness
  skips a dead instruction entirely, except `srawi` (it sets XER[CA], so it is never "dead"): a
  dead srawi interferes with everything live across it and keeps its source live up to it. A dead
  `or`/`rlwinm`/`mulhw`/`li` gets 0 neighbours, but a dead `or` feeding a srawi is live, so
  `srawi(a | b)` keeps both a and b live, and both go after allocation. Fake-match form (low word
  = pPos, logic unchanged): `pPos = (f32*)(s32)((u64)(u32)pPos | (((u64)(s64)(V) >> 32 |
  (u64)(u32)(P)) << 32));`. goballfx BFX_vRender 16 -> 0 aligned with three such statements
  (placed early in block order so they issue before the UV add), 97.80 -> 100. The real form needed
  none: each array indexed by the player at every use (no `pPos` local) and the four vertex colors
  set in a `for (i = 0; i < 4; i++)` loop, which the compiler unrolls. Written out four times, the
  same stores are 18 instructions off: try the loop before a trick.
- **[verified, fake-match class] A 64-bit OR high word keeps a value live ACROSS blocks and leaves
  no code.** The backend has no dead-code pass for non-copies: the high word of a 64-bit op whose
  low word is used survives to allocation, and the post-RA peephole deletes it outside loops.
  `nWinner = (s32)((u64)(s64)nWinner | ((u64)(u32)pPlayer << 32));` after loop 1 keeps pPlayer live
  to the loop's end (11 -> 24 neighbours): GameMode22 GameMode22_DecideWinner 97.96 -> 100. The low word must
  reduce to a copy (`+` leaves `addc`; an unsigned OR/XOR folds the high word to a copy: use the
  `(s64)` form). Within a block it does nothing (liveness is global there; use a srawi). Also
  UISScreen fn_8016A2D4 (uEvent kept live across the calls). Dead copies never get this far: the
  first copy-propagation pass deletes every dead copy at once, even under `opt_dead_assignments off`.
- **[verified, fake-match class] A dead srawi fixes float scheduling too.** A srawi that is ready
  early takes the first free issue slot whatever its source, pushing a float op back: uiArc
  UIArc_Draw (EA's first pass issued fV0's `fadds` after the other corners' `fsubs`, the one
  interference rasim said was missing). Host it on an int already live through the block, or its
  GPR moves: `((s32)(s64)(s32)pArc->uFlags & 0x10)` in both ternaries, 98.26 -> 100.
  `(s32)(s64)x` without the inner `(s32)` makes no srawi.
- **[verified, fake-match class] More evidence for the signed 64-bit product**: UISApi fn_80169D90
  66.85 -> 100 (`(u32)((s32)(nScreens + 1) * (s64)sizeof(UISScreen))` on the screen term: its
  `li; mulhw` joins the pre-RA schedule). A power-of-two size folds to a shift and leaves no mulhw
  (the handlers term: no effect). UISApi fn_80169C0C needed seven dead instructions in total:
  `#pragma optimization_level 2` + four u32 parameter copies + three `(u32)(x * (u64)sizeof(T))`
  products (64 -> 0 aligned; six gave 1).
- **[verified, fake-match class] A call result's kept copy (`mr r0,r3 ... mr rN,r0`): a 64-bit
  shift self-assignment right after the call**, `x = (s32)((s64)((u64)x << 32) >> 32);`: it becomes
  a copy chain after x, so the call-result copy survives the copy-propagation passes. UISApi
  fn_80169858 99.34 -> 100; UISScreen fn_8016A2D4 (nRet), fn_8016AD54. For a signed value keep
  the inner `(u64)(u32)` (a `(u64)(s32)` leaves a dead srawi of x that takes r0: fn_8016AD54 31 vs
  8). Each extra copy-propagation pass in a function eats one link: add
  `x = (s32)(u64)(u32)x;` for exactly one more. Works only on copies from a physical register
  (fn_80169DC4: no effect on plain local copies).
- **[verified] `x = (u32)(s32)x;` as a statement** is dropped by the frontend but still counts as a
  redefinition for its copy substitution: later reads keep x instead of its source (UISScreen
  fn_8016A2D4; it also restored the nRet chain after an OR woke constant propagation).
- **[verified, fake-match class] Loop-carried copies**: `pLoop = pNode;` before the loop and again
  inside it keeps EA's copies of a pointer (UISScreen fn_8016AD54, then fn_8016ABBC 96.23 -> 100
  with the same recipe + rasim declaration order). A copy that steals a pre-RA slot from the load
  after it: read the carried copy into a second local first (`pPrev8 = pLoop8; pLoop8 = pNode;
  call(.., pPrev8->ppGroups[i])`, 3 -> 0). Needs the source copy and the carried copy in different
  blocks; in a one-block preheader they interfere and the in-loop copy stays (fn_80169DC4).
- **[verified] OR lever, details**: the second operand must be an integer local of another type
  (`void*`/`T*` copies fold; `(u32)p | x` with `u32 x` folds; UISScreen fn_8016C270 153 -> 81, then
  exact with a `(void*)` copy of pStack declared first). Several ORs of one source in one
  preheader are merged by the backend CSE unless each uses a different integer type (u32 / long /
  int: UISApi fn_80169DC4 96.74 -> 99.39). The post-RA peephole rewrites the first load after a
  kept copy to the copy's source only for a real `mr`, not for an `or` (fn_8016ABBC).
- **[verified] Copies the allocator coalesces**: only temp -> temp copies (a named local is never
  merged, a parameter copy excepted), and a copy whose source stays live is not coalesced; a copy's
  destination does not interfere with its direct source. A parameter vreg that dies before the
  first call is always merged with its incoming register (UISScreen fn_8016A2D4, UISApi
  fn_80169DC4, Particle_DrawParticles). The frontend keeps a user copy variable only when its right
  side is the first occurrence of a CSE'd cast; `int` and `long` casts form one CSE group, `(u8*)`
  another, `unsigned int` none (fn_80169DC4).
- **[verified, fake-match class] A two-definition phi keeps a hoisted stack address**:
  `if (pRate->u10) { pArg1 = &aArgs[1]; pArg2 = &aArgs[2]; } else { same }` right after
  `if (pRate->u10 == 0) continue;` stops every folding pass from putting `addi rX,r1,4` back into
  the stores; CSE reuses the continue test's cr0, the branch disappears. UISApi fn_8016A030 94.83
  -> 96.33 (every instruction EA's; lever from UIStudio fn_80166098).
- **[verified] A u8 flag test can delete a loop's `li i,0`**: constant propagation turns the u8
  `!bLoaded` test's rlwinm into a copy, which lets load deletion drop the loop counter's `li 0`
  (the late CSE then makes the offset a copy of i). `u32 bLoaded` keeps EA's code: UISApi
  fn_80169590 5 -> 0 aligned (int/s32 2, u16 5).
- **[verified, fake-match class] A longer compare chain at entry adds the neighbour a parameter
  lacks**: `if ((u8)(s32)(s8)bAll)` (extsb -> rlwinm -> cmpli, folded back to `clrlwi.` after
  allocation) gives the test temp a second pre-RA slot touching pStack: UISApi fn_80168CD8 26 -> 0.
  Other UIS entry-copy-order misses may share the cause.
- **[verified] The frontend keeps a variable's name only for its FIRST web; each later independent
  web becomes a frontend temp** (@N, numbered after the loop IVs and CSE temps, in first-def order,
  and coloured before every local). Both directions are levers: a fresh local per job stays a
  local (char Character_LoadTextures: k/m for the second name loop, 28 -> 0; skalib SKALIB_PlanBank
  `pCurOverlay`,
  own `n`; LLTex TX_spParseTextureGroupFromStream palette counter k); reusing a variable makes the
  later web a temp (skalib SKALIB_LoadSacClips: i also as the overlay search counter gives EA's
  `mr` IV copy, 97.36 -> 100). Giving a pointer an earlier dummy use turns its later array webs
  into temps (uiProcessInterface UI_ReadControllers: `pPressed = &n38; pButtons = (u32*)(void*)pPressed;
  *pButtons = 0;`, 99.94 -> 100).
- **[verified] Frontend CSE temps are numbered in order of each expression's SECOND occurrence**
  (the first one only records it): add a late extra use to get a late-coloured temp (as the
  fake version of goballfx BFX_vRender did).
- **[verified] A one-element local array (`f32 fR[1]`) is scalarized into a frontend temp numbered
  in order of first use**; a dead store (`fR[0] = 0`, removed) counts as a first use. That puts
  locals among the temps (uiArc UIArc_Draw, 98.08 -> 98.26). A real array used only with constant
  indices does the same, so try `vColor[4]` before `fR[1]`, `fG[1]`...: uiArc now has vColor[4],
  aSinCos[2], aCornersU[4] and aCornersV[4], and an inline that clears its output array first.
- **[verified] Inlined variables are numbered above the caller's hoisted temps**: an inlined
  function's locals get vregs above them (first declared = lowest), its parameters between the
  temps and those locals (UISApi fn_8016A030
  64 -> 18 aligned, not exact). A `static inline char* Get(char* p) { return p++; }` parameter is
  numbered before every other inline temp (UISScreen fn_8016B844: pStart r26, 34 -> 0).
- **[verified, fake-match class] An inline parameter assigned twice gives coalesced float
  phantoms.** A copy is coalesced only into a frontend temp (inline parameters are temps) and only
  if it survives copy propagation (the destination has a second definition): `Calc(f32 x, f32 y)
  { if (x <= y) x = y; return x; }` around an identity `Read(expr)` makes one permanent neighbour
  per call, which fixed the saved-FPR order of the loop constants: Particle_DrawParticles 99.36 ->
  100 (`fRed = Calc(Read(v10 * t + v0), v20)` for each channel; a named copy local does nothing).
- **[verified] Spill slots are handed out in vreg order** (locals in reverse declaration order),
  so declaration order sets EA's slot map (skalib SKALIB_PlanBank; uiArc's f64 corners). A local
  declared inside a loop body numbers after all function-level ones, and the spill tie goes to the higher
  vreg (SKALIB_LoadSacClips nRangeAramBytes; declared last of the function's 32-bit locals it matches too). A value that is stored and read back (`nClips +=
  nLibClips; nClipsAll = nClips;` instead of the sum into nClipsAll) turns the reload into a copy
  (load deletion) and moves the variable's allocator priority: SKALIB_PlanBank 57 -> 0 aligned.
- **[verified] The spill cost**: each def costs its loop weight, each use twice its loop weight
  (named vregs all agree); when every node is stuck, the lowest cost / remaining neighbours is
  picked and coloured last (UISScreen fn_8016A2D4: one store inside a loop made uEvt cost
  17 against pbOut's 3).
- **[verified] A 2-instruction block EA scheduled differently from ours means a deleted
  instruction**: our such preheaders are never scheduled (`{0004}` in every pass), so EA's block had a
  third instruction, a copy coalesced away by allocation. MC MC_MergeRecords: EA's `add row; li k` =
  loops walking a named `GAME_RECORDS_t*` view (labelled fake), 20 -> 0 aligned.
- **[verified] The pre-RA scheduler breaks equal-height ties by block order** (the statement
  written first wins; pick order: critical-path urgent, then more successors made ready, then
  height). GoShaderObject_Particle_Gc SD_vShaderObject_Particle_Dynamic_Render; `sched750.py` models it.
- **[verified] Replay the allocator offline**: mwccdbg's `regalloc-*-pass-1-all/assigned.txt` are
  enough to rebuild the priority list and colouring exactly (all 122 GPRs of LLDynTex DynTex_RecolorTexture,
  all 98 FPRs of Particle_DrawParticles); a search over declaration orders against the replay found
  EA's registers where objdiff-score climbs stalled (DynTex_RecolorTexture aligned 30 -> 4, then exact). `rasim.py` does it.
- **[verified] One `rlwinm; srawi` fold per basic block per peephole-forward pass, the last one**:
  where EA keeps a srawi, EA's block had later signed candidates (the RGB565 decode written
  mask-first, `(u & 0xF800) >> 8`: DynTex_RecolorTexture 93.5 -> 99.05; FO_spLoadFontFromStream +1.8).
- **[verified] The backend's second CSE turns `li rX,0` into `mr rX,<zero reg>` only for frontend
  temps**: a function-level variable the frontend splits gets EA's `mr`, a block-level one keeps
  `li` (Earnings EarningsManager_GetEndOfHoleBonus, with the field store `a[nSlot] = s.aHoleRule[i].nValue`: exact).
- **[verified] Temp creation order**: temps of one expression are coloured in reverse creation
  order; writing one result into an existing local first and re-reading the array reorders them
  (BreakLine_Render's rotation: `fZ = fX*c + v[2]*s; v[0] = fX*-s + v[2]*c; v[2] = fZ;`, exact).
- **[verified, fake-match class] A dead value that survives to register allocation changes
  register choice and the final schedule**: `(s64)x` leaves a dead `srawi` until the post-RA
  peephole (UISEvent fn_80165B90 exact; swept on 10 other near-misses: nothing).
- **[verified] The allocator's levels**: a variable with more than 28 remaining neighbours cannot be
  placed on the first level and jumps to the top (takes r31). One temp more or fewer is the lever.
  hwsBurn HwsBurn_CopySetOptions (`nAlign + *pOffset` makes a temp: pBurn 29 neighbours, r31 not r25);
  hlaudmovie Mov_SendSoundBlock (a use of pBlock in one more branch gave it the 29th: exact).
- **[verified] The frontend numbers its temps above every declared local**, so a local EA orders
  above a frontend temp cannot get there by declaration order; writing the expression at each use
  (the frontend makes the temp) can. Swing SW_vImpact: pLaunchA/B locals ->
  `gPlayers[nPlayer].clubDirection` and `.strokeDirection` at each call, 6 -> 0.
- **[verified] Reassigning a variable elsewhere can bring back a copy the frontend folds to a
  constant**: RPN RPN_RunScript, case 11 reading its random number into b turned `li r30,0` into
  EA's `mr r30,r31`, 98.99 -> 100.
- **[verified] A `void*` copy stops the AST optimizer's copy propagation** (it rewrote pBlock to
  pData): LLMem Mem_AllocFunc 92.0 -> 100 (`void* pBlock = pData`, the header field's own type).
- **[observed] Unsolved pattern: EA keeps a copy our backend's first copy-propagation pass folds**
  (UISScreen fn_8016AD54, fn_8016ABBC, fn_8016B4D4, fn_8016AEEC, fn_8016A2D4): no flag or form found.
  All five are now exact through levers (the OR lever, the call-result
  shift chain, loop-carried copies, the 64-bit OR high word); EA's own form is still not known.

### Other

- **Permuter results need a human.** Most of its "wins" are nonsense (`if (!x && !x) {}`,
  `vPin[(long long)1]`, dummy variables) that happen to nudge the allocator. Use them as hints
  for what to change and look for a plausible spelling that gives the same code; never commit
  the nonsense.
- **[verified] `abs()` on an int** is emitted inline as `srawi t,v,31; xor; subf` (no call).
- **[verified] GC/2.0, 2.5 and 2.6 compile the game units identically; GC/2.0p1 is worse**
  (Golfer 70 -> 67, Ball 63 -> 46, Swing 139 -> 133). Tested on every game unit.
- **[verified] GCC without optimization looks nothing like CodeWarrior:** frame pointer in `r31`
  (`mr r31, r1`), every variable written back to the stack after each statement, epilogue through
  `r11`. A binary can contain code from more than one compiler. See the
  [GCC appendix](#appendix-gcc-295-sn-prodg-not-used-by-tw2004-main-code) at the end of this file.

Working with decomp-toolkit (dtk)
---------------------------------

- A file entry in `splits.txt` must cover one contiguous address range per section. It may be a
  slice of the real original file; widen it as more neighbours are matched.
- The name of a C function must equal the symbol name in `symbols.txt` (`fn_80001234` is a legal C name).
- A unit marked `Matching` is linked from our C. If any part of it is wrong, the final hash check fails.
- `ninja build/<version>/report.json` then read `fuzzy_match_percent` per function to find which
  function is off.
- `objdiff-cli diff -p . -u main/<unit> <symbol> -o - --format json` prints a per-instruction diff.
  **In objdiff the left side is the original (target) and the right side is ours.** Easy to mislabel.
- Without `-o -`, `objdiff-cli diff` opens an interactive screen and hangs a script.
- dtk names SDK and runtime functions it recognizes automatically. Everything else is `fn_ADDRESS`.
- Strings in the binary are a free source of names: SDK build stamps, assert messages with source
  file names and paths.

Borrowing names from another project
------------------------------------

- **[verified]** Games built against the same SDK release contain byte-identical SDK functions. Find a
  decomp project with the same SDK build stamp (`<< Dolphin SDK - OS release build: ... >>`) and match
  its functions against yours to get names for free.
- Use the other project's split `.o` files, not its `main.dol`: they contain relocation records, so
  you can mask exactly the bytes the linker fills in and require everything else to be identical.
- Accept a name only when the match is unique in both directions. Small functions that differ only in
  a struct offset (getter families) are the main false-positive risk.
- Self-check two ways: names the analyzer already assigned must agree, and calls between matched
  functions must point at the expected names. We got 180/180 and 1,906/1,906.
- Static functions often share a name across files (`OnReset`, `AlarmHandler`). Skip or suffix them.

Bringing in another project's SDK source
----------------------------------------

- **[verified]** A unit can only be linked from source once *all* of its data is mapped too: every
  global, static and anonymous literal (`@N`) in each section. Code-only units are the easy first batch.
- **[verified]** Name data by aligning references: for each matched function, the sequence of symbol
  references in our disassembly lines up 1:1 with the sequence in the other project's split object.
  Require the same count, require each label to always map to the same name (we had 0 conflicts in
  635 functions). dtk quotes anonymous names (`"@104"@sda21`), so the regex must accept quotes.
- **[verified] `@N` names collide.** dtk names its own anonymous strings `@N`, and so does the other
  project's object. Never look up an `@N` name in symbols.txt; resolve it through the alignment map,
  per unit. One collision dropped an 8-byte constant and shifted every constant after it.
- **[verified] Pooled constants belong to one unit.** The linker merges identical read-only constants
  across objects; the binary holds one copy. Assign it to the unit that owns it in link order and let
  the other units' references resolve to it. Symptom: dtk reports "overlaps with previous split" or a
  "Cyclic dependency ... resolving link order" (data order contradicts text order).
- **[verified] Weak duplicates from inline functions.** An inline `sqrtf` in a header emits weak
  `_half`/`_three` constants into every object that uses it. The linker keeps the first, so the DOL is
  exact even though objdiff reports those objects' data sections as partially matched. The original
  binary kept four separate copies (one per link group), so do not try to merge them all into one.
- **[verified] Section-by-section DOL diff.** When the hash fails and every function reads 100%,
  compare the rebuilt DOL with the original section by section and print the first differing
  address; a constant-pool shift shows up as hundreds of `sda21` offset changes in the code.
- Per-file compiler settings: the SDK needs the other project's exact flags (`-inline auto` here),
  not the game's. Keep a separate `cflags_sdk`. Version conditionals in the borrowed source are
  satisfied by a small `GameVersions.h` plus `-DVERSION=...` rather than editing the source.

Comparing raw bytes yourself
----------------------------

- **[verified]** In an unlinked object file, a small-data access shows base register `r0` and offset
  0 (`lwz r5, 0(r0)`); the linked binary has `r13` or `r2` and a real offset. Mask this out, or a
  correct function looks one instruction short.
- Branch targets, `@ha`/`@l` pairs and small-data offsets are filled in by the linker. Compare
  instruction shape, not those bits.
- Tiny wrapper functions (`b otherFunction`) are identical after masking and will all "match" each
  other. Ignore them when searching one binary for another's functions.

Tool quirks on Windows
----------------------

- The Microsoft Store build of Python cannot see some files under `AppData\Local\Temp`. Keep scratch
  scripts somewhere plain such as `C:\dev\scratch`.
- Windows application control may block an old compiler executable the first time. Do not work
  around it; retry or skip that version.
- **[verified] Console programs from a windowless parent open Terminal windows.** With Windows
  Terminal as the default console host, every console program (git, a compiler, dtk) started by a
  process that has no console (pythonw, a scheduled task, a GUI app) gets its own Terminal window,
  and the window stays open after the program exits. `CREATE_NO_WINDOW` does not prevent it. The
  only reliable fix is for such a parent to launch nothing at all; do the work from a shell that has
  a console and hand results over through files. The dashboard reads `.git/HEAD` and a JSON file
  written by a post-commit hook for this reason.
- **[verified] Check the real process name before killing.** The Store Python runs as
  `pythonw3.13.exe`, not `pythonw`. `Get-Process pythonw` matches nothing, and a server you believe
  you restarted keeps running the old code while the new one fails to bind the port.
- Git warns about LF/CRLF on every commit. Harmless. `config/**/*.txt` must stay LF (set in `.gitattributes`).
- In shell heredocs a backslash inside Python source can get eaten. Use `chr(92)` or the Edit tool.

Good practice
-------------

- One batch of work, then report, then decide the next step. Do not loop on fixes silently.
- Show the plain-English logic and the C before building anything non-trivial.
- To learn what a function or field means, look at who calls it and what they do with the result.
- Name unknown things honestly: `unkOFFSET` for fields, `fn_ADDRESS` for functions, an `unsorted/`
  folder for files whose real name is unknown. Rename when there is evidence.
- Match the easy neighbours of a hard function first. They define the types the hard one uses.
- Never commit game data. Disc images and extracted assets are ignored by `.gitignore`.
- Write findings down here or in `tw2004-notes.md` the same day.

Appendix: GCC 2.95 (SN ProDG), not used by TW2004 main code
-----------------------------------------------------------

TW2004's main code is built with CodeWarrior, so none of this applies to it. These notes
are for code built with GCC 2.95 at -O0 (SN ProDG), kept for reference.

- **[verified]** Every variable is stored to the stack after each statement and reloaded before use;
  locals sit at increasing offsets in declaration order (first declared = lowest offset after the
  arguments). Swapping two declarations swaps their stack slots.
- **[verified] Stray `nop` before a `for` loop.** A `for` loop that follows early-return `if`s gets a
  `nop` emitted before its init statement. The same logic as `i = 0; while (i < n) { ...; i++; }`, or
  the `for` wrapped in its own `{ }` block, produces no nop. If a function is exactly one instruction
  too long and the extra is a `nop`, this is why.
- **[verified]** Static data with an initializer lands in `.data`; without one it is `.bss`. If the
  target has a `.data` object and ours does not, the original had an initializer.
- **[verified]** `__FILE__` / `__LINE__` passed to a call are reproduced with
  `#line <n> "<original path>"` on the line before the call. The path string then lands in `.rodata`
  and matches the assert string in the binary.
- **[verified]** The assembler (`NgcAs.exe`) leaves local branch displacements as relocations, so a
  raw byte comparison must mask conditional branches (`bc`, opcode 16) as well as `b`/`bl`.
- **[verified] Never round the match percentage.** A one-instruction difference in a 300-instruction
  function reads 99.98%. Treating >= 99.9% as "done" hid wrong struct offsets and off-by-one line
  numbers across 15 functions. The only acceptable number is exactly 100.
- **[verified] `crclr cr1eq` before a call means the callee had no prototype** (GCC's marker for a
  possibly-variadic call). Declare the function.
- **[verified] `x > 0` compiling to `cmpwi; beq` means `x` is unsigned.**
- **[verified] Local array initializers.** `u8 a[33] = {...}` and `u8 a[] = "..."` copy the same bytes
  but differ in two visible ways: an *unsized* array adds an `addi rX, r31, off` (address of the
  array) before the copy, and a *brace* initializer is emitted as unaligned `.byte`s while a string
  literal is 4-aligned in `.rodata`. Match both the copy prologue and the constant's address.
- **[verified] Casts vs masks.** `(u8)c` stored to a u16 gives `clrlwi; sth rX`; `c & 0xFF` gives
  `clrlwi; mr r0,rX; sth r0`. `(x << 8) & ~0xFF` gives `slwi; mr; clrrwi 8`. `while ((c = *p++) != 0)`
  tests the truncated assigned value; a separate `if (c == 0) break;` reloads it.
- **[verified] Dead jumps expose structure.** GCC -O0 emits every `break;` and every end-of-block
  jump, even after a `return`. An unreachable `b` right before the loop-back jump means the loop
  ended with `else break;`; a `b` after a `return` in a `default:` means `return; break;`.
- **[verified] A switch on an unsigned value** uses `cmplwi` in its binary search; on a signed
  one, `cmpwi`. The dispatch order of cases follows the source order of the case bodies.
- **[verified] Function-pointer call through two globals:** `g1->pfn(g2->field)` loads both
  globals first, then the function pointer into a spilled temp (8-aligned stack slot), then the
  argument. A local `pfn` variable adds an extra store/load pair.
- **[verified] `#line` numbering:** `#line N` applies to the *next* line. To make an assert on the
  first statement of a function report line L, put `#line L-2` before the function header
  (header, opening brace/declarations, assert).
- **[verified] Empty sections shift the link.** `NgcAs.exe` writes empty `.data`/`.bss`/`.sdata`/
  `.sbss` sections into every object. `mwldeppc` rounds the output section up when it meets one,
  even with the ALLOC flag cleared: our `.sbss` came out 2 bytes longer and the DOL hash failed while
  every function read 100%. `tools/build/prodg/prodgcc.py` deletes empty sections from the object.
- **[verified] A call result stored straight from `r3`.** `x = f()` normally goes `mr r0, r3; stw r0`.
  When the variable's type differs from the function's declared return type (an `int` result
  into a `u32`, or into a pointer) GCC stores `stw r3` directly. So a direct store means the
  types disagree; `mr r0, r3` means they agree. Fixing one side of a call changes the other file
  (`SFIOCreate` regressed when `TagFileSetSystemData` gained its real `int` return type).
- **[verified] GCC 2.95 reassociates `a - (b - C)` into `(a + C) - b`** (fold-const.c
  `split_tree` / `associate`), even at -O0, for every integer spelling: casts, `+ 0`, `- 0`, a
  comma, `?:`, unary plus, identity `& | ^ >> * /`. Nothing wrapped survives because `fold`
  strips no-op conversions first. If the binary computes `b - C` first and then `a - that`, try
  `a + C - b` in the source: the rounding `x = x + C - (x % C)` in `_TagFileAddTagToMap` gives
  exactly that.
- **[verified] A constant-true `if`.** `if (TRUE) { ...; return 0; } else { return 4; }` compiles
  to the then-block, a dead jump over the else, then the else body - with no compare at all.
  Symptom: an unreachable `return` or assert after a `return`, preceded by a dead `b` to the
  end of the chain. An unsigned `x >= 0` (`TagFileFree`) and an enum value tested without a comparison
  (the last branch of `TagFileProcess`) give the same code, and are likelier sources than `TRUE`.
- **[verified] Unused `static` variables are still emitted at -O0**, in declaration order, into
  `.sbss`/`.sdata` like any other. If a file's `.sbss` is bigger than its referenced globals,
  first check the split: the extra bytes can be the next unit's alignment (`TagFile.c`, before an
  8-aligned `GBA.c`). If they are not, add a dummy static of the missing size. Under `-common on`
  uninitialised non-static globals become COMMON symbols and land after all `.bss`; game code
  builds with `-common off` (see "Where EA's globals live" in Data, constants and symbols).
- **[verified] Comparison operand order.** `a == p->x` loads `p` first, then `a` into `r0`, then
  `p->x` into `r9`, and compares `r0, r9`. `p->x == a` gives `lwz r0, 0(r9)` then `lwz r9, a`.
  For two stack variables the left one is always `r0`. So the register order of a `cmpw`
  recovers which operand was written first.
- **[verified] `(*p)++` vs `*p = *p + 1` vs `*p += 1`.** The post-increment loads `p` three times
  (one dead load into `r0`); the other two load it twice.
- **[verified] Small globals vs a struct.** GCC puts objects of 8 bytes or less in `.sdata`/`.sbss`
  and addresses them with `@sda21`; a struct of four ints goes to `.data` with `lis`/`addi`. If the
  original uses `@sda21` for each field, they were separate variables.
- **[verified] Order of read-only data reveals declaration order.** A function-pointer table that
  precedes the `__FILE__` string in `.rodata` was defined above the functions (with prototypes).
- The `ngccc.exe` driver refuses to run without an installed `sn.ini`; run `cpp.exe`, `cc1.exe`
  and `NgcAs.exe` directly (see `tools/build/prodg/prodgcc.py`). `cc1` takes `-O0 -quiet in.i -o out.s`.
- The five ProDG builds in the compiler pack (3.5 - 3.9.3, all GCC 2.95.x) produce identical
  output for unoptimized code; the version cannot be identified from `-O0` functions.
- **[verified] A near-100 function whose only difference is a branch target can be a real behaviour bug**
  in our C (PsMgr_ScaleHoleLights: two calls outside their block; SitDevFile SitDev_SuppressAction: wrong `&&`/`||`
  grouping). Check branch-only mismatches before calling them register noise.
- Other compiler versions (GC 2.0, 2.0p1, 2.6, 2.7, 1.3.2) gave output identical to 2.5 on 18 near-miss
  functions tried today: not a lever for these.
- **[verified, negative] Dead asserts do nothing on GC/2.5 -O4,p** : every macro form compiles away without a trace except an empty
  two-armed `if {} else {}`, and dead buffers take no stack.
- **UIS = EA Tiburon's IStudio library** (TW2005 paths `Code/Tiburon/IStudio/`): one flag set for
  all four units (`-pragma "pool_data on" -inline auto,deferred -str reuse,readonly`) ties the
  per-file flags exactly; no flag/pragma/compiler moves the kept-copy pattern, which is a copy
  whose destination has a second definition in EA's source.
- **[verified] An enum-typed flags variable keeps consecutive `x |= c` statements separate** (on a plain
  integer the frontend merges them into one `ori`): uiText UIText_Draw matches with no file flag.
