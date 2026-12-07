#import "MLNGlobeSkyOptions_Private.h"

#include <chrono>
#include <cmath>
#include <optional>

@implementation MLNGlobeSkyOptions

- (instancetype)initWithMBGLOptions:(const mln::GlobeSkyOptions &)options {
  if (self = [super init]) {
    _satellite = options.satellite;
    _hidden = options.hidden;
    _lighting = options.lighting;
    _clouds = options.clouds;
    if (options.time) {
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                          options.time->time_since_epoch())
                          .count();
      _date = [NSDate dateWithTimeIntervalSince1970:static_cast<double>(ms) / 1000.0];
    }
  }
  return self;
}

- (mln::GlobeSkyOptions)mbglOptions {
  std::optional<std::chrono::system_clock::time_point> time;
  if (self.date) {
    time = std::chrono::system_clock::time_point(std::chrono::milliseconds(
        static_cast<int64_t>(std::llround(self.date.timeIntervalSince1970 * 1000.0))));
  }
  return {.satellite = static_cast<bool>(self.satellite),
          .hidden = static_cast<bool>(self.hidden),
          .lighting = static_cast<bool>(self.lighting),
          .clouds = static_cast<bool>(self.clouds),
          .time = time};
}

- (id)copyWithZone:(nullable NSZone *)zone {
  MLNGlobeSkyOptions *copy = [[[self class] allocWithZone:zone] init];
  copy.satellite = self.satellite;
  copy.hidden = self.hidden;
  copy.lighting = self.lighting;
  copy.clouds = self.clouds;
  copy.date = self.date;
  return copy;
}

- (BOOL)isEqual:(id)other {
  if (![other isKindOfClass:[MLNGlobeSkyOptions class]]) return NO;
  MLNGlobeSkyOptions *options = other;
  return self.satellite == options.satellite && self.hidden == options.hidden &&
         self.lighting == options.lighting && self.clouds == options.clouds &&
         (self.date == options.date || [self.date isEqualToDate:options.date]);
}

- (NSUInteger)hash {
  return (self.satellite ? 1 : 0) | (self.hidden ? 2 : 0) | (self.lighting ? 4 : 0) |
         (self.clouds ? 8 : 0) | self.date.hash;
}

@end
