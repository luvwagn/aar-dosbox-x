/*
 * Host serial ports: none on AAR.
 *
 * DOSBox-X's direct serial pass-through (C_DIRECTSERIAL) is off, but the
 * OPL2/OPL3 "board" devices call the SERIAL_* functions anyway. These
 * versions report that no port can be opened, so those devices stay off.
 * (A Windows host runner build gets DOSBox-X's own Win32 versions instead.)
 */
#ifndef _WIN32
#include "libserial.h"

bool SERIAL_open(const char *, COMPORT *port) { if (port) *port = nullptr; return false; }
void SERIAL_close(COMPORT) {}
void SERIAL_getErrorString(char *buffer, size_t length)
{
    if (buffer && length) {
        strncpy(buffer, "no host serial ports on AAR", length - 1);
        buffer[length - 1] = 0;
    }
}
bool SERIAL_setCommParameters(COMPORT, int, char, int, int) { return false; }
void SERIAL_setDTR(COMPORT, bool) {}
void SERIAL_setRTS(COMPORT, bool) {}
void SERIAL_setBREAK(COMPORT, bool) {}
int SERIAL_getmodemstatus(COMPORT) { return 0; }
bool SERIAL_setmodemcontrol(COMPORT, int) { return false; }
bool SERIAL_sendchar(COMPORT, char) { return false; }
int SERIAL_getextchar(COMPORT) { return 0; }

#endif /* !_WIN32 */
