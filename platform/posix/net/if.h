/* <net/if.h> for AAR (Amiga builds only): interfaces have no names there. */
#ifndef AARPC_NET_IF_H
#define AARPC_NET_IF_H
#define IF_NAMESIZE 16
static inline unsigned if_nametoindex(const char *name) { (void)name; return 0; }
#endif
