/*
 * Included before every file of libslirp (-include): what AAR's socket headers
 * lack. An option AAR does not know fails in setsockopt, which libslirp ignores.
 */
#ifndef AARPC_SLIRP_H
#define AARPC_SLIRP_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>

#ifndef SO_OOBINLINE
#define SO_OOBINLINE 10
#endif
#ifndef IP_TTL
#define IP_TTL 2
#endif
#ifndef MSG_OOB
#define MSG_OOB 0               /* urgent data goes with the rest */
#endif
#ifndef IPV6_UNICAST_HOPS
#define IPV6_UNICAST_HOPS 16
#endif
#ifndef IN_CLASSA_NET
#define IN_CLASSA_NET 0xff000000u
#endif
#ifndef SOCK_RAW
#define SOCK_RAW 3
#endif

#ifndef IPPROTO_ICMPV6
#define IPPROTO_ICMPV6 58
#endif
#ifndef IN6_IS_ADDR_MULTICAST
#define IN6_IS_ADDR_MULTICAST(a) (((const uint8_t *)(a))[0] == 0xff)
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

struct Slirp;
struct mbuf;

/* A name question to the virtual name server (udp.c): answered by the host's
 * own resolver (slirp_dns.c), without knowing the address of a name server. */
void aarpc_slirp_dns(struct Slirp *slirp, struct mbuf *m, int iphlen);

#endif
