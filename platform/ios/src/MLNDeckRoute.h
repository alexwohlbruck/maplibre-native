#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/** A stretch of a route, metres along it from ``start`` to ``end``. */
MLN_EXPORT
@interface MLNDeckRouteSpan : NSObject

- (instancetype)initWithStart:(CLLocationDistance)start end:(CLLocationDistance)end;

@property (nonatomic, readonly) CLLocationDistance start;
@property (nonatomic, readonly) CLLocationDistance end;

@end

/**
 A route laid over the 3D bridge decks it rides, set with
 ``MLNMapView/setDeckRoute:forIdentifier:``. Pass the line as drawn, and for a
 route with a measure (guidance) its metres along the route at each point, so
 the travelled part is drawn apart and the stretches laid are reported.
 */
MLN_EXPORT
@interface MLNDeckRoute : NSObject <NSCopying>

- (instancetype)initWithCoordinates:(const CLLocationCoordinate2D *)coordinates
                              count:(NSUInteger)count;

@property (nonatomic, readonly) NSUInteger coordinateCount;
- (CLLocationCoordinate2D)coordinateAtIndex:(NSUInteger)index;

/** Metres along the route at each coordinate; `nil` for a route without a measure. */
@property (nonatomic, copy, nullable) NSArray<NSNumber *> *distances;

/** Metres right of its line the route is drawn. The default is 0. */
@property (nonatomic) CLLocationDistance offset;

/** The stretches of a measured route that may ride a deck; `nil` or empty: anywhere a deck runs its
 * way. */
@property (nonatomic, copy, nullable) NSArray<MLNDeckRouteSpan *> *ridingSpans;

@end

NS_ASSUME_NONNULL_END
