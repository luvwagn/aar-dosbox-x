/*
 * <sys/un.h> for AAR (Amiga builds only). AAR sockets have no local (AF_UNIX)
 * family; this lets DOSBox-X's local-pipe code compile, and its socket()
 * call then fails at run time as on a system without the family.
 */
#ifndef DOSBOX_X_AAR_SYS_UN_H
#define DOSBOX_X_AAR_SYS_UN_H

#include <sys/socket.h>

#ifndef AF_UNIX
#define AF_UNIX 1
#endif
#ifndef AF_LOCAL
#define AF_LOCAL AF_UNIX
#endif
#ifndef PF_UNIX
#define PF_UNIX AF_UNIX
#endif

struct sockaddr_un {
    sa_family_t sun_family;
    char sun_path[108];
};

#endif
