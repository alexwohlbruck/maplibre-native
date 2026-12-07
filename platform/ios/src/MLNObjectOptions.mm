#import "MLNObjectOptions_Private.h"

#include <memory>
#include <string>

@implementation MLNObjectOptions {
  std::shared_ptr<const std::string> _pack;
}

- (instancetype)initWithModels:(NSData *)models {
  if (self = [super init]) {
    self.models = models;
    _detailSourceIdentifier = @"detail";
    _furnitureSourceIdentifier = @"furniture";
    _basemapSourceIdentifier = @"openmaptiles";
    _year = 182.0 / 365;
    _opacity = 1;
  }
  return self;
}

- (instancetype)initWithMBGLOptions:(const mln::ObjectOptions &)options {
  NSData *models = options.models ? [NSData dataWithBytes:options.models->data() length:options.models->size()]
                                  : [NSData data];
  if (self = [self initWithModels:models]) {
    _pack = options.models;
    _detailSourceIdentifier = @(options.detailSourceID.c_str());
    _furnitureSourceIdentifier = @(options.furnitureSourceID.c_str());
    _basemapSourceIdentifier = @(options.basemapSourceID.c_str());
    _beforeLayerIdentifier = options.beforeLayerID.empty() ? nil : @(options.beforeLayerID.c_str());
    _dark = options.dark;
    _followsSeasons = options.seasons;
    _year = options.year;
    _opacity = options.opacity;
    _reducesMotion = options.reducedMotion;
  }
  return self;
}

- (void)setModels:(NSData *)models {
  _models = [models copy];
  // One copy of the bytes per pack, so setting the same options again keeps the engine's parsed models
  _pack = std::make_shared<const std::string>(static_cast<const char *>(_models.bytes), _models.length);
}

- (mln::ObjectOptions)mbglOptions {
  mln::ObjectOptions options;
  options.models = _pack;
  options.detailSourceID = self.detailSourceIdentifier.UTF8String;
  options.furnitureSourceID = self.furnitureSourceIdentifier.UTF8String;
  options.basemapSourceID = self.basemapSourceIdentifier.UTF8String;
  options.beforeLayerID = self.beforeLayerIdentifier ? self.beforeLayerIdentifier.UTF8String : "";
  options.dark = self.dark;
  options.seasons = self.followsSeasons;
  options.year = self.year;
  options.opacity = static_cast<float>(self.opacity);
  options.reducedMotion = self.reducesMotion;
  return options;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return [[MLNObjectOptions allocWithZone:zone] initWithMBGLOptions:self.mbglOptions];
}

- (BOOL)isEqual:(id)other {
  return [other isKindOfClass:[MLNObjectOptions class]] &&
         [(MLNObjectOptions *)other mbglOptions] == self.mbglOptions;
}

- (NSUInteger)hash {
  return self.models.length ^ self.detailSourceIdentifier.hash;
}

@end
