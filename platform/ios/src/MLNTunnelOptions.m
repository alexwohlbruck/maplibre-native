#import "MLNTunnelOptions.h"

@implementation MLNTunnelOptions

- (instancetype)initWithTunnelCutsURLTemplate:(NSString *)tunnelCutsURLTemplate {
  if (self = [super init]) {
    _tunnelCutsURLTemplate = [tunnelCutsURLTemplate copy];
    _objectsDrawn = YES;
  }
  return self;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  MLNTunnelOptions *copy = [[MLNTunnelOptions allocWithZone:zone]
      initWithTunnelCutsURLTemplate:self.tunnelCutsURLTemplate];
  copy.beforeLayerIdentifier = self.beforeLayerIdentifier;
  copy.surfaceColor = self.surfaceColor;
  copy.concreteColor = self.concreteColor;
  copy.parapetColor = self.parapetColor;
  copy.objectsDrawn = self.objectsDrawn;
  return copy;
}

- (BOOL)isEqual:(id)other {
  if (self == other) return YES;
  if (![other isKindOfClass:[MLNTunnelOptions class]]) return NO;
  MLNTunnelOptions *options = other;
  return [self.tunnelCutsURLTemplate isEqualToString:options.tunnelCutsURLTemplate] &&
         (self.beforeLayerIdentifier == options.beforeLayerIdentifier ||
          [self.beforeLayerIdentifier isEqualToString:options.beforeLayerIdentifier]) &&
         (self.surfaceColor == options.surfaceColor || [self.surfaceColor isEqual:options.surfaceColor]) &&
         (self.concreteColor == options.concreteColor || [self.concreteColor isEqual:options.concreteColor]) &&
         (self.parapetColor == options.parapetColor || [self.parapetColor isEqual:options.parapetColor]) &&
         self.objectsDrawn == options.objectsDrawn;
}

- (NSUInteger)hash {
  return self.tunnelCutsURLTemplate.hash ^ self.beforeLayerIdentifier.hash ^ (NSUInteger)self.objectsDrawn;
}

@end
