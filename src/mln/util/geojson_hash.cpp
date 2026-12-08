#include <mln/util/geojson_hash.hpp>

#include <bit>
#include <string_view>

namespace mln {
namespace util {

namespace {

uint64_t mix(uint64_t h, uint64_t v) {
    // splitmix64's finalizer over the running hash and the next word
    uint64_t z = h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2));
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

uint64_t mix(uint64_t h, double v) {
    return mix(h, std::bit_cast<uint64_t>(v == 0 ? 0.0 : v));
}

uint64_t mix(uint64_t h, std::string_view s) {
    h = mix(h, static_cast<uint64_t>(s.size()));
    uint64_t word = 0;
    std::size_t i = 0;
    for (const char c : s) {
        word = (word << 8) | static_cast<unsigned char>(c);
        if (++i % 8 == 0) h = mix(h, word), word = 0;
    }
    return i % 8 ? mix(h, word) : h;
}

struct Hasher {
    uint64_t h;

    void tag(uint64_t t) { h = mix(h, t); }

    void operator()(const mapbox::geometry::point<double>& p) { h = mix(mix(h, p.x), p.y); }
    template <class Points>
    void points(const Points& points) {
        h = mix(h, static_cast<uint64_t>(points.size()));
        for (const auto& p : points) (*this)(p);
    }
    template <class Parts>
    void parts(const Parts& parts) {
        h = mix(h, static_cast<uint64_t>(parts.size()));
        for (const auto& part : parts) (*this)(part);
    }
    void operator()(const mapbox::geometry::line_string<double>& g) { tag(2), points(g); }
    void operator()(const mapbox::geometry::multi_point<double>& g) { tag(3), points(g); }
    void operator()(const mapbox::geometry::linear_ring<double>& g) { tag(4), points(g); }
    void operator()(const mapbox::geometry::polygon<double>& g) { tag(5), parts(g); }
    void operator()(const mapbox::geometry::multi_line_string<double>& g) { tag(6), parts(g); }
    void operator()(const mapbox::geometry::multi_polygon<double>& g) { tag(7), parts(g); }
    void operator()(const mapbox::geometry::geometry_collection<double>& g) { tag(8), parts(g); }
    void operator()(const mapbox::geometry::empty&) { tag(9); }
    void operator()(const mapbox::geometry::geometry<double>& g) {
        tag(10 + g.which());
        g.match([&](const auto& alternative) { (*this)(alternative); });
    }

    void operator()(const mapbox::feature::null_value_t&) { tag(20); }
    void operator()(bool v) { tag(21), h = mix(h, static_cast<uint64_t>(v)); }
    void operator()(uint64_t v) { tag(22), h = mix(h, v); }
    void operator()(int64_t v) { tag(23), h = mix(h, static_cast<uint64_t>(v)); }
    void operator()(double v) { tag(24), h = mix(h, v); }
    void operator()(const std::string& v) { tag(25), h = mix(h, std::string_view(v)); }
    void operator()(const std::vector<mapbox::feature::value>& v) { tag(26), parts(v); }
    void operator()(const mapbox::feature::value& v) {
        v.match([&](const auto& alternative) { (*this)(alternative); });
    }
    void operator()(const mapbox::feature::property_map& properties) {
        tag(27);
        // Each entry hashed on its own and summed, so the map's order does not count
        uint64_t sum = 0;
        for (const auto& [key, value] : properties) {
            Hasher entry{mix(0, std::string_view(key))};
            entry(value);
            sum += entry.h;
        }
        h = mix(mix(h, static_cast<uint64_t>(properties.size())), sum);
    }
    void operator()(const mapbox::feature::identifier& id) {
        tag(30 + id.which());
        id.match([&](const mapbox::feature::null_value_t&) {},
                 [&](const std::string& s) { h = mix(h, std::string_view(s)); },
                 [&](const auto& n) { (*this)(n); });
    }
    void operator()(const mapbox::feature::feature<double>& f) {
        tag(40);
        (*this)(f.geometry);
        (*this)(f.properties);
        (*this)(f.id);
    }
    void operator()(const mapbox::feature::feature_collection<double>& c) { tag(41), parts(c); }
};

} // namespace

uint64_t hashGeoJSON(const GeoJSON& geoJSON) {
    Hasher hasher{0};
    hasher.tag(50 + geoJSON.which());
    geoJSON.match([&](const auto& alternative) { hasher(alternative); });
    return hasher.h;
}

} // namespace util
} // namespace mln
