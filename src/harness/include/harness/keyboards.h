#ifndef HARNESS_KEYBOARDS_H
#define HARNESS_KEYBOARDS_H

/* dethrace-wide: several keyboards, each for its own player. The system usually makes one of all keyboards. Windows also tells which one a key is on
   ("raw input"); the other systems do not, or only with a special permission. Then there is one keyboard, and two players can share it.

   A keyboard is in the list of devices from its first key press on: much that says it is a keyboard is a mouse or a headset with a button. */

/* From now on every keyboard is a device of its own. 0 = not possible here, everything stays as it is. */
int Keyboards_Separate(void);

/* For the platform layer: a key (as in dethrace_scancodes.h) of the keyboard pHandle (not NULL) */
void Keyboards_Key(void* pHandle, int pScan_code, int pDown);
/* The window is not in front any more, and nobody tells when a key goes up */
void Keyboards_AllUp(void);
void Keyboards_Unplugged(void* pHandle);

/* Windows: pWindow is the HWND. Asks for raw input in addition to the normal messages. 0 = no */
int RawKeyboards_Begin(void* pWindow);
/* pMessage is a MSG */
void RawKeyboards_Message(const void* pMessage);

#endif
