#ifndef FRONTEND_UISVEC_H
#define FRONTEND_UISVEC_H

// The UI Studio's four-float color values, and the add and multiply values that screen controls are
// drawn with.

#include "game_types.h"

// Four floats, copied as one (UIStudio.c).
typedef struct UISColorVector_t {
    f32 r;                          // 0x00
    f32 g;                          // 0x04
    f32 b;                          // 0x08
    f32 a;                          // 0x0C
} UISColorVectorT;

// The values screen controls are drawn with (UISUtils.c): each control adds its
// UISControlInfoT.Transform.AdditiveFactor to the first and multiplies its MultiplerFactor into the
// second for its children.
extern UISColorVectorT _AdditiveColorFactor;
extern UISColorVectorT _MultiplerColorFactor;

UISColorVectorT* UISGetColorAdditive(void);
UISColorVectorT* UISGetColorMultipler(void);

#endif
