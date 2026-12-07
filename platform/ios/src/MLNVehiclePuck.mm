#import "MLNVehiclePuck_Private.h"

@implementation MLNVehiclePuck

- (instancetype)init {
  if (self = [super init]) {
    _model = MLNVehicleModelHatchback;
    _color = [UIColor colorWithRed:0 green:122.0 / 255 blue:1 alpha:1];
    _coordinate = kCLLocationCoordinate2DInvalid;
  }
  return self;
}

- (instancetype)initWithModel:(MLNVehicleModel)model
                        color:(UIColor *)color
                   coordinate:(CLLocationCoordinate2D)coordinate
                    direction:(CLLocationDirection)direction {
  if (self = [self init]) {
    _model = model;
    _color = [color copy];
    _coordinate = coordinate;
    _direction = direction;
  }
  return self;
}

- (instancetype)initWithMBGLPuck:(const mln::VehiclePuck &)puck {
  if (self = [self init]) {
    _model = static_cast<MLNVehicleModel>(puck.model);
    _color = [UIColor colorWithRed:puck.color.r green:puck.color.g blue:puck.color.b alpha:1];
    _coordinate = CLLocationCoordinate2DMake(puck.position.latitude(), puck.position.longitude());
    _direction = puck.bearing;
    _elevation = puck.elevation ? @(*puck.elevation) : nil;
    _lift = puck.lift;
  }
  return self;
}

- (mln::VehiclePuck)mbglPuck {
  mln::VehiclePuck puck;
  puck.model = self.model <= MLNVehicleModelBike ? static_cast<mln::VehicleModel>(self.model)
                                                 : mln::VehicleModel::Hatchback;
  CGFloat r = 0, g = 0, b = 0, a = 1;
  if ([self.color getRed:&r green:&g blue:&b alpha:&a]) {
    puck.color = mln::Color(static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1);
  }
  if (CLLocationCoordinate2DIsValid(self.coordinate)) {
    puck.position = mln::LatLng(self.coordinate.latitude, self.coordinate.longitude);
  }
  puck.bearing = self.direction;
  if (self.elevation) puck.elevation = self.elevation.doubleValue;
  puck.lift = self.lift;
  return puck;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  MLNVehiclePuck *copy = [[[self class] allocWithZone:zone] init];
  copy.model = self.model;
  copy.color = self.color;
  copy.coordinate = self.coordinate;
  copy.direction = self.direction;
  copy.elevation = self.elevation;
  copy.lift = self.lift;
  return copy;
}

- (BOOL)isEqual:(id)other {
  if (![other isKindOfClass:[MLNVehiclePuck class]]) return NO;
  return self.mbglPuck == [(MLNVehiclePuck *)other mbglPuck];
}

- (NSUInteger)hash {
  return self.model ^ static_cast<NSUInteger>(self.direction * 1000) ^
         static_cast<NSUInteger>(self.coordinate.latitude * 1e6);
}

@end
