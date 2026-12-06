#import "MLNShadingOptions.h"

#include <mln/map/shading_options.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNFacadeOptions (Private)
- (instancetype)initWithMLNFacadeOptions:(const mln::FacadeOptions &)options;
@property (nonatomic, readonly) mln::FacadeOptions mlnFacadeOptions;
@end

@interface MLNShadingOptions (Private)
- (instancetype)initWithMLNShadingOptions:(const mln::ShadingOptions &)options;
@property (nonatomic, readonly) mln::ShadingOptions mlnShadingOptions;
@end

NS_ASSUME_NONNULL_END
