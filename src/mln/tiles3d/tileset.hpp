#pragma once

#include <mln/tiles3d/geodesy.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace tiles3d {

/// A tile's bounding volume as an oriented box in ECEF; regions and spheres are boxed when read.
struct Box {
    Vec3 centre{};
    std::array<Vec3, 3> halfAxes{};

    double distanceTo(const Vec3& point) const;
    std::array<Vec3, 8> corners() const;
    double largestHalfAxis() const;
};

struct MeshContent;

struct Tile : std::enable_shared_from_this<Tile> {
    enum class Content : uint8_t { None, Mesh, Tileset };
    enum class State : uint8_t { Unloaded, Loading, Ready, Failed };

    Box volume;
    double geometricError = 0;
    bool replace = true;
    Mat4 transform = identity();
    Content content = Content::None;
    std::string url;
    int depth = 0;
    Tile* parent = nullptr;
    std::vector<std::shared_ptr<Tile>> children;

    State state = State::Unloaded;
    std::shared_ptr<const MeshContent> mesh;
    uint64_t lastUsed = 0;
    /// A tileset tile's children came from its own content, and go when it is unloaded.
    bool externalChildren = false;
};

/// The rules for turning a tileset's URIs into requests, kept across every tileset of one source.
class UrlRules {
public:
    explicit UrlRules(std::string rootUrl);

    /// `ref` against the tileset at `base`, sent back through the proxy beside the root and given the session: the
    /// first one a link carried, which only the root's links do.
    std::string resolve(const std::string& base, const std::string& ref);
    /// `url` as it is requested now: after a renewal, with the fresh session in place of whatever it carries, since
    /// the links read before still name the expired one.
    std::string sign(const std::string& url) const;
    /// A fresh session from the root, for every later request
    void renew(std::string session);
    const std::string& root() const { return rootUrl; }
    const std::optional<std::string>& session() const { return session_; }

private:
    std::string rootUrl;
    std::string proxyBase;
    std::optional<std::string> session_;
    bool renewed = false;
};

/// The tileset JSON at `url`, its tiles under `parent`'s transform. Throws `std::runtime_error` on malformed JSON.
std::shared_ptr<Tile> parseTileset(std::string_view json, const std::string& url, UrlRules&, const Tile* parent);

std::string_view pathOf(std::string_view url);

} // namespace tiles3d
} // namespace mln
