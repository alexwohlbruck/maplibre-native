#import <Foundation/Foundation.h>

#import "MLNFoundation.h"
#import "MLNTypes.h"

NS_ASSUME_NONNULL_BEGIN

/**
 How a map view draws bridges as the 3D decks Barrelman bakes into a detail
 source's tiles (requested with `decks=1`). Set ``MLNMapView/decks`` to turn
 them on, and `nil` to turn them off. The decks draw only while the style has
 terrain; while they stand in for the flat bridge layers, the map mutes those.
 */
MLN_EXPORT
@interface MLNDeckOptions : NSObject <NSCopying>

/** The identifier of the vector source whose tiles carry the deck pieces. */
@property (nonatomic, copy) NSString *detailSourceIdentifier;

/** The source layer listing the decks. The default is `bridge_decks`. */
@property (nonatomic, copy) NSString *deckSourceLayerIdentifier;

/** The layer the decks are drawn under. `nil` or missing: the layer the style's `parchment:object-anchor`
 * metadata names, or the first symbol layer without it. */
@property (nonatomic, copy, nullable) NSString *beforeLayerIdentifier;

/** When `NO`, the decks still mute the flat bridges they cover but draw nothing. The default is
 * `YES`. */
@property (nonatomic) BOOL drawn;

/** Below `1` the decks draw see-through. The default is `1`. */
@property (nonatomic) CGFloat opacity;

/** Whether the map draws lane-level roads, which the decks' street-zoom paint matches. The default
 * is `YES`. */
@property (nonatomic) BOOL drawsHDRoads;

/**
 Deck colours by material name (`surface`, `concrete`, `parapet`, …), each
 replacing the style's `parchment:deck-palette` colour. `nil` uses the style's.
 */
@property (nonatomic, copy, nullable) NSDictionary<NSString *, MLNColor *> *palette;

- (instancetype)initWithDetailSourceIdentifier:(NSString *)detailSourceIdentifier;

@end

NS_ASSUME_NONNULL_END
