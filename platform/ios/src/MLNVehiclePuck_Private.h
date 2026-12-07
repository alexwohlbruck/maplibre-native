#import "MLNVehiclePuck.h"

#include <mln/map/vehicle_puck.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNVehiclePuck (Private)

- (instancetype)initWithMBGLPuck:(const mln::VehiclePuck &)puck;
- (mln::VehiclePuck)mbglPuck;

@end

NS_ASSUME_NONNULL_END
