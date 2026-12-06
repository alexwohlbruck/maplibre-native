#import "MLNGlobeSkyOptions.h"

#include <mln/map/globe_sky.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNGlobeSkyOptions (Private)

- (instancetype)initWithMBGLOptions:(const mln::GlobeSkyOptions &)options;
- (mln::GlobeSkyOptions)mbglOptions;

@end

NS_ASSUME_NONNULL_END
