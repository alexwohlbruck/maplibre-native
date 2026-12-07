#import <Foundation/Foundation.h>

#import "MLNFoundation.h"
#import "MLNShadingOptions.h"

NS_ASSUME_NONNULL_BEGIN

/**
 How a map view draws 3D landmarks, as the web app's landmark layer does: hand-made models placed
 from Barrelman's `landmarks` tiles, each fetched when it comes into view and standing in for the
 buildings it replaces. Set ``MLNMapView/landmarks`` to turn them on, and `nil` to turn them off.

 The style must hide what a landmark replaces: its building and coaster-track layers read the
 feature state `replaced` (the web's `hidingReplaced`), which the map sets.
 */
MLN_EXPORT
@interface MLNLandmarkOptions : NSObject <NSCopying>

/** The placements' source. The default is `landmarks`. */
@property (nonatomic, copy) NSString *sourceIdentifier;
/** The placements' source-layer. The default is `landmarks`. */
@property (nonatomic, copy) NSString *sourceLayer;
/** Where a model is fetched from, `{file}` standing for its file name. `nil`: beside the source's tiles, as Barrelman
 * serves them. Requests go through the map's file source, so its resource transform applies. */
@property (nonatomic, copy, nullable) NSString *modelURLTemplate;
/** The layer the landmarks are drawn under. `nil`: the style's `parchment:object-anchor` layer, or the first symbol
 * layer. */
@property (nonatomic, copy, nullable) NSString *beforeLayerIdentifier;
/** The night map's colours and lights. The default is `NO`. */
@property (nonatomic) BOOL dark;
/** Below `1` the landmarks draw see-through. The default is `1`. */
@property (nonatomic) CGFloat opacity;
/** Hold moving parts (a Ferris wheel) still, as with Reduce Motion. The default is `NO`. */
@property (nonatomic) BOOL reducesMotion;
/** OSM refs (`way/123`) of buildings a floor plan shows the inside of; a landmark standing in for one steps aside. */
@property (nonatomic, copy) NSArray<NSString *> *indoorBuildings;
/** Whether the map's own colours below are used for lawns, walkways and planting; `NO` (the default) uses the
 * flavor's. */
@property (nonatomic) BOOL hasSurfaceColors;
@property (nonatomic) MLNShadingColor foliageColor;
@property (nonatomic) MLNShadingColor foliageAltColor;
@property (nonatomic) MLNShadingColor barkColor;
@property (nonatomic) MLNShadingColor grassColor;
@property (nonatomic) MLNShadingColor pathColor;
@property (nonatomic) MLNShadingColor pathCasingColor;


@end

NS_ASSUME_NONNULL_END
