#import "MLNDeckOptions.h"

#include <mln/map/decks.hpp>

NS_ASSUME_NONNULL_BEGIN

@interface MLNDeckOptions (Private)

- (instancetype)initWithMBGLOptions:(const mln::DeckOptions &)options;
- (mln::DeckOptions)mbglOptions;

@end

NS_ASSUME_NONNULL_END
