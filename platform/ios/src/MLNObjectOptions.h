#import <Foundation/Foundation.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/**
 How a map view draws 3D objects, as the web app's object layer does: street furniture, street
 trees and tree rows, woods, shrubs, flower beds, solar arrays, fences, walls, hedges, guard rails,
 catenary, power lines, sport props, golf flags and road fixtures. Set ``MLNMapView/objects`` to
 turn them on, and `nil` to turn them off.
 */
MLN_EXPORT
@interface MLNObjectOptions : NSObject <NSCopying>

/** The app's bundled model pack (the web's `public/models/objects.<hash>.pack`). */
@property (nonatomic, copy) NSData *models;
/** Barrelman's detail source. The default is `detail`. */
@property (nonatomic, copy) NSString *detailSourceIdentifier;
/** Barrelman's street furniture source. The default is `furniture`. */
@property (nonatomic, copy) NSString *furnitureSourceIdentifier;
/** The basemap, whose woods are planted and whose ways, buildings and water plantings keep clear of. The default is
 * `openmaptiles`. */
@property (nonatomic, copy) NSString *basemapSourceIdentifier;
/** The layer the objects are drawn under. `nil`: the style's `parchment:object-anchor` layer, or the first symbol
 * layer. */
@property (nonatomic, copy, nullable) NSString *beforeLayerIdentifier;
/** The night map's colours. The default is `NO`. */
@property (nonatomic) BOOL dark;
/** Whether the plants follow the year (`year`); off, each holds its summer look. The default is `NO`. */
@property (nonatomic) BOOL followsSeasons;
/** Where the plants' year stands, 0-1 from January 1st in the north (the web's `yearAt`). */
@property (nonatomic) double year;
/** Below `1` the objects draw see-through. The default is `1`. */
@property (nonatomic) CGFloat opacity;
/** Plants appear whole instead of growing in, as with Reduce Motion. The default is `NO`. */
@property (nonatomic) BOOL reducesMotion;

- (instancetype)initWithModels:(NSData *)models;

@end

NS_ASSUME_NONNULL_END
