// GoSignature.c: the check at start-up that the disc has the game's signature file.

#include "game.h"
#include "platform.h"

// Opens and closes Signat.sig on the disc. File_Open waits until it finds the file, so a disc without
// it never gets past this.
void Signature_CheckFile(void) {
    char szPath[256];
    int hFile;

    sprintf(szPath, "%sSignat.sig", "");
    hFile = File_Open(szPath);
    if (hFile < 0) {
        // Too many files open: a write to address 0 stops the game.
        *(s32*)0 = 0;
    }
    File_Close(hFile);
}
