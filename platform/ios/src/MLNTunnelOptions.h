#import <UIKit/UIKit.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/**
 Road tunnels cut into the terrain at their portals, set on ``MLNMapView/tunnels``.

 The map draws them while its style has terrain and ``objectsDrawn`` is `YES`, from zoom level 15,
 and mutes the flat tunnel lines under them there.
 */
MLN_EXPORT
@interface MLNTunnelOptions : NSObject <NSCopying>

/**
 Barrelman's `tunnel_cuts` tile URL, with `{z}`, `{x}` and `{y}` to fill in. The tiles are read at
 zoom level 14.
 */
@property (nonatomic, copy) NSString *tunnelCutsURLTemplate;

/**
 The identifier of the layer the tunnels are drawn under. `nil`, the default, or a layer the style
 lacks, draws them over every layer.
 */
@property (nonatomic, copy, nullable) NSString *beforeLayerIdentifier;

/** A road's floor. */
@property (nonatomic, copy) UIColor *surfaceColor;

/** The walls, the headwall and the bore; a path's floor, and a rail's at 80%. */
@property (nonatomic, copy) UIColor *concreteColor;

/** The tops of the walls and the headwall. */
@property (nonatomic, copy) UIColor *parapetColor;

/** Whether the map's 3D objects are drawn: the tunnels are drawn only with them. The default is
 * `YES`. */
@property (nonatomic, assign) BOOL objectsDrawn;

/** Options with the given tile URL and the web's light colors. */
- (instancetype)initWithTunnelCutsURLTemplate:(NSString *)tunnelCutsURLTemplate;

- (instancetype)init NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END
