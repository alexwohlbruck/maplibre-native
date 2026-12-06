#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#import "MLNFoundation.h"

NS_ASSUME_NONNULL_BEGIN

/** A linear color whose components may pass 1, as a tint that lightens. */
typedef struct __attribute__((objc_boxable)) MLNShadingColor {
  CGFloat red;
  CGFloat green;
  CGFloat blue;
} MLNShadingColor;

NS_INLINE MLNShadingColor MLNShadingColorMake(CGFloat red, CGFloat green, CGFloat blue) {
  MLNShadingColor color = {red, green, blue};
  return color;
}

/**
 The built-in facades shaded walls are drawn with: soft glass bands, a look per kind of building
 (`fill-extrusion-facade-style`), and at night a share of the buildings lit, spilling light on the
 ground round them. The web app's `facadeWallShader`; colors are sRGB 0–1.
 */
MLN_EXPORT
@interface MLNFacadeOptions : NSObject <NSCopying>

/** The glass's color. The default is (0.55, 0.7, 0.86). */
@property (nonatomic, assign) MLNShadingColor glassColor;
/** How much of the glass is its own color rather than the wall's. The default is 0.6. */
@property (nonatomic, assign) CGFloat glassMix;
/** 1 lights the windows, 0 by day (the default). */
@property (nonatomic, assign) CGFloat night;
/** The lit windows' color. The default is (1, 0.82, 0.56). */
@property (nonatomic, assign) MLNShadingColor windowLightColor;
/** How strongly lit windows glow. The default is 1. */
@property (nonatomic, assign) CGFloat windowGlow;
/** Multiplies every kind of building's share of lit buildings. The default is 0. */
@property (nonatomic, assign) CGFloat litScale;

@end

/**
 How the map shades the fill-extrusion layers marked `fill-extrusion-cast-shadows`, set on
 ``MLNMapView/shading``: sun shadows on each other and the ground, ground occlusion round their
 footprints, darkened wall feet, and at night the light lit buildings spill. The web fork's
 `ShadingOptions`, with its defaults.

 The walls are lit by the style's light, so set ``MLNStyle/light`` to match the sun.
 */
MLN_EXPORT
@interface MLNShadingOptions : NSObject <NSCopying>

/** The master switch. The default is `YES`. */
@property (nonatomic, assign) BOOL enabled;
/** Nothing is shaded below this zoom level (default 14); the occlusion's radius runs from it to
 * ``maximumZoomLevel`` (default 20). */
@property (nonatomic, assign) double minimumZoomLevel;
@property (nonatomic, assign) double maximumZoomLevel;
/** How dark a wall's foot is (default 0.5), and the share of the wall the darkening reaches up
 * (default 1). */
@property (nonatomic, assign) CGFloat strength;
@property (nonatomic, assign) CGFloat band;
/** The roofline edge's darkness (default 0) and width in device pixels (default 1.5). */
@property (nonatomic, assign) CGFloat edge;
@property (nonatomic, assign) CGFloat edgeWidth;
/** The walls' facades, or `nil` (the default) for plain walls. */
@property (nonatomic, copy, nullable) MLNFacadeOptions *facades;
/** Whether the sun's shadows and the ground occlusion are drawn. Both default to `YES`. */
@property (nonatomic, assign) BOOL sunShadows;
@property (nonatomic, assign) BOOL groundOcclusion;
/** How much of the shadows and occlusion shows, 0 to 1 (default 1). */
@property (nonatomic, assign) CGFloat visibility;
/** Pitches in degrees over which the visibility eases in; equal values (the default, 0 and 0)
 * leave it the same at every pitch. The web app's "when tilted" shadows use 2 and 8. */
@property (nonatomic, assign) double visibilityPitchFrom;
@property (nonatomic, assign) double visibilityPitchTo;
/** Below 1 the ground effects thin with the extrusions over them. The default is 1. */
@property (nonatomic, assign) CGFloat opacity;
/** The tallest caster in meters. The default is 400. */
@property (nonatomic, assign) CGFloat sunCeiling;
/** A shadow's length as a multiple of its caster's height. The default is 0.38. */
@property (nonatomic, assign) CGFloat heightScale;
/** A shadow's darkness on the ground. The default is 0.35. */
@property (nonatomic, assign) CGFloat shadowAlpha;
/** The ground-plane direction a shadow falls: `dx` east, `dy` north. The default is (-0.5, 0.5). */
@property (nonatomic, assign) CGVector shadowOffset;
/** The shadows' tint on the ground. The default is black. */
@property (nonatomic, assign) MLNShadingColor shadowColor;
/** Wall tints facing the light and turned from it. Both default to (1, 1, 1). */
@property (nonatomic, assign) MLNShadingColor sunTint;
@property (nonatomic, assign) MLNShadingColor skyTint;
/** How much lighter a wall is at its top than its foot, and a roof than the walls. Both default
 * to 0. */
@property (nonatomic, assign) CGFloat wallRise;
@property (nonatomic, assign) CGFloat roofLift;
/** Zoom levels past ``minimumZoomLevel`` the ground effects ramp in over. The default is 1.2. */
@property (nonatomic, assign) CGFloat fadeZoom;
/** The occlusion looking straight down, as a share (default 0.5), reaching all of it by
 * ``topDownPitch`` degrees (default 25). */
@property (nonatomic, assign) CGFloat topDownOpacity;
@property (nonatomic, assign) CGFloat topDownPitch;
/** The occlusion's radius in device pixels at the minimum (default 30) and maximum (default 120)
 * zoom levels, and its strength (default 0.8). */
@property (nonatomic, assign) CGFloat aoRadiusMin;
@property (nonatomic, assign) CGFloat aoRadiusMax;
@property (nonatomic, assign) CGFloat aoIntensity;
/** Texels on a side of the sun's depth map. The default is 2048. */
@property (nonatomic, assign) NSUInteger shadowMapSize;
/** How much of the lamplight shows: 0 (the default) for none, a night's lever. */
@property (nonatomic, assign) CGFloat lightIntensity;
/** The color lit buildings spill (default (1, 0.8, 0.55)), the meters it is softened over
 * (default 3), and the meters up a wall it fades over (default 6). */
@property (nonatomic, assign) MLNShadingColor spillColor;
@property (nonatomic, assign) CGFloat lightBlur;
@property (nonatomic, assign) CGFloat lightHeight;

@end

NS_ASSUME_NONNULL_END
