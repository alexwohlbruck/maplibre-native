#import "MLNTerrain.h"
#import "MLNTerrain_Private.h"

@implementation MLNTerrain

- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier
                            exaggeration:(CGFloat)exaggeration
                                 shading:(CGFloat)shading {
  if (self = [super init]) {
    _sourceIdentifier = [sourceIdentifier copy];
    // The renderer stores floats. Rounding here keeps a terrain equal to the one read back.
    _exaggeration = static_cast<float>(exaggeration);
    _shading = static_cast<float>(shading);
  }
  return self;
}

- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier
                            exaggeration:(CGFloat)exaggeration {
  return [self initWithSourceIdentifier:sourceIdentifier exaggeration:exaggeration shading:0];
}

- (instancetype)initWithSourceIdentifier:(NSString *)sourceIdentifier {
  return [self initWithSourceIdentifier:sourceIdentifier exaggeration:1];
}

- (instancetype)initWithMBGLTerrain:(const mln::style::Terrain &)mbglTerrain {
  return [self initWithSourceIdentifier:@(mbglTerrain.getSource().c_str())
                           exaggeration:mbglTerrain.getExaggeration()
                                shading:mbglTerrain.getShading()];
}

- (mln::style::Terrain)mbglTerrain {
  mln::style::Terrain terrain(self.sourceIdentifier.UTF8String ?: "",
                              static_cast<float>(self.exaggeration));
  terrain.setShading(static_cast<float>(self.shading));
  return terrain;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return self;
}

- (BOOL)isEqual:(id)other {
  if (self == other) {
    return YES;
  }
  if (![other isKindOfClass:[MLNTerrain class]]) {
    return NO;
  }

  MLNTerrain *otherTerrain = other;
  return [self.sourceIdentifier isEqualToString:otherTerrain.sourceIdentifier] &&
         self.exaggeration == otherTerrain.exaggeration && self.shading == otherTerrain.shading;
}

- (NSUInteger)hash {
  return (self.sourceIdentifier.hash * 31 + @(self.exaggeration).hash) * 31 + @(self.shading).hash;
}

- (NSString *)description {
  return [NSString
      stringWithFormat:@"<%@: %p; sourceIdentifier = \"%@\"; exaggeration = %g; shading = %g>",
                       NSStringFromClass([self class]), (void *)self, self.sourceIdentifier,
                       self.exaggeration, self.shading];
}

@end
