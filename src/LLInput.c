// LLInput.c: the game's own buttons (next club, aim left, replay...) and the pad button each one is:
// the map between them, whether any pad has a button down, and stopping every pad's rumble.

#include "engine.h"
#include "pad.h"

s8 gInputControlSet;    // the row of gInputButtonMap in use

// The pads' button mask for each of the game's buttons (InputButton), a row per control set (there is
// only one).
u32 gInputButtonMap[][INPUT_NUM_BUTTONS] = {
    {
        0xFFFF, PAD_BUTTON_Y, PAD_BUTTON_Y, PAD_BUTTON_A, PAD_BUTTON_X, PAD_BUTTON_A, PAD_BUTTON_Y,
        PAD_BUTTON_A, PAD_BUTTON_X, PAD_TRIGGER_R, PAD_TRIGGER_L, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT,
        PAD_BUTTON_UP, PAD_BUTTON_DOWN, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT, PAD_BUTTON_UP,
        PAD_BUTTON_DOWN, PAD_TRIGGER_L, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT, PAD_BUTTON_A,
        PAD_BUTTON_Y, PAD_BUTTON_B, PAD_BUTTON_X, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT, PAD_BUTTON_UP,
        PAD_BUTTON_DOWN, PAD_BUTTON_B, PAD_TRIGGER_Z, PAD_TRIGGER_Z, 0, PAD_BUTTON_Y, PAD_BUTTON_A,
        PAD_TRIGGER_L, PAD_BUTTON_X, PAD_BUTTON_A, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT, PAD_BUTTON_UP,
        PAD_BUTTON_DOWN, 0, PAD_TRIGGER_L, PAD_BUTTON_X, PAD_TRIGGER_L, PAD_BUTTON_A, PAD_TRIGGER_R,
        PAD_BUTTON_Y, PAD_BUTTON_X, PAD_TRIGGER_L, PAD_TRIGGER_R, PAD_BUTTON_B, 0, 0, 0, 0
    },
};

// Chooses the row of gInputButtonMap that Input_uiMap reads.
void Input_vSelectControlSet(s8 set) {
    gInputControlSet = set;
}

// The pads' button mask for one of the game's buttons, to test against Input_ReadControlPad: pressed
// this frame, or held.
u32 Input_uiMap(u32 Button, u8 held) {
    if (held) {
        return gInputButtonMap[gInputControlSet][Button] << 16;
    }
    return gInputButtonMap[gInputControlSet][Button];
}

// Whether any pad has one of these buttons held or pressed (0: any button at all).
u8 Input_AnyPadPressed(u32 whichbutton) {
    u8 return_value = 0;
    int i = 0;

    do {
        if ((whichbutton == 0 && Input_ReadControlPad(i) != 0) || (whichbutton & Input_ReadControlPad(i))) {
            return_value = 1;
        }
        i++;
    } while (i < INPUT_NUM_PADS);
    return return_value;
}

void Input_vStopAllVibration(void) {
    int i;

    for (i = 0; i < INPUT_NUM_PADS; i++) {
        Input_vStopVibration(i);
    }
}
