// longdrive.h: what the two long-drive modes share: the contest (game mode 22, GameMode22.c) and the
// split-screen race (game mode 26, GameMode26.c). Both score a drive the same way.

#ifndef GAME_MODES_LONGDRIVE_H
#define GAME_MODES_LONGDRIVE_H

#include "game_types.h"
#include "platform.h"

#define LONGDRIVE_WINNER_FRAMES         120 // how long the winner is shown before the hole ends
#define LONGDRIVE_LENGTH_CHECK_FRAMES   15  // frames between two looks at how far the ball has gone

// Where a drive ended, which decides its points. LONGDRIVE_FAIRWAY and LONGDRIVE_BONUS are the
// fair drives.
typedef enum LongDriveKind {
    LONGDRIVE_FAIRWAY = 0,      // the fairway, the green or the cup: its length
    LONGDRIVE_BONUS = 1,        // the bonus fairway (SURFACE_FAIRWAY_BONUS): its length and 20% more
    LONGDRIVE_ROUGH = 2,        // the rough, or still on the tee: nothing
    LONGDRIVE_SAND = 3,         // -50
    LONGDRIVE_WATER = 4,        // SURFACE_WATER_2 or SURFACE_WATER_OOB: -100
    LONGDRIVE_PENALTY = 5       // anywhere else that costs a penalty stroke: -100
} LongDriveKind;

// The lies (Lie_t) a drive is scored by, in groups.
typedef enum LongDriveLieGroup {
    LONGDRIVE_LIE_TEE = 0,
    LONGDRIVE_LIE_FAIRWAY = 1,  // also the fringe and every lie not in another group
    LONGDRIVE_LIE_ROUGH = 2,    // also ice, snow and LIE_MISC_e
    LONGDRIVE_LIE_SAND = 3,
    LONGDRIVE_LIE_GREEN = 4,
    LONGDRIVE_LIE_CUP = 5
} LongDriveLieGroup;

// A drive collects the commentary lines that fit it in aLines, and one of them is picked at random.
#define LONGDRIVE_MAX_LINES 20
#define LONGDRIVE_ADD_LINE(aLines, nNumLines, nLine)    \
    if (nNumLines < LONGDRIVE_MAX_LINES) {              \
        aLines[nNumLines] = (nLine);                    \
        nNumLines++;                                    \
    }

#endif
