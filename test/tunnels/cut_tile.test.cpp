#include <mln/test/util.hpp>

#include <mln/tile/vector_mvt_tile_data.hpp>
#include <mln/tunnels/cut_tile.hpp>

#include <cstring>
#include <map>

using namespace mln;
using namespace mln::tunnels;

namespace {

// A vector tile written byte by byte, as the web's cut-tile.test.ts writes it
using Bytes = std::vector<uint8_t>;
using Property = std::variant<std::string, int64_t, double>;
using Properties = std::vector<std::pair<std::string, Property>>;

Bytes varint(uint64_t n) {
    Bytes out;
    for (; n >= 0x80; n /= 0x80) out.push_back(static_cast<uint8_t>((n % 0x80) | 0x80));
    out.push_back(static_cast<uint8_t>(n));
    return out;
}

Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const auto& part : parts) out.insert(out.end(), part.begin(), part.end());
    return out;
}

Bytes field(uint32_t n, uint32_t wire) {
    return varint(n * 8 + wire);
}

Bytes bytes(uint32_t n, const Bytes& b) {
    return cat({field(n, 2), varint(b.size()), b});
}

Bytes text(uint32_t n, const std::string& s) {
    return bytes(n, Bytes(s.begin(), s.end()));
}

Bytes value(const Property& v) {
    if (const auto* s = std::get_if<std::string>(&v)) return text(1, *s);
    if (const auto* i = std::get_if<int64_t>(&v)) return cat({field(4, 0), varint(static_cast<uint64_t>(*i))});
    Bytes d(8);
    const double number = std::get<double>(v);
    std::memcpy(d.data(), &number, 8);
    return cat({field(3, 1), d});
}

/// A layer whose features carry these properties, with a point geometry each
Bytes layer(const std::string& name, const std::vector<Properties>& features) {
    std::vector<std::string> keys;
    std::vector<Property> values;
    const auto index = [](auto& list, const auto& item) {
        const auto it = std::find(list.begin(), list.end(), item);
        if (it != list.end()) return static_cast<uint64_t>(it - list.begin());
        list.push_back(item);
        return static_cast<uint64_t>(list.size() - 1);
    };
    Bytes encoded;
    for (const auto& props : features) {
        Bytes tags;
        for (const auto& [k, v] : props) {
            tags = cat({tags, varint(index(keys, k)), varint(index(values, v))});
        }
        const auto feature = bytes(2, cat({bytes(2, tags), field(3, 0), {1}, bytes(4, {9, 2, 2})}));
        encoded = cat({encoded, feature});
    }
    Bytes out = cat({text(1, name), encoded});
    for (const auto& k : keys) out = cat({out, text(3, k)});
    for (const auto& v : values) out = cat({out, bytes(4, value(v))});
    // Native's reader wants the extent, which the web's test tile leaves out
    return cat({out, field(5, 0), varint(4096), field(15, 0), {2}});
}

VectorMVTTileData tile(std::initializer_list<Bytes> layers) {
    Bytes out;
    for (const auto& l : layers) out = cat({out, bytes(3, l)});
    return VectorMVTTileData(std::make_shared<const std::string>(out.begin(), out.end()));
}

std::map<std::string, Value> sorted(const PropertyMap& props) {
    return {props.begin(), props.end()};
}

const Properties cut{
    {"id", std::string("road:1,2")},
    {"kind", std::string("road")},
    {"at", int64_t{2}},
    {"open", int64_t{1}},
    {"left_edge", 3.5},
    {"right_edge", int64_t{4}},
    {"line", std::string("-808340000,352250000;-1000,0;-1000,0;-1000,0")},
    {"floor", std::string("2000,1990,1980,1980")},
    {"wall_left", std::string("2000,2010,2034,2034")},
    {"wall_right", std::string("2000,2012,2034,2034")},
    {"crown", 203.4},
    {"headroom", 4.6},
    {"base", int64_t{198}},
};

Properties with(Properties props, const std::string& key, const Property& v) {
    for (auto& [k, existing] : props) {
        if (k == key) existing = v;
    }
    return props;
}

} // namespace

TEST(TunnelCutTile, ReadsEachFeatureOfTheNamedLayerSkippingTheOthers) {
    const auto data = tile({layer("woods", {{{"kind", std::string("oak")}}}),
                            layer("tunnel_cuts",
                                  {{{"id", std::string("a")}, {"at", int64_t{3}}, {"crown", 12.5}},
                                   {{"id", std::string("b")}, {"at", int64_t{7}}, {"crown", 3.25}}})});
    const auto props = layerProperties(data, "tunnel_cuts");
    ASSERT_EQ(2u, props.size());
    EXPECT_EQ((std::map<std::string, Value>{{"id", std::string("a")}, {"at", int64_t{3}}, {"crown", 12.5}}),
              sorted(props[0]));
    EXPECT_EQ((std::map<std::string, Value>{{"id", std::string("b")}, {"at", int64_t{7}}, {"crown", 3.25}}),
              sorted(props[1]));
}

TEST(TunnelCutTile, IsEmptyWhereTheTileHasNoSuchLayer) {
    EXPECT_TRUE(layerProperties(tile({layer("woods", {{{"kind", std::string("oak")}}})}), "tunnel_cuts").empty());
    EXPECT_TRUE(layerProperties(tile({}), "tunnel_cuts").empty());
}

TEST(TunnelCutTile, TakesTheCutsThatHoldTogetherAndLeavesOutTheRest) {
    const auto data = tile(
        {layer("tunnel_cuts", {cut, with(with(cut, "id", std::string("broken")), "floor", std::string("1,2"))})});
    const auto cuts = readCuts(*data.getLayer("tunnel_cuts"));
    ASSERT_EQ(1u, cuts.size());
    EXPECT_EQ("road:1,2", cuts[0].key);
    EXPECT_EQ((std::vector<double>{200, 199, 198, 198}), cuts[0].cut.floor);
}

// The road beds riding along are read with P5; they are not cuts
TEST(TunnelCutTile, LeavesTheRoadBedsOutOfTheCuts) {
    const Properties bed{
        {"id", std::string("bed:1:0")},
        {"kind", std::string("bed")},
        {"left_edge", 5.5},
        {"right_edge", 5.5},
        {"line", std::string("-808340000,352250000;-1000,0;-1000,0")},
        {"floor", std::string("175,174,173")},
    };
    const auto data = tile(
        {layer("tunnel_cuts", {bed, with(with(bed, "id", std::string("broken")), "floor", std::string("1"))})});
    EXPECT_TRUE(readCuts(*data.getLayer("tunnel_cuts")).empty());
}
