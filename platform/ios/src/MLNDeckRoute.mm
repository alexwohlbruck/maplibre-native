#import "MLNDeckRoute_Private.h"

#include <vector>

@implementation MLNDeckRouteSpan

- (instancetype)initWithStart:(CLLocationDistance)start end:(CLLocationDistance)end {
  if (self = [super init]) {
    _start = start;
    _end = end;
  }
  return self;
}

- (BOOL)isEqual:(id)other {
  if (![other isKindOfClass:[MLNDeckRouteSpan class]]) return NO;
  MLNDeckRouteSpan *span = other;
  return span.start == self.start && span.end == self.end;
}

- (NSUInteger)hash {
  return @(self.start).hash ^ @(self.end).hash;
}

- (NSString *)description {
  return [NSString stringWithFormat:@"<%@: %p; %g-%g m>", NSStringFromClass([self class]),
                                    (void *)self, self.start, self.end];
}

@end

@implementation MLNDeckRoute {
  std::vector<CLLocationCoordinate2D> _coordinates;
}

- (instancetype)initWithCoordinates:(const CLLocationCoordinate2D *)coordinates
                              count:(NSUInteger)count {
  if (self = [super init]) {
    _coordinates.assign(coordinates, coordinates + count);
  }
  return self;
}

- (NSUInteger)coordinateCount {
  return _coordinates.size();
}

- (CLLocationCoordinate2D)coordinateAtIndex:(NSUInteger)index {
  return _coordinates.at(index);
}

- (id)copyWithZone:(NSZone *)zone {
  MLNDeckRoute *copy = [[[self class] allocWithZone:zone] initWithCoordinates:_coordinates.data()
                                                                        count:_coordinates.size()];
  copy.distances = self.distances;
  copy.offset = self.offset;
  copy.ridingSpans = self.ridingSpans;
  return copy;
}

- (mln::DeckRoute)mbglRoute {
  mln::DeckRoute route;
  route.line.reserve(_coordinates.size());
  for (const auto &c : _coordinates) route.line.emplace_back(c.latitude, c.longitude);
  for (NSNumber *distance in self.distances) route.distances.push_back(distance.doubleValue);
  route.offset = self.offset;
  for (MLNDeckRouteSpan *span in self.ridingSpans) route.rides.push_back({span.start, span.end});
  return route;
}

@end
