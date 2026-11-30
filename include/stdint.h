#ifndef GEYSEROS_STDINT_H
#define GEYSEROS_STDINT_H

typedef signed char        int8_t;
typedef short              int16_t;
typedef int                int32_t;
typedef long long          int64_t;

typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef unsigned long long uint64_t;

typedef int32_t            intptr_t;
typedef uint32_t           uintptr_t;
typedef int64_t            intmax_t;
typedef uint64_t           uintmax_t;

#define INT8_MIN   (-128)
#define INT16_MIN  (-32768)
#define INT32_MIN  (-2147483647 - 1)

#define INT8_MAX   127
#define INT16_MAX  32767
#define INT32_MAX  2147483647

#define UINT8_MAX  0xFFU
#define UINT16_MAX 0xFFFFU
#define UINT32_MAX 0xFFFFFFFFU
#define UINTPTR_MAX 0xFFFFFFFFU

#endif /* GEYSEROS_STDINT_H */
