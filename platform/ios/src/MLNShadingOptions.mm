#import "MLNShadingOptions_Private.h"

namespace {

MLNShadingColor colorOf(const std::array<float, 3>& c) {
  return MLNShadingColorMake(c[0], c[1], c[2]);
}

std::array<float, 3> arrayOf(MLNShadingColor c) {
  return {static_cast<float>(c.red), static_cast<float>(c.green), static_cast<float>(c.blue)};
}

}  // namespace

@implementation MLNFacadeOptions

- (instancetype)init {
  return [self initWithMLNFacadeOptions:mln::FacadeOptions{}];
}

- (instancetype)initWithMLNFacadeOptions:(const mln::FacadeOptions &)options {
  if (self = [super init]) {
    _glassColor = colorOf(options.glass);
    _glassMix = options.glassMix;
    _night = options.night;
    _windowLightColor = colorOf(options.windowLight);
    _windowGlow = options.windowGlow;
    _litScale = options.litScale;
  }
  return self;
}

- (mln::FacadeOptions)mlnFacadeOptions {
  mln::FacadeOptions options;
  options.glass = arrayOf(self.glassColor);
  options.glassMix = self.glassMix;
  options.night = self.night;
  options.windowLight = arrayOf(self.windowLightColor);
  options.windowGlow = self.windowGlow;
  options.litScale = self.litScale;
  return options;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return [[MLNFacadeOptions allocWithZone:zone] initWithMLNFacadeOptions:self.mlnFacadeOptions];
}

- (BOOL)isEqual:(id)other {
  return [other isKindOfClass:[MLNFacadeOptions class]] &&
         self.mlnFacadeOptions == ((MLNFacadeOptions *)other).mlnFacadeOptions;
}

- (NSUInteger)hash {
  return @(self.night).hash ^ @(self.litScale).hash ^ @(self.glassMix).hash;
}

@end

@implementation MLNShadingOptions

- (instancetype)init {
  return [self initWithMLNShadingOptions:mln::ShadingOptions{}];
}

- (instancetype)initWithMLNShadingOptions:(const mln::ShadingOptions &)o {
  if (self = [super init]) {
    _enabled = o.enabled;
    _minimumZoomLevel = o.minZoom;
    _maximumZoomLevel = o.maxZoom;
    _strength = o.strength;
    _band = o.band;
    _edge = o.edge;
    _edgeWidth = o.edgeWidth;
    _facades = o.facades ? [[MLNFacadeOptions alloc] initWithMLNFacadeOptions:*o.facades] : nil;
    _sunShadows = o.sunShadows;
    _groundOcclusion = o.groundOcclusion;
    _visibility = o.visibility;
    _visibilityPitchFrom = o.visibilityPitchRamp ? (*o.visibilityPitchRamp)[0] : 0;
    _visibilityPitchTo = o.visibilityPitchRamp ? (*o.visibilityPitchRamp)[1] : 0;
    _opacity = o.opacity;
    _sunCeiling = o.sunCeiling;
    _heightScale = o.heightScale;
    _shadowAlpha = o.shadowAlpha;
    _shadowOffset = CGVectorMake(o.shadowOffset[0], o.shadowOffset[1]);
    _shadowColor = colorOf(o.shadowColor);
    _sunTint = colorOf(o.sunTint);
    _skyTint = colorOf(o.skyTint);
    _wallRise = o.wallRise;
    _roofLift = o.roofLift;
    _fadeZoom = o.fadeZoom;
    _topDownOpacity = o.topDownOpacity;
    _topDownPitch = o.topDownPitch;
    _aoRadiusMin = o.aoRadiusMin;
    _aoRadiusMax = o.aoRadiusMax;
    _aoIntensity = o.aoIntensity;
    _shadowMapSize = o.shadowMapSize;
    _lightIntensity = o.lightIntensity;
    _spillColor = colorOf(o.spillColor);
    _lightBlur = o.lightBlur;
    _lightHeight = o.lightHeight;
  }
  return self;
}

- (mln::ShadingOptions)mlnShadingOptions {
  mln::ShadingOptions o;
  o.enabled = self.enabled;
  o.minZoom = self.minimumZoomLevel;
  o.maxZoom = self.maximumZoomLevel;
  o.strength = self.strength;
  o.band = self.band;
  o.edge = self.edge;
  o.edgeWidth = self.edgeWidth;
  if (self.facades) o.facades = self.facades.mlnFacadeOptions;
  o.sunShadows = self.sunShadows;
  o.groundOcclusion = self.groundOcclusion;
  o.visibility = self.visibility;
  if (self.visibilityPitchFrom != self.visibilityPitchTo) {
    o.visibilityPitchRamp = {{self.visibilityPitchFrom, self.visibilityPitchTo}};
  }
  o.opacity = self.opacity;
  o.sunCeiling = self.sunCeiling;
  o.heightScale = self.heightScale;
  o.shadowAlpha = self.shadowAlpha;
  o.shadowOffset = {static_cast<float>(self.shadowOffset.dx), static_cast<float>(self.shadowOffset.dy)};
  o.shadowColor = arrayOf(self.shadowColor);
  o.sunTint = arrayOf(self.sunTint);
  o.skyTint = arrayOf(self.skyTint);
  o.wallRise = self.wallRise;
  o.roofLift = self.roofLift;
  o.fadeZoom = self.fadeZoom;
  o.topDownOpacity = self.topDownOpacity;
  o.topDownPitch = self.topDownPitch;
  o.aoRadiusMin = self.aoRadiusMin;
  o.aoRadiusMax = self.aoRadiusMax;
  o.aoIntensity = self.aoIntensity;
  o.shadowMapSize = static_cast<uint32_t>(self.shadowMapSize);
  o.lightIntensity = self.lightIntensity;
  o.spillColor = arrayOf(self.spillColor);
  o.lightBlur = self.lightBlur;
  o.lightHeight = self.lightHeight;
  return o;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return [[MLNShadingOptions allocWithZone:zone] initWithMLNShadingOptions:self.mlnShadingOptions];
}

- (BOOL)isEqual:(id)other {
  return [other isKindOfClass:[MLNShadingOptions class]] &&
         self.mlnShadingOptions == ((MLNShadingOptions *)other).mlnShadingOptions;
}

- (NSUInteger)hash {
  return @(self.heightScale).hash ^ @(self.shadowAlpha).hash ^ @(self.lightIntensity).hash;
}

@end
