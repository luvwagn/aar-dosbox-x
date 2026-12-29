/*
 * <endian.h> for AAR (Amiga builds only): the glibc/BSD byte-order helpers
 * DOSBox-X expects. AAR CPUs are little-endian ARM.
 */
#ifndef DOSBOX_X_AAR_ENDIAN_H
#define DOSBOX_X_AAR_ENDIAN_H

#include <stdint.h>

#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#endif
#ifndef BIG_ENDIAN
#define BIG_ENDIAN 4321
#endif
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "AAR targets are little-endian"
#endif

#define htole16(x) ((uint16_t)(x))
#define le16toh(x) ((uint16_t)(x))
#define htobe16(x) __builtin_bswap16(x)
#define be16toh(x) __builtin_bswap16(x)
#define htole32(x) ((uint32_t)(x))
#define le32toh(x) ((uint32_t)(x))
#define htobe32(x) __builtin_bswap32(x)
#define be32toh(x) __builtin_bswap32(x)
#define htole64(x) ((uint64_t)(x))
#define le64toh(x) ((uint64_t)(x))
#define htobe64(x) __builtin_bswap64(x)
#define be64toh(x) __builtin_bswap64(x)

#endif
