#include <mln/vehicle/vehicle_models.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>

namespace mln {
namespace vehicle {

namespace {

using Vec3 = std::array<double, 3>;
/// A side-plane point: y forward, z up.
using Profile = std::vector<std::array<double, 2>>;
using Tris = std::vector<Vec3>;

constexpr double pi = std::numbers::pi;
constexpr double meanEarthCircumference = 2 * pi * 6371008.8;
constexpr double equatorCircumference = 40075016.686;

constexpr Vec3 tire{0.05, 0.05, 0.055};
constexpr Vec3 trim{0.11, 0.115, 0.12};
constexpr Vec3 glass{0.06, 0.09, 0.13};
constexpr Vec3 headlight{1, 0.95, 0.8};
constexpr Vec3 taillight{0.75, 0.04, 0.03};
constexpr Vec3 skin{0.62, 0.42, 0.3};
constexpr Vec3 paintWhite{1, 1, 1};

Vec3 normal(const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 u{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const Vec3 v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const Vec3 n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double len = std::hypot(n[0], n[1], n[2]);
    if (len == 0) len = 1;
    return {n[0] / len, n[1] / len, n[2] / len};
}

class Builder {
public:
    Tris& part(const Vec3& color, bool paint = false) {
        parts.push_back({{}, color, paint});
        return parts.back().tris;
    }

    /// Every part is convex, so each face is turned to point away from its part's centre.
    std::vector<float> build() const {
        std::size_t total = 0;
        for (const auto& p : parts) total += p.tris.size();
        std::vector<float> out;
        out.reserve(total * vertexFloats);
        for (const auto& [tris, color, paint] : parts) {
            Vec3 centre{0, 0, 0};
            for (const auto& v : tris) {
                for (int c = 0; c < 3; c++) centre[c] += v[c] / static_cast<double>(tris.size());
            }
            for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
                Vec3 a = tris[i], b = tris[i + 1], c = tris[i + 2];
                Vec3 n = normal(a, b, c);
                Vec3 mid{};
                for (int k = 0; k < 3; k++) mid[k] = (a[k] + b[k] + c[k]) / 3 - centre[k];
                if (n[0] * mid[0] + n[1] * mid[1] + n[2] * mid[2] < 0) {
                    std::swap(b, c);
                    n = {-n[0], -n[1], -n[2]};
                }
                for (const auto* v : {&a, &b, &c}) {
                    for (const double x : *v) out.push_back(static_cast<float>(x));
                    for (const double x : n) out.push_back(static_cast<float>(x));
                    for (const double x : color) out.push_back(static_cast<float>(x));
                    out.push_back(paint ? 1.0f : 0.0f);
                }
            }
        }
        return out;
    }

private:
    struct Part {
        Tris tris;
        Vec3 color;
        bool paint;
    };
    std::vector<Part> parts;
};

void quad(Tris& t, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    t.insert(t.end(), {a, b, c, a, c, d});
}

void fan(Tris& t, const std::vector<Vec3>& ring) {
    Vec3 centre{0, 0, 0};
    for (int k = 0; k < 3; k++) {
        double sum = 0;
        for (const auto& p : ring) sum += p[k];
        centre[k] = sum / static_cast<double>(ring.size());
    }
    for (std::size_t i = 0; i < ring.size(); i++) t.insert(t.end(), {centre, ring[i], ring[(i + 1) % ring.size()]});
}

using Edge = std::function<double(double)>;

void span(Tris& t, const Profile& profile, const Edge& x0, const Edge& x1) {
    std::vector<Vec3> left, right;
    for (const auto& [y, z] : profile) {
        left.push_back({x0(z), y, z});
        right.push_back({x1(z), y, z});
    }
    for (std::size_t i = 0; i < profile.size(); i++) {
        const std::size_t j = (i + 1) % profile.size();
        quad(t, left[i], left[j], right[j], right[i]);
    }
    fan(t, left);
    fan(t, right);
}

/// A convex side profile extruded across the width, narrowing with height as `halfWidth(z)` says.
void prism(Tris& t, const Profile& profile, const Edge& halfWidth) {
    span(t, profile, [&](double z) { return -halfWidth(z); }, halfWidth);
}

void box(Tris& t, const Vec3& from, const Vec3& to) {
    const auto [x0, y0, z0] = from;
    const auto [x1, y1, z1] = to;
    span(t, {{y0, z0}, {y1, z0}, {y1, z1}, {y0, z1}}, [=](double) { return x0; }, [=](double) { return x1; });
}

/// A wheel: a cylinder on the x axis.
void wheel(Tris& t, double y, double radius, double x0, double x1, int sides = 12) {
    const auto ring = [&](double x) {
        std::vector<Vec3> out;
        for (int i = 0; i < sides; i++) {
            const double a = (static_cast<double>(i) / sides) * pi * 2;
            out.push_back({x, y + std::cos(a) * radius, radius + std::sin(a) * radius});
        }
        return out;
    };
    const auto a = ring(x0), b = ring(x1);
    for (int i = 0; i < sides; i++) quad(t, a[i], a[(i + 1) % sides], b[(i + 1) % sides], b[i]);
    fan(t, a);
    fan(t, b);
}

/// A square tube from `a` to `b`, `r` from its axis.
void beam(Tris& t, const Vec3& a, const Vec3& b, double r) {
    const Vec3 d{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    double len = std::hypot(d[0], d[1], d[2]);
    if (len == 0) len = 1;
    const Vec3 axis{d[0] / len, d[1] / len, d[2] / len};
    const Vec3 helper = std::abs(axis[2]) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 u = normal({0, 0, 0}, axis, helper);
    const Vec3 w = normal({0, 0, 0}, axis, u);
    const auto corner = [&](const Vec3& p, double su, double sw) {
        Vec3 out{};
        for (int k = 0; k < 3; k++) out[k] = p[k] + (u[k] * su + w[k] * sw) * r;
        return out;
    };
    constexpr std::array<std::array<double, 2>, 4> signs{{{1, 1}, {-1, 1}, {-1, -1}, {1, -1}}};
    std::vector<Vec3> ra, rb;
    for (const auto& [su, sw] : signs) {
        ra.push_back(corner(a, su, sw));
        rb.push_back(corner(b, su, sw));
    }
    for (int i = 0; i < 4; i++) quad(t, ra[i], ra[(i + 1) % 4], rb[(i + 1) % 4], rb[i]);
    fan(t, ra);
    fan(t, rb);
}

struct CarSpec {
    double length;
    double width;
    double wheelBase;
    double wheelRadius;
    /// The painted lower body's side profile.
    Profile body;
    /// The glasshouse's profile, and how far in its sides lean at the roofline.
    Profile cabin;
    double tumblehome;
    /// Where the cabin's roof runs, front to back, and its height.
    std::array<double, 3> roof;
    std::optional<std::array<double, 2>> bed;
};

double maxZ(const Profile& profile) {
    double out = -INFINITY;
    for (const auto& p : profile) out = std::max(out, p[1]);
    return out;
}

double minZ(const Profile& profile) {
    double out = INFINITY;
    for (const auto& p : profile) out = std::min(out, p[1]);
    return out;
}

std::vector<float> car(const CarSpec& spec) {
    Builder b;
    const double half = spec.width / 2;
    const double r = spec.wheelRadius;
    box(b.part(trim), {-half + 0.12, -spec.length / 2 + 0.35, r * 0.55}, {half - 0.12, spec.length / 2 - 0.35, r * 1.2});
    prism(b.part(paintWhite, true), spec.body, [=](double) { return half; });
    const double cabinBase = minZ(spec.cabin);
    const double cabinTop = maxZ(spec.cabin);
    const auto lean = [&](double z) {
        return half - 0.05 - (spec.tumblehome * (z - cabinBase)) / (cabinTop - cabinBase);
    };
    prism(b.part(glass), spec.cabin, lean);
    const auto [roofFront, roofBack, roofZ] = spec.roof;
    const double roofHalf = lean(cabinTop) - 0.02;
    box(b.part(paintWhite, true), {-roofHalf, roofBack, roofZ - 0.02}, {roofHalf, roofFront, roofZ + 0.06});
    if (spec.bed) {
        const auto [front, back] = *spec.bed;
        const double top = maxZ(spec.body);
        box(b.part(trim), {-half + 0.1, back + 0.1, top - 0.02}, {half - 0.1, front - 0.05, top + 0.01});
        for (const double side : {-1.0, 1.0}) {
            box(b.part(paintWhite, true),
                {side < 0 ? -half : half - 0.09, back, top},
                {side < 0 ? -half + 0.09 : half, front, top + 0.12});
        }
        box(b.part(paintWhite, true), {-half, back, top}, {half, back + 0.09, top + 0.12});
    }
    for (const double y : {spec.wheelBase / 2, -spec.wheelBase / 2}) {
        for (const double side : {-1.0, 1.0}) wheel(b.part(tire), y, r, side * (half - 0.2), side * (half + 0.02));
    }
    const double nose = spec.length / 2;
    double lampZ = -INFINITY, tailZ = -INFINITY;
    for (const auto& [y, z] : spec.body) {
        if (y > nose - 0.3) lampZ = std::max(lampZ, z);
        if (y < -nose + 0.3) tailZ = std::max(tailZ, z);
    }
    lampZ -= 0.12;
    tailZ -= 0.14;
    for (const double side : {-1.0, 1.0}) {
        const double x0 = side < 0 ? -half + 0.08 : half - 0.42;
        const double x1 = side < 0 ? -half + 0.42 : half - 0.08;
        box(b.part(headlight), {x0, nose - 0.12, lampZ - 0.1}, {x1, nose + 0.01, lampZ});
        box(b.part(taillight), {x0, -nose - 0.01, tailZ - 0.12}, {x1, -nose + 0.1, tailZ});
    }
    return b.build();
}

std::vector<float> bike() {
    Builder b;
    const double r = 0.34;
    const Vec3 rear{0, -0.52, r};
    const Vec3 front{0, 0.52, r};
    for (const auto& hub : {rear, front}) {
        std::vector<Vec3> rim;
        for (int i = 0; i < 16; i++) {
            const double a = (i / 16.0) * pi * 2;
            rim.push_back({0, hub[1] + std::cos(a) * (r - 0.032), r + std::sin(a) * (r - 0.032)});
        }
        for (std::size_t i = 0; i < rim.size(); i++) beam(b.part(tire), rim[i], rim[(i + 1) % rim.size()], 0.032);
        beam(b.part(trim), {-0.04, hub[1], r}, {0.04, hub[1], r}, 0.04);
    }
    const Vec3 crank{0, -0.04, 0.3};
    const Vec3 seat{0, -0.2, 0.86};
    const Vec3 head{0, 0.36, 0.86};
    for (const auto& [a, c] : std::array<std::pair<Vec3, Vec3>, 6>{
             {{crank, seat}, {crank, head}, {seat, head}, {crank, rear}, {seat, rear}, {head, front}}}) {
        beam(b.part(paintWhite, true), a, c, 0.025);
    }
    beam(b.part(trim), {-0.26, 0.4, 0.96}, {0.26, 0.4, 0.96}, 0.02);
    beam(b.part(trim), head, {0, 0.4, 0.96}, 0.022);
    box(b.part(trim), {-0.07, -0.33, 0.88}, {0.07, -0.12, 0.93});
    const Vec3 hip{0, -0.2, 1.0};
    const Vec3 shoulder{0, 0.18, 1.42};
    beam(b.part(paintWhite, true), hip, shoulder, 0.14);
    box(b.part(trim), {-0.11, 0.2, 1.5}, {0.11, 0.44, 1.7});
    for (const double side : {-1.0, 1.0}) {
        beam(b.part(paintWhite, true), {side * 0.17, 0.2, 1.4}, {side * 0.24, 0.4, 0.98}, 0.045);
        beam(b.part(trim), {side * 0.09, -0.18, 0.98}, {side * 0.12, 0.12, 0.66}, 0.06);
        beam(b.part(skin), {side * 0.12, 0.12, 0.66}, {side * 0.11, -0.04, 0.3}, 0.045);
    }
    return b.build();
}

const CarSpec& specOf(VehicleModel model) {
    static const CarSpec hatchback{
        .length = 4.0,
        .width = 1.76,
        .wheelBase = 2.5,
        .wheelRadius = 0.32,
        .body = {{-2.0, 0.28}, {2.0, 0.28}, {2.02, 0.62}, {1.8, 0.86}, {0.8, 0.96}, {-1.94, 0.98}, {-2.03, 0.62}},
        .cabin = {{0.85, 0.94}, {0.05, 1.44}, {-1.55, 1.46}, {-1.95, 0.96}},
        .tumblehome = 0.16,
        .roof = {0.02, -1.55, 1.44},
        .bed = std::nullopt,
    };
    static const CarSpec suv{
        .length = 4.6,
        .width = 1.9,
        .wheelBase = 2.8,
        .wheelRadius = 0.38,
        .body = {{-2.28, 0.36}, {2.28, 0.36}, {2.32, 0.78}, {2.1, 1.04}, {1.05, 1.14}, {-2.25, 1.14}, {-2.32, 0.78}},
        .cabin = {{1.1, 1.12}, {0.35, 1.68}, {-2.05, 1.7}, {-2.24, 1.14}},
        .tumblehome = 0.12,
        .roof = {0.3, -2.05, 1.69},
        .bed = std::nullopt,
    };
    static const CarSpec pickup{
        .length = 5.3,
        .width = 2.0,
        .wheelBase = 3.4,
        .wheelRadius = 0.4,
        .body = {{-2.62, 0.4}, {2.62, 0.4}, {2.66, 0.86}, {2.45, 1.1}, {1.2, 1.18}, {-2.62, 1.18}, {-2.66, 0.86}},
        .cabin = {{1.25, 1.16}, {0.55, 1.78}, {-0.75, 1.8}, {-0.88, 1.18}},
        .tumblehome = 0.1,
        .roof = {0.5, -0.75, 1.79},
        .bed = std::array<double, 2>{-0.95, -2.64},
    };
    switch (model) {
        case VehicleModel::Suv:
            return suv;
        case VehicleModel::Pickup:
            return pickup;
        default:
            return hatchback;
    }
}

VehicleMesh make(VehicleModel model) {
    VehicleMesh mesh;
    if (model == VehicleModel::Bike) {
        mesh.vertices = bike();
        mesh.length = 1.72;
        mesh.width = 0.6;
    } else {
        const auto& spec = specOf(model);
        mesh.vertices = car(spec);
        mesh.length = spec.length;
        mesh.width = spec.width;
    }
    mesh.count = mesh.vertices.size() / vertexFloats;
    return mesh;
}

/// On-screen length a model aims for, in CSS pixels.
double targetPixels(VehicleModel model) {
    switch (model) {
        case VehicleModel::Suv:
            return 68;
        case VehicleModel::Pickup:
            return 72;
        case VehicleModel::Bike:
            return 56;
        default:
            return 64;
    }
}

} // namespace

const VehicleMesh& vehicleMesh(VehicleModel model) {
    static const std::array<VehicleMesh, 4> meshes{
        make(VehicleModel::Hatchback), make(VehicleModel::Suv), make(VehicleModel::Pickup), make(VehicleModel::Bike)};
    return meshes[static_cast<std::size_t>(model)];
}

double vehicleScale(VehicleModel model, double length, double zoom, double lat) {
    constexpr double maxExaggeration = 10;
    const double metresPerPixel = (equatorCircumference * std::cos((lat * pi) / 180)) / (512 * std::exp2(zoom));
    const double wanted = (targetPixels(model) * metresPerPixel) / length;
    return std::min(maxExaggeration, std::max(1.0, wanted));
}

double srgbToLinear(double c) {
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double perMetre(double lat) {
    return 1 / (meanEarthCircumference * std::cos((lat * pi) / 180));
}

} // namespace vehicle
} // namespace mln
