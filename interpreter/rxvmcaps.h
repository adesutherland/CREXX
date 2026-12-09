/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Compile-time and runtime VM capability profile inquiry (`rxlean` vs `rxvm`).
 * Announces active and excluded `RXBIN 007` capability bands so portable REXX
 * programs (`GETENV("__CREXX_VM_*")`), CLI users (`-v`), and C embedders can
 * inspect capabilities and degrade gracefully without blocking module load.
 */
#ifndef CREXX_RXVMCAPS_H
#define CREXX_RXVMCAPS_H

#include "rxbin.h"
#include <stdint.h>

#if defined(CREXX_VM_COMPACT) && defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_PROFILE_NAME "rxlean"
#else
#define RXVM_PROFILE_NAME "rxvm"
#endif

#ifdef CREXX_VM_NO_DECIMAL
#define RXVM_STATIC_DECIMAL_NAME "none"
#elif defined(CREXX_DECIMAL_BACKEND_NAME)
#define RXVM_STATIC_DECIMAL_NAME CREXX_DECIMAL_BACKEND_NAME
#else
#define RXVM_STATIC_DECIMAL_NAME "mc_dec64"
#endif

#ifndef CREXX_VM_NO_DECIMAL
#define RXVM_CAP_TOK_DEC_ON  " DECIMAL"
#define RXVM_CAP_TOK_DEC_OFF ""
#else
#define RXVM_CAP_TOK_DEC_ON  ""
#define RXVM_CAP_TOK_DEC_OFF " DECIMAL"
#endif

#ifndef CREXX_VM_NO_FS_IO
#define RXVM_CAP_TOK_FS_ON   " FS_IO"
#define RXVM_CAP_TOK_FS_OFF  ""
#else
#define RXVM_CAP_TOK_FS_ON   ""
#define RXVM_CAP_TOK_FS_OFF  " FS_IO"
#endif

#ifndef CREXX_VM_NO_SOCKETS
#define RXVM_CAP_TOK_NET_ON  " NET_TLS"
#define RXVM_CAP_TOK_NET_OFF ""
#else
#define RXVM_CAP_TOK_NET_ON  ""
#define RXVM_CAP_TOK_NET_OFF " NET_TLS"
#endif

#ifndef CREXX_VM_SINGLE_THREADED
#define RXVM_CAP_TOK_CON_ON  " CONCURRENCY"
#define RXVM_CAP_TOK_CON_OFF ""
#else
#define RXVM_CAP_TOK_CON_ON  ""
#define RXVM_CAP_TOK_CON_OFF " CONCURRENCY"
#endif

#ifndef CREXX_VM_NO_REFLECTION
#define RXVM_CAP_TOK_REF_ON  " REFLECTION"
#define RXVM_CAP_TOK_REF_OFF ""
#else
#define RXVM_CAP_TOK_REF_ON  ""
#define RXVM_CAP_TOK_REF_OFF " REFLECTION"
#endif

#ifndef CREXX_VM_NO_CLOCK
#define RXVM_CAP_TOK_CLK_ON  " CLOCK"
#define RXVM_CAP_TOK_CLK_OFF ""
#else
#define RXVM_CAP_TOK_CLK_ON  ""
#define RXVM_CAP_TOK_CLK_OFF " CLOCK"
#endif

#define RXVM_ACTIVE_CAPS_STRING \
    "CORE" \
    RXVM_CAP_TOK_DEC_ON \
    RXVM_CAP_TOK_FS_ON \
    RXVM_CAP_TOK_NET_ON \
    RXVM_CAP_TOK_CON_ON \
    RXVM_CAP_TOK_REF_ON \
    RXVM_CAP_TOK_CLK_ON

#define RXVM_EXCLUDED_CAPS_RAW \
    "" \
    RXVM_CAP_TOK_DEC_OFF \
    RXVM_CAP_TOK_FS_OFF \
    RXVM_CAP_TOK_NET_OFF \
    RXVM_CAP_TOK_CON_OFF \
    RXVM_CAP_TOK_REF_OFF \
    RXVM_CAP_TOK_CLK_OFF

static inline const char *rxvm_excluded_caps_string(void) {
    const char *raw = RXVM_EXCLUDED_CAPS_RAW;
    return (raw[0] == ' ') ? (raw + 1) : raw;
}

static inline uint32_t rxvm_supported_feature_caps(void) {
    uint32_t caps = 0u;
#ifndef CREXX_VM_NO_DECIMAL
    caps |= RXBIN007_FEATURE_CAP_DECIMAL;
#endif
#ifndef CREXX_VM_NO_FS_IO
    caps |= RXBIN007_FEATURE_CAP_FS_IO;
#endif
#ifndef CREXX_VM_NO_SOCKETS
    caps |= RXBIN007_FEATURE_CAP_NET_TLS;
#endif
#ifndef CREXX_VM_SINGLE_THREADED
    caps |= RXBIN007_FEATURE_CAP_CONCURRENCY;
#endif
#ifndef CREXX_VM_NO_REFLECTION
    caps |= RXBIN007_FEATURE_CAP_REFLECTION;
#endif
    return caps;
}

#endif /* CREXX_RXVMCAPS_H */
