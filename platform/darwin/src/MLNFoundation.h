#pragma once

#import <Foundation/Foundation.h>

#define MLN_EXPORT __attribute__((visibility("default")))

#if TARGET_OS_MACCATALYST
// Mac Catalyst has no OpenGL ES. The Metal backend never returns a context, so the type only needs a name.
@class EAGLContext;
#endif
