#import "MLNLandmarkOptions.h"

#include <mln/map/landmarks.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNLandmarkOptions (Private)

- (instancetype)initWithMBGLOptions:(const mln::LandmarkOptions &)options;
- (mln::LandmarkOptions)mbglOptions;

@end

NS_ASSUME_NONNULL_END
