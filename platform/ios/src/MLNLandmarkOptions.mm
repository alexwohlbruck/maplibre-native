#import "MLNLandmarkOptions_Private.h"

namespace {

MLNShadingColor colorOf(const std::array<float, 3>& c) {
  return MLNShadingColorMake(c[0], c[1], c[2]);
}

std::array<float, 3> arrayOf(MLNShadingColor c) {
  return {static_cast<float>(c.red), static_cast<float>(c.green), static_cast<float>(c.blue)};
}

} // namespace

@implementation MLNLandmarkOptions

- (instancetype)init {
  if (self = [super init]) {
    _sourceIdentifier = @"landmarks";
    _sourceLayer = @"landmarks";
    _opacity = 1;
    _indoorBuildings = @[];
  }
  return self;
}

- (instancetype)initWithMBGLOptions:(const mln::LandmarkOptions &)options {
  if (self = [self init]) {
    _sourceIdentifier = @(options.sourceID.c_str());
    _sourceLayer = @(options.sourceLayer.c_str());
    _modelURLTemplate = options.modelURL.empty() ? nil : @(options.modelURL.c_str());
    _beforeLayerIdentifier = options.beforeLayerID.empty() ? nil : @(options.beforeLayerID.c_str());
    _dark = options.dark;
    _opacity = options.opacity;
    _reducesMotion = options.reducedMotion;
    NSMutableArray *refs = [NSMutableArray array];
    for (const auto &ref : options.indoorBuildings) [refs addObject:@(ref.c_str())];
    _indoorBuildings = refs;
    if (options.surfaces) {
      _hasSurfaceColors = YES;
      _foliageColor = colorOf(options.surfaces->foliage);
      _foliageAltColor = colorOf(options.surfaces->foliageAlt);
      _barkColor = colorOf(options.surfaces->bark);
      _grassColor = colorOf(options.surfaces->grass);
      _pathColor = colorOf(options.surfaces->path);
      _pathCasingColor = colorOf(options.surfaces->pathCasing);
    }
  }
  return self;
}

- (mln::LandmarkOptions)mbglOptions {
  mln::LandmarkOptions options;
  options.sourceID = self.sourceIdentifier.UTF8String;
  options.sourceLayer = self.sourceLayer.UTF8String;
  options.modelURL = self.modelURLTemplate ? self.modelURLTemplate.UTF8String : "";
  options.beforeLayerID = self.beforeLayerIdentifier ? self.beforeLayerIdentifier.UTF8String : "";
  options.dark = self.dark;
  options.opacity = static_cast<float>(self.opacity);
  options.reducedMotion = self.reducesMotion;
  for (NSString *ref in self.indoorBuildings) options.indoorBuildings.emplace_back(ref.UTF8String);
  if (self.hasSurfaceColors) {
    options.surfaces = mln::LandmarkSurfaces{.foliage = arrayOf(self.foliageColor),
                                             .foliageAlt = arrayOf(self.foliageAltColor),
                                             .bark = arrayOf(self.barkColor),
                                             .grass = arrayOf(self.grassColor),
                                             .path = arrayOf(self.pathColor),
                                             .pathCasing = arrayOf(self.pathCasingColor)};
  }
  return options;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return [[MLNLandmarkOptions allocWithZone:zone] initWithMBGLOptions:self.mbglOptions];
}

- (BOOL)isEqual:(id)other {
  return [other isKindOfClass:[MLNLandmarkOptions class]] &&
         [(MLNLandmarkOptions *)other mbglOptions] == self.mbglOptions;
}

- (NSUInteger)hash {
  return self.sourceIdentifier.hash ^ (self.dark ? 1 : 0);
}

@end
