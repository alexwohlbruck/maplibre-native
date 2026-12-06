#import "MLNDeckOptions_Private.h"

#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#else
#import <Cocoa/Cocoa.h>
#endif

@implementation MLNDeckOptions

- (instancetype)initWithDetailSourceIdentifier:(NSString *)detailSourceIdentifier {
  if (self = [super init]) {
    _detailSourceIdentifier = [detailSourceIdentifier copy];
    _deckSourceLayerIdentifier = @"bridge_decks";
    _drawn = YES;
    _opacity = 1;
    _drawsHDRoads = YES;
  }
  return self;
}

- (instancetype)initWithMBGLOptions:(const mln::DeckOptions &)options {
  if (self = [self initWithDetailSourceIdentifier:@(options.detailSourceID.c_str())]) {
    _deckSourceLayerIdentifier = @(options.deckSourceLayer.c_str());
    _beforeLayerIdentifier = options.beforeLayerID.empty() ? nil : @(options.beforeLayerID.c_str());
    _drawn = options.drawn;
    _opacity = options.opacity;
    _drawsHDRoads = options.hdRoads;
    if (options.palette) {
      NSMutableDictionary<NSString *, MLNColor *> *palette = [NSMutableDictionary dictionary];
      for (std::size_t i = 0; i < mln::deckMaterials.size(); i++) {
        const auto &c = options.palette->colors[i];
        NSString *name = [[NSString alloc] initWithBytes:mln::deckMaterials[i].data()
                                                  length:mln::deckMaterials[i].size()
                                                encoding:NSUTF8StringEncoding];
        palette[name] = [MLNColor colorWithRed:c[0] green:c[1] blue:c[2] alpha:1];
      }
      _palette = palette;
    }
  }
  return self;
}

- (mln::DeckOptions)mbglOptions {
  mln::DeckOptions options;
  options.detailSourceID = self.detailSourceIdentifier.UTF8String;
  options.deckSourceLayer = self.deckSourceLayerIdentifier.UTF8String;
  options.beforeLayerID = self.beforeLayerIdentifier ? self.beforeLayerIdentifier.UTF8String : "";
  options.drawn = self.drawn;
  options.opacity = static_cast<float>(self.opacity);
  options.hdRoads = self.drawsHDRoads;
  if (self.palette) {
    auto palette = mln::DeckPalette::light();
    for (NSString *name in self.palette) {
      if (auto *color = palette.find(name.UTF8String)) {
        CGFloat r = 0, g = 0, b = 0, a = 0;
        [self.palette[name] getRed:&r green:&g blue:&b alpha:&a];
        *color = {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)};
      }
    }
    options.palette = palette;
  }
  return options;
}

- (id)copyWithZone:(nullable NSZone *)zone {
  return [[MLNDeckOptions allocWithZone:zone] initWithMBGLOptions:self.mbglOptions];
}

- (BOOL)isEqual:(id)other {
  return [other isKindOfClass:[MLNDeckOptions class]] &&
         [(MLNDeckOptions *)other mbglOptions] == self.mbglOptions;
}

- (NSUInteger)hash {
  return self.detailSourceIdentifier.hash ^ self.deckSourceLayerIdentifier.hash;
}

@end
