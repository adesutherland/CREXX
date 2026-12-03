/* cREXX License (MIT). Private opt-in immutable liveness catalogue layout.
 * Column identities project generate-rxas-catalog.c's owning native rows.
 * This is a storage schema, not an opcode admission or effect-policy table.
 * Integers are little-endian; scalar/vector values are signed i64.
 */
#ifndef CREXX_RXAS_CATALOG_LIVENESS_H
#define CREXX_RXAS_CATALOG_LIVENESS_H
#include <stdint.h>
#define LL_RXAS_TYPED_MAGIC "LCTYP001"
#define LL_RXAS_TYPED_VERSION 1u
#define LL_RXAS_TYPED_HEADER 128u
#define LL_RXAS_TYPED_FIELDS 43u
#define LL_RXAS_TYPED_DIRECTORY 128u
#define LL_RXAS_TYPED_DIRECTORY_STRIDE 16u
#define LL_RXAS_TYPED_ROWS 816u
#define LL_RXAS_TYPED_STRIDE 344u
#define LL_RXAS_TYPED_LIMIT (64u * 1024u * 1024u)
enum { LL_RXAS_TYPED_SCALAR=1, LL_RXAS_TYPED_VECTOR=2,
       LL_RXAS_TYPED_BITS=3, LL_RXAS_TYPED_TEXT=4 };
/* X(column, kind, byte offset in one opcode row). Span cells hold u32 byte
 * offset/count: vectors reference the descriptor's i64 pool; text and bits
 * reference the unchanged LL_RXAS_ROWS bytes. '-' vectors have count zero.
 */
#define LL_RXAS_LIVENESS_FIELDS(X) \
 X(1,TEXT,0) X(4,SCALAR,8) X(7,SCALAR,16) X(9,BITS,24) \
 X(10,BITS,32) X(14,VECTOR,40) X(15,SCALAR,48) X(16,SCALAR,56) \
 X(20,BITS,64) X(21,SCALAR,72) X(25,SCALAR,80) X(26,SCALAR,88) \
 X(31,VECTOR,96) X(41,SCALAR,104) X(42,BITS,112) X(48,SCALAR,120) \
 X(50,TEXT,128) X(53,TEXT,136) X(54,SCALAR,144) X(56,SCALAR,152) \
 X(57,SCALAR,160) X(58,SCALAR,168) X(60,VECTOR,176) X(61,VECTOR,184) \
 X(62,VECTOR,192) X(63,VECTOR,200) X(64,TEXT,208) X(68,SCALAR,216) \
 X(69,SCALAR,224) X(73,VECTOR,232) X(74,VECTOR,240) X(75,SCALAR,248) \
 X(76,VECTOR,256) X(81,SCALAR,264) X(83,SCALAR,272) X(88,SCALAR,280) \
 X(89,SCALAR,288) X(101,SCALAR,296) X(102,VECTOR,304) X(125,TEXT,312) \
 X(134,SCALAR,320) X(138,SCALAR,328) X(139,SCALAR,336)
#endif
