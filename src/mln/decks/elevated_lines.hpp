#pragma once

#include <set>
#include <string>

namespace mln {
namespace style {
class Layer;
class Style;
} // namespace style

namespace decks {

/// Barrelman's overlay lines, raised onto the decks and sunk into the tunnels while the decks are on (the web's
/// `elevated-lines.ts` and `elevateLines`): its cycling ways and transit ribbons, and a trip's own line (metadata
/// `parchment:band: route`) so its order over them holds, take their tiles' `elevation` profile; the stations on the
/// ribbons stand at their height.

struct LayerKind {
    std::string id;
    std::string type;
    std::string source;
    std::string sourceLayer;
    bool routeBand = false;
};

bool elevatesLine(const LayerKind&);
/// A ribbon keeps its width and its place beside the others however far the map tilts.
bool holdsWidth(const LayerKind&);
/// The dimmed copy a ribbon draws over whatever hides it: it must not be hidden itself.
bool seesThrough(const LayerKind&);
bool raisesSymbol(const LayerKind&);

LayerKind kindOf(const style::Layer&);

/// Raises the overlay lines and stations of `style` while `active`, and puts back the ones it raised once not;
/// `raised` holds the layers it changed.
void elevateLines(style::Style&, bool active, std::set<std::string>& raised);

} // namespace decks
} // namespace mln
