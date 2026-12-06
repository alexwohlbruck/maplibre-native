#import "MLNTunnelOptions.h"

@implementation MLNTunnelOptions

- (instancetype)initWithTunnelCutsURLTemplate:(NSString *)tunnelCutsURLTemplate {
  if (self = [super init]) {
    _tunnelCutsURLTemplate = [tunnelCutsURLTemplate copy];
    _surfaceColor = [UIColor colorWithRed:0.47 green:0.492 blue:0.53 alpha:1];
    _concreteColor = [UIColor colorWithRed:0.88 green:0.88 blue:0.9 alpha:1];
    _parapetColor = [UIColor colorWithRed:0.96 green:0.96 blue:0.97 alpha:1];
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
         [self.surfaceColor isEqual:options.surfaceColor] &&
         [self.concreteColor isEqual:options.concreteColor] &&
         [self.parapetColor isEqual:options.parapetColor] && self.objectsDrawn == options.objectsDrawn;
}

- (NSUInteger)hash {
  return self.tunnelCutsURLTemplate.hash ^ self.beforeLayerIdentifier.hash ^ (NSUInteger)self.objectsDrawn;
}

@end
