#import <UIKit/UIKit.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/** The images the globe sky samples, the web's `assets/map-globe` files (``MLNMapView/setGlobeSkyImage:forKind:``). */
typedef NS_ENUM(NSUInteger, MLNGlobeSkyImage) {
  /** `night-lights.webp`: single channel, longitude −180° at the left. */
  MLNGlobeSkyImageNightLights = 0,
  /** `milky-way.webp`: galactic coordinates, the Galactic Centre in the middle. */
  MLNGlobeSkyImageMilkyWay,
  /** `transmittance.png`: the 256 × 64 sunlight transmission lookup. */
  MLNGlobeSkyImageTransmittance,
  /** `clouds.webp`: single channel. */
  MLNGlobeSkyImageClouds,
  /** `ocean-mask.webp`: single channel, white is ocean. */
  MLNGlobeSkyImageOceanMask,
  /** `moon.webp`: the near side centred. */
  MLNGlobeSkyImageMoon,
};

/**
 What the globe sky draws around and over the planet, set on ``MLNMapView/globeSky``: space, the
 sun, stars and the Milky Way, the atmosphere's halo and daylight haze, and, with ``lighting``, the
 night side with its city lights. It draws over every layer while the map is a globe below zoom
 level 6, fading out from zoom level 4.
 */
MLN_EXPORT
@interface MLNGlobeSkyOptions : NSObject <NSCopying>

/** The satellite or hybrid basemap: darker nights, the moon, ocean glint and the cloud cover. */
@property (nonatomic) BOOL satellite;

/** Leaves the space around the globe to whatever is behind the map. */
@property (nonatomic) BOOL hidden;

/** Lights the planet by the sun. Turn it on while the Day & Night layer is on. */
@property (nonatomic) BOOL lighting;

/** Draws the cloud cover on a basemap other than satellite. */
@property (nonatomic) BOOL clouds;

/** The instant the sun, moon and stars are placed for; `nil`, the default, is now, read each time
 * the map redraws. */
@property (nonatomic, copy, nullable) NSDate *date;

@end

NS_ASSUME_NONNULL_END
