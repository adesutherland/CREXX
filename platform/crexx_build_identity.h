#ifndef CREXX_BUILD_IDENTITY_H
#define CREXX_BUILD_IDENTITY_H

/* Native tools read one linked copy so a Git revision does not invalidate
 * every consumer. Independent ports use their selected host SDK header. */
#ifdef CREXX_LINKED_BUILD_IDENTITY
extern const char crexx_build_display[];
extern const char crexx_build_date[];
#else
#include "crexx_version.h"
#define crexx_build_display rxversion
#define crexx_build_date __DATE__
#endif

#endif
