#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/**
 An ``MLNTerrain`` object describes the 3D terrain of a style: the raster-dem
 source that supplies the elevation data, a vertical exaggeration and how
 strongly the slopes are shaded. It is the
 counterpart of the `terrain` object of the
 <a href="https://maplibre.org/maplibre-style-spec/terrain/">style specification</a>.

 To drape the map over the elevation data, set ``MLNStyle/terrain``. To make the
 map flat again, set it to `nil`. Terrain objects are immutable. To change the
 exaggeration or the shading, set a new object.

 It is recommended to give terrain its own ``MLNRasterDEMSource``, even when it
 uses the same tiles as a hillshade layer, so styles stay portable with
 MapLibre GL JS, which keeps a separate terrain source cache.
 */
MLN_EXPORT
@interface MLNTerrain : NSObject <NSCopying>

/**
 The identifier of the ``MLNRasterDEMSource`` that supplies the elevation data.
 */
@property (nonatomic, copy, readonly) NSString *sourceIdentifier;

/**
 The vertical exaggeration multiplier applied to the elevation data.

 A value of `1` renders true-scale elevation, larger values make the relief more
 pronounced, and `0` flattens it. The value is stored with the precision of the
 `float` the renderer uses, so a terrain read back from ``MLNStyle/terrain``
 equals the one that was set.
 */
@property (nonatomic, readonly) CGFloat exaggeration;

/**
 How strongly the style's light shades the terrain's slopes.

 `0` leaves the terrain unshaded, `1` shades it as the light shades fill
 extrusions, and larger values exaggerate the shading. The default is `0`. It is
 the `shading` key of the style's `terrain` object in Parchment's fork; the
 renderer stores it but does not draw it yet. Like the exaggeration, it is
 stored with the precision of a `float`.
 */
@property (nonatomic, readonly) CGFloat shading;

/**
 Returns a terrain object that uses the given source, exaggeration and shading.

 @param sourceIdentifier The identifier of the ``MLNRasterDEMSource`` that
    supplies the elevation data.
 @param exaggeration The vertical exaggeration multiplier.
 @param shading How strongly the style's light shades the slopes.
 */
- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier
                            exaggeration:(CGFloat)exaggeration
                                 shading:(CGFloat)shading NS_DESIGNATED_INITIALIZER;

/**
 Returns a terrain object that uses the given source and exaggeration, unshaded.

 @param sourceIdentifier The identifier of the ``MLNRasterDEMSource`` that
    supplies the elevation data.
 @param exaggeration The vertical exaggeration multiplier.
 */
- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier
                            exaggeration:(CGFloat)exaggeration;

/**
 Returns a terrain object that uses the given source at true scale, an
 exaggeration of `1`, unshaded.

 @param sourceIdentifier The identifier of the ``MLNRasterDEMSource`` that
    supplies the elevation data.
 */
- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END
