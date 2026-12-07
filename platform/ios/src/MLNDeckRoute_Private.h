#import "MLNDeckRoute.h"

#include <mln/map/decks.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNDeckRoute (Private)

- (mln::DeckRoute)mbglRoute;

@end

NS_ASSUME_NONNULL_END
