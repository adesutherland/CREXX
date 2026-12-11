/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Thin JNI bridge between org.crexx.mobile.MobileVmBridge and the shared
 * mobile host (crexx_mobile_host.h). All VM execution happens on the host's
 * own VM thread; these entry points are called from the Android UI thread and
 * only use the host's thread-safe input/snapshot/lifecycle API. Nothing here
 * calls back into Java, so the VM thread never needs a JNIEnv: the UI polls
 * generation() each frame and snapshots when it changes.
 *
 * Snapshot layout (caller-supplied IntArray, 4 ints per cell, row-major):
 *   [codepoint, fg 0xRRGGBBAA, bg 0xRRGGBBAA, attrs]
 * Info IntArray (INFO_* indices, see MobileVmBridge.kt):
 *   cols, rows, cursorCol, cursorRow, cursorVisible, altScreen,
 *   scrollbackLines, viewOffset, defaultFg, defaultBg, bellCount, mouseModes,
 *   generationLo, generationHi
 */
#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "crexx_mobile_host.h"
#include "rxvmsock.h"

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    rxvm_tls_android_set_jvm(vm);
    return JNI_VERSION_1_6;
}

#define LOG_TAG "crexx-mobile"
#define INFO_LENGTH 14

/* Per-host JNI state: the host plus a reusable cell buffer and the title from
 * the most recent snapshot (read by nativeTitle without retaking the host). */
typedef struct BridgeHandle {
    CrexxMobileHost *host;
    CrexxAnsiCell *cells;
    size_t capacity;
    pthread_mutex_t lock;
    char title[sizeof(((CrexxAnsiInfo *)0)->title)];
} BridgeHandle;

static BridgeHandle *handle_of(jlong h) { return (BridgeHandle *)(intptr_t)h; }

/* Convert a Java string to standard UTF-8 (JNI's GetStringUTFChars yields
 * Modified UTF-8, which encodes supplementary characters such as emoji as
 * surrogate pairs). The result is malloc'd; NULL on failure. */
static char *utf8_from_jstring(JNIEnv *env, jstring s) {
    jsize n, i;
    const jchar *u;
    char *out, *p;
    if (!s) return NULL;
    n = (*env)->GetStringLength(env, s);
    u = (*env)->GetStringChars(env, s, NULL);
    if (!u) return NULL;
    out = (char *)malloc((size_t)n * 3u + 1u);
    if (!out) {
        (*env)->ReleaseStringChars(env, s, u);
        return NULL;
    }
    p = out;
    for (i = 0; i < n; ++i) {
        uint32_t cp = u[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < n && u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF) {
            cp = 0x10000u + ((cp - 0xD800u) << 10) + (uint32_t)(u[i + 1] - 0xDC00u);
            ++i;
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFDu; /* lone surrogate */
        }
        if (cp < 0x80) {
            *p++ = (char)cp;
        } else if (cp < 0x800) {
            *p++ = (char)(0xC0 | (cp >> 6));
            *p++ = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            *p++ = (char)(0xE0 | (cp >> 12));
            *p++ = (char)(0x80 | ((cp >> 6) & 0x3F));
            *p++ = (char)(0x80 | (cp & 0x3F));
        } else {
            *p++ = (char)(0xF0 | (cp >> 18));
            *p++ = (char)(0x80 | ((cp >> 12) & 0x3F));
            *p++ = (char)(0x80 | ((cp >> 6) & 0x3F));
            *p++ = (char)(0x80 | (cp & 0x3F));
        }
    }
    *p = '\0';
    (*env)->ReleaseStringChars(env, s, u);
    return out;
}

/* Decode standard UTF-8 (possibly invalid) into a Java string. */
static jstring jstring_from_utf8(JNIEnv *env, const char *s, size_t len) {
    jchar *buf = (jchar *)malloc((len + 1u) * sizeof(jchar) * 2u);
    size_t i = 0, n = 0;
    jstring result;
    if (!buf) return (*env)->NewStringUTF(env, "");
    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = 0xFFFDu;
        size_t extra = 0, k;
        if (c < 0x80) { cp = c; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1Fu; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0Fu; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07u; extra = 3; }
        ++i;
        for (k = 0; k < extra; ++k) {
            if (i >= len || ((unsigned char)s[i] & 0xC0) != 0x80) { cp = 0xFFFDu; break; }
            cp = (cp << 6) | ((unsigned char)s[i] & 0x3Fu);
            ++i;
        }
        if (cp > 0x10FFFFu) cp = 0xFFFDu;
        if (cp >= 0x10000u) {
            cp -= 0x10000u;
            buf[n++] = (jchar)(0xD800u + (cp >> 10));
            buf[n++] = (jchar)(0xDC00u + (cp & 0x3FFu));
        } else {
            buf[n++] = (jchar)cp;
        }
    }
    result = (*env)->NewString(env, buf, (jsize)n);
    free(buf);
    return result;
}

#define JNI_FN(name) Java_org_crexx_mobile_MobileVmBridge_##name

JNIEXPORT jlong JNICALL JNI_FN(nativeCreate)(JNIEnv *env, jclass cls, jint cols, jint rows) {
    BridgeHandle *b = (BridgeHandle *)calloc(1, sizeof(BridgeHandle));
    if (!b) return 0;
    b->host = crexx_mobile_host_create(cols, rows);
    if (!b->host) {
        free(b);
        return 0;
    }
    pthread_mutex_init(&b->lock, NULL);
    return (jlong)(intptr_t)b;
}

JNIEXPORT jint JNICALL JNI_FN(nativeDestroy)(JNIEnv *env, jclass cls, jlong h, jint timeoutMs) {
    BridgeHandle *b = handle_of(h);
    int rc;
    if (!b) return 0;
    rc = crexx_mobile_host_destroy(b->host, timeoutMs);
    if (rc != 0) {
        /* The host deliberately leaks itself under a live VM thread; leak our
         * small wrapper too rather than racing a late snapshot. */
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG, "VM thread did not stop in %d ms; host leaked", timeoutMs);
        return rc;
    }
    pthread_mutex_destroy(&b->lock);
    free(b->cells);
    free(b);
    return 0;
}

JNIEXPORT jint JNICALL JNI_FN(nativeAddDemo)(JNIEnv *env, jclass cls, jlong h) {
    return crexx_mobile_host_add_demo(handle_of(h)->host);
}

JNIEXPORT jint JNICALL JNI_FN(nativeAddModule)(JNIEnv *env, jclass cls, jlong h, jbyteArray bytes) {
    jsize n;
    jbyte *data;
    int rc;
    if (!bytes) return -1;
    n = (*env)->GetArrayLength(env, bytes);
    data = (*env)->GetByteArrayElements(env, bytes, NULL);
    if (!data) return -1;
    rc = crexx_mobile_host_add_module(handle_of(h)->host, data, (size_t)n);
    (*env)->ReleaseByteArrayElements(env, bytes, data, JNI_ABORT);
    return rc;
}

JNIEXPORT jint JNICALL JNI_FN(nativeStart)(JNIEnv *env, jclass cls, jlong h, jobjectArray args) {
    jsize argc = args ? (*env)->GetArrayLength(env, args) : 0, i;
    char **argv = NULL;
    int rc;
    if (argc > 0) {
        argv = (char **)calloc((size_t)argc, sizeof(char *));
        if (!argv) return -1;
        for (i = 0; i < argc; ++i) {
            jstring s = (jstring)(*env)->GetObjectArrayElement(env, args, i);
            argv[i] = utf8_from_jstring(env, s);
            if (!argv[i]) argv[i] = strdup("");
            (*env)->DeleteLocalRef(env, s);
        }
    }
    /* The host copies argv before returning. */
    rc = crexx_mobile_host_start(handle_of(h)->host, (int)argc, (const char *const *)argv);
    for (i = 0; i < argc; ++i) free(argv[i]);
    free(argv);
    return rc;
}

JNIEXPORT jint JNICALL JNI_FN(nativeState)(JNIEnv *env, jclass cls, jlong h) {
    return crexx_mobile_host_state(handle_of(h)->host);
}

JNIEXPORT jint JNICALL JNI_FN(nativeExitCode)(JNIEnv *env, jclass cls, jlong h) {
    return crexx_mobile_host_exit_code(handle_of(h)->host);
}

JNIEXPORT jstring JNICALL JNI_FN(nativeError)(JNIEnv *env, jclass cls, jlong h) {
    char text[1024];
    size_t n = crexx_mobile_host_error(handle_of(h)->host, text, sizeof(text));
    if (n >= sizeof(text)) n = sizeof(text) - 1;
    return jstring_from_utf8(env, text, n);
}

JNIEXPORT jint JNICALL JNI_FN(nativeReset)(JNIEnv *env, jclass cls, jlong h) {
    return crexx_mobile_host_reset(handle_of(h)->host);
}

JNIEXPORT void JNICALL JNI_FN(nativeSendKey)(JNIEnv *env, jclass cls, jlong h, jstring name, jint mods) {
    char *s = utf8_from_jstring(env, name);
    if (!s) return;
    crexx_mobile_host_send_key(handle_of(h)->host, s, mods);
    free(s);
}

JNIEXPORT void JNICALL JNI_FN(nativeSendText)(JNIEnv *env, jclass cls, jlong h, jstring text) {
    char *s = utf8_from_jstring(env, text);
    if (!s) return;
    crexx_mobile_host_send_text(handle_of(h)->host, s);
    free(s);
}

JNIEXPORT void JNICALL JNI_FN(nativeSendPaste)(JNIEnv *env, jclass cls, jlong h, jstring text) {
    char *s = utf8_from_jstring(env, text);
    if (!s) return;
    crexx_mobile_host_send_paste(handle_of(h)->host, s);
    free(s);
}

JNIEXPORT void JNICALL JNI_FN(nativeSendTap)(JNIEnv *env, jclass cls, jlong h, jint col, jint row) {
    crexx_mobile_host_send_tap(handle_of(h)->host, col, row);
}

JNIEXPORT void JNICALL JNI_FN(nativeSendWheel)(JNIEnv *env, jclass cls, jlong h,
                                               jint col, jint row, jint dx, jint dy) {
    crexx_mobile_host_send_wheel(handle_of(h)->host, col, row, dx, dy);
}

JNIEXPORT void JNICALL JNI_FN(nativeResize)(JNIEnv *env, jclass cls, jlong h, jint cols, jint rows) {
    crexx_mobile_host_resize(handle_of(h)->host, cols, rows);
}

JNIEXPORT void JNICALL JNI_FN(nativeInterrupt)(JNIEnv *env, jclass cls, jlong h) {
    crexx_mobile_host_interrupt(handle_of(h)->host);
}

JNIEXPORT jlong JNICALL JNI_FN(nativeGeneration)(JNIEnv *env, jclass cls, jlong h) {
    return (jlong)crexx_mobile_host_generation(handle_of(h)->host);
}

JNIEXPORT jint JNICALL JNI_FN(nativeScrollView)(JNIEnv *env, jclass cls, jlong h, jint delta) {
    return crexx_mobile_host_scroll_view(handle_of(h)->host, delta);
}

JNIEXPORT jboolean JNICALL JNI_FN(nativeConsoleOpen)(JNIEnv *env, jclass cls, jlong h) {
    return crexx_mobile_host_console_open(handle_of(h)->host) ? JNI_TRUE : JNI_FALSE;
}

/* Fill info (always) and cells (when large enough). Returns the cell count
 * written, or -1 when cells is NULL/too small (the caller grows and retries
 * using info's cols*rows). */
JNIEXPORT jint JNICALL JNI_FN(nativeSnapshot)(JNIEnv *env, jclass cls, jlong h,
                                              jintArray cellsOut, jintArray infoOut) {
    BridgeHandle *b = handle_of(h);
    CrexxAnsiInfo info;
    jint packed[INFO_LENGTH];
    jsize outCells = cellsOut ? (*env)->GetArrayLength(env, cellsOut) / 4 : 0;
    long count;
    jint result = -1;

    pthread_mutex_lock(&b->lock);
    if (b->capacity < (size_t)outCells) {
        CrexxAnsiCell *grown = (CrexxAnsiCell *)realloc(b->cells, sizeof(CrexxAnsiCell) * (size_t)outCells);
        if (grown) {
            b->cells = grown;
            b->capacity = (size_t)outCells;
        }
    }
    memset(&info, 0, sizeof(info));
    count = crexx_mobile_host_snapshot(b->host, b->cells,
                                       outCells > 0 ? (b->capacity < (size_t)outCells ? b->capacity : (size_t)outCells) : 0,
                                       &info);
    memcpy(b->title, info.title, sizeof(b->title));
    b->title[sizeof(b->title) - 1] = '\0';

    if (count >= 0 && cellsOut) {
        jint *dst = (*env)->GetPrimitiveArrayCritical(env, cellsOut, NULL);
        if (dst) {
            long i;
            for (i = 0; i < count; ++i) {
                const CrexxAnsiCell *c = b->cells + i;
                dst[i * 4 + 0] = (jint)c->codepoint;
                dst[i * 4 + 1] = (jint)c->fg;
                dst[i * 4 + 2] = (jint)c->bg;
                dst[i * 4 + 3] = (jint)c->attrs;
            }
            (*env)->ReleasePrimitiveArrayCritical(env, cellsOut, dst, 0);
            result = (jint)count;
        }
    }
    pthread_mutex_unlock(&b->lock);

    if (infoOut && (*env)->GetArrayLength(env, infoOut) >= INFO_LENGTH) {
        packed[0] = info.cols;
        packed[1] = info.rows;
        packed[2] = info.cursor_col;
        packed[3] = info.cursor_row;
        packed[4] = info.cursor_visible;
        packed[5] = info.alt_screen;
        packed[6] = info.scrollback_lines;
        packed[7] = info.view_offset;
        packed[8] = (jint)info.default_fg;
        packed[9] = (jint)info.default_bg;
        packed[10] = (jint)info.bell_count;
        packed[11] = (jint)info.mouse_modes;
        packed[12] = (jint)(info.generation & 0xFFFFFFFFu);
        packed[13] = (jint)(info.generation >> 32);
        (*env)->SetIntArrayRegion(env, infoOut, 0, INFO_LENGTH, packed);
    }
    return result;
}

JNIEXPORT jstring JNICALL JNI_FN(nativeTitle)(JNIEnv *env, jclass cls, jlong h) {
    BridgeHandle *b = handle_of(h);
    jstring s;
    pthread_mutex_lock(&b->lock);
    s = jstring_from_utf8(env, b->title, strlen(b->title));
    pthread_mutex_unlock(&b->lock);
    return s;
}

JNIEXPORT jstring JNICALL JNI_FN(nativeVersion)(JNIEnv *env, jclass cls) {
    const char *v = crexx_mobile_version();
    return jstring_from_utf8(env, v ? v : "", v ? strlen(v) : 0);
}
