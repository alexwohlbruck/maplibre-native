#import "MLNObjectOptions.h"

#include <mln/map/objects.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNObjectOptions (Private)

- (instancetype)initWithMBGLOptions:(const mln::ObjectOptions &)options;
- (mln::ObjectOptions)mbglOptions;

@end

NS_ASSUME_NONNULL_END
