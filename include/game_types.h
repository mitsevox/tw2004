#ifndef GAME_TYPES_H
#define GAME_TYPES_H

// Basic types for the game-side units, which do not see the SDK headers. s32 and u32 are `long`, which
// the compiler treats as a different type from int. uptr is an unsigned integer as wide as a pointer,
// for address arithmetic (alignment, offsets stored in pointer fields).
typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned long      u32;
typedef signed char        s8;
typedef short              s16;
typedef long               s32;
typedef unsigned long long u64;
typedef long long          s64;
typedef u32                uptr;
typedef float              f32;
typedef double             f64;

#define NUM_PLAYER_SLOTS 5      // the four players and the phantom
#define PHANTOM_SLOT     4      // the phantom's: a copy of one of them (AICore_CreatePhantom)
#define NUM_COURSE_DATA  21     // the courses: rows of the 'CRI ' table (gCourseInfo), course numbers 0..20

#ifndef NULL
#define NULL 0
#endif

#endif
