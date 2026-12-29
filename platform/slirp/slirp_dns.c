/*
 * Name lookups for the guest. libslirp hands a question to its virtual name
 * server (10.0.2.3) on to the name server in the host's /etc/resolv.conf, but
 * an AAR app does not know the Amiga's. So the question is answered here with
 * getaddrinfo, which asks the Amiga's own TCP/IP stack.
 *
 * Only IPv4 addresses (type A) are looked up. Any other type of an existing
 * name gets an empty answer. getaddrinfo waits, and DOSBox-X with it; results
 * are kept for five minutes, failures for thirty seconds.
 */
#include <netdb.h>
#include <time.h>
#include <ctype.h>
#include "slirp.h"

#define CACHE 32
#define MAX_ADDRS 8

static struct entry {
    char name[256];
    uint32_t addr[MAX_ADDRS];   /* network byte order */
    int n;                      /* -1: no such name, -2: the lookup failed */
    time_t until;
} cache[CACHE];
static unsigned next_entry;

static const struct entry *lookup(const char *name)
{
    const time_t now = time(NULL);
    struct addrinfo hints, *res = NULL, *a;
    struct entry *e;
    unsigned i;
    int rc;

    for (i = 0; i < CACHE; i++) {
        if (cache[i].until > now && strcmp(cache[i].name, name) == 0) {
            return &cache[i];
        }
    }
    e = &cache[next_entry++ % CACHE];
    memset(e, 0, sizeof *e);
    slirp_pstrcpy(e->name, sizeof e->name, name);
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    rc = getaddrinfo(name, NULL, &hints, &res);
    if (rc == 0) {
        for (a = res; a && e->n < MAX_ADDRS; a = a->ai_next) {
            if (a->ai_family == AF_INET) {
                e->addr[e->n++] = ((struct sockaddr_in *)a->ai_addr)->sin_addr.s_addr;
            }
        }
        freeaddrinfo(res);
    } else {
        e->n = rc == EAI_NONAME ? -1 : -2;
    }
    e->until = now + (e->n >= 0 ? 300 : 30);
    return e;
}

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

/* The answer to the question q (n bytes) in out (room for 512); its length, 0 for none. */
static int answer(const uint8_t *q, int n, uint8_t *out)
{
    char name[256];
    int at = 12, len = 0, end, i;
    const struct entry *e;
    unsigned type, cls, rcode = 0, count = 0;

    if (n < 12 || n > 400 || (q[2] & 0x80)) {
        return 0;                               /* not a question */
    }
    memcpy(out, q, (size_t)n);
    out[2] = 0x80 | (q[2] & 0x79);              /* answer; opcode and "recursion desired" as asked */
    out[3] = 0x80;                              /* recursion available */
    put16(out + 6, 0);
    put16(out + 8, 0);
    put16(out + 10, 0);
    if ((q[2] & 0x78) || q[4] || q[5] != 1) {   /* a plain query with one question only */
        out[3] |= 4;                            /* not implemented */
        put16(out + 4, 0);
        return 12;
    }
    while (at < n && q[at]) {
        const int l = q[at];
        if (l > 63 || at + 1 + l >= n || len + l + 1 >= (int)sizeof name) {
            return 0;
        }
        if (len) {
            name[len++] = '.';
        }
        for (i = 0; i < l; i++) {
            const uint8_t c = q[at + 1 + i];
            if (c <= ' ' || c == '.' || c >= 127) {
                return 0;
            }
            name[len++] = (char)tolower(c);
        }
        at += 1 + l;
    }
    name[len] = 0;
    end = at + 5;
    if (end > n) {
        return 0;
    }
    type = (unsigned)q[at + 1] << 8 | q[at + 2];
    cls = (unsigned)q[at + 3] << 8 | q[at + 4];
    if (len && cls == 1 && (type == 1 || type == 28 || type == 255)) {
        e = lookup(name);
        if (e->n < 0) {
            rcode = e->n == -1 ? 3 : 2;         /* no such name; server failure */
        } else if (type != 28) {
            for (i = 0; i < e->n; i++) {
                uint8_t *r = out + end + 16 * i;
                put16(r, 0xc00c);               /* the name in the question */
                put16(r + 2, 1);
                put16(r + 4, 1);
                put16(r + 6, 0);
                put16(r + 8, 300);
                put16(r + 10, 4);
                memcpy(r + 12, &e->addr[i], 4);
            }
            count = (unsigned)e->n;
        }
    }
    out[3] |= (uint8_t)rcode;
    put16(out + 6, count);
    return end + 16 * (int)count;
}

void aarpc_slirp_dns(struct Slirp *slirp, struct mbuf *m, int iphlen)
{
    const struct ip *ip = mtod(m, struct ip *);
    const struct udphdr *uh = (const struct udphdr *)((const char *)ip + iphlen);
    const int skip = iphlen + (int)sizeof(struct udphdr);
    struct sockaddr_in from, to;
    uint8_t out[512 + 64];
    struct mbuf *r;
    int n;

    n = answer((const uint8_t *)uh + sizeof(struct udphdr), m->m_len - skip, out);
    if (n <= 0 || !(r = m_get(slirp))) {
        return;
    }
    r->m_data += IF_MAXLINKHDR + sizeof(struct udpiphdr);
    memcpy(r->m_data, out, (size_t)n);
    r->m_len = n;
    memset(&from, 0, sizeof from);
    memset(&to, 0, sizeof to);
    from.sin_addr = slirp->vnameserver_addr;
    from.sin_port = uh->uh_dport;
    to.sin_addr = ip->ip_src;
    to.sin_port = uh->uh_sport;
    udp_output(NULL, r, &from, &to, IPTOS_LOWDELAY);
}
