#import <CoreLocation/CoreLocation.h>
#import <UIKit/UIKit.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/** The low-poly vehicles the navigation puck can be. */
typedef NS_ENUM(NSUInteger, MLNVehicleModel) {
  MLNVehicleModelHatchback = 0,
  MLNVehicleModelSUV,
  MLNVehicleModelPickup,
  MLNVehicleModelBike,
};

/**
 The navigation puck drawn as a 3D vehicle, set on ``MLNMapView/vehiclePuck``: the model painted
 ``color``, standing at ``coordinate`` facing ``direction``, with a soft shadow, drawn over every
 layer. Set it again each frame the puck moves; a changed pose redraws the map once and restyles
 nothing, and an unchanged one does nothing.
 */
MLN_EXPORT
@interface MLNVehiclePuck : NSObject <NSCopying>

- (instancetype)initWithModel:(MLNVehicleModel)model
                        color:(UIColor *)color
                   coordinate:(CLLocationCoordinate2D)coordinate
                    direction:(CLLocationDirection)direction;

@property (nonatomic) MLNVehicleModel model;

/** The paint. Defaults to the system blue, `#007aff`. */
@property (nonatomic, copy) UIColor *color;

@property (nonatomic) CLLocationCoordinate2D coordinate;

/** Degrees clockwise from north. */
@property (nonatomic) CLLocationDirection direction;

/** Metres above sea level on the terrain's datum, or `nil`, the default, to stand on the drawn
 * ground (the terrain at ``coordinate``, or sea level without terrain) plus ``lift``. */
@property (nonatomic, copy, nullable) NSNumber *elevation;

/** Metres above the ground when ``elevation`` is `nil`: the route's height over a bridge deck. */
@property (nonatomic) CLLocationDistance lift;

@end

NS_ASSUME_NONNULL_END
