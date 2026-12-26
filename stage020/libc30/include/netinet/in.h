/* netinet/in.h --- バイト順の変換 (POSIX。第 29 世代)
 *
 * Linux の sumversion が使う htonl・ntohl だけを置く。stone の機械
 * (RV32) は小さい順なので，32 ビットと 16 ビットの値の上下を入れ替える。
 * 通信の型 (sockaddr_in など) は置かない。stone に網は無い。
 */
#ifndef _NETINET_IN_H
#define _NETINET_IN_H

#include <inttypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define htonl(x) ((uint32_t)((((uint32_t)(x) & 0xff) << 24) | \
                             (((uint32_t)(x) & 0xff00) << 8) | \
                             (((uint32_t)(x) >> 8) & 0xff00) | \
                             ((uint32_t)(x) >> 24)))
#define ntohl(x) htonl(x)
#define htons(x) ((uint16_t)((((uint16_t)(x) & 0xff) << 8) | \
                             ((uint16_t)(x) >> 8)))
#define ntohs(x) htons(x)

#ifdef __cplusplus
}
#endif

#endif
