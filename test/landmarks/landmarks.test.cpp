#include <mln/test/util.hpp>
#include <mln/test/map_adapter.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/stub_geometry_tile_feature.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/landmarks/landmarks.hpp>
#include <mln/map/map_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/util/monotonic_timer.hpp>
#include <mln/test/stub_map_observer.hpp>
#include <mln/renderer/renderer.hpp>

#include <protozero/pbf_writer.hpp>

#include <cmath>
#include <filesystem>

using namespace mln;
using namespace mln::landmarks;

namespace {

// The web app's own landmark code run on the render tests' models (scripts/parchment/landmark-web-values.ts).
const JSDocument& webValues() {
    static const auto document = [] {
        auto parsed = std::make_unique<JSDocument>();
        parsed->Parse<0>(util::read_file("test/fixtures/landmarks/web-values.json").c_str());
        return parsed;
    }();
    return *document;
}

objects::GlbModel modelOf(const std::string& file) {
    return objects::parseGlb(util::read_file("metrics/integration/models/landmarks/" + file), true);
}

Landmark placed(const std::string& file) {
    Landmark l;
    l.id = file;
    l.model = file;
    l.lng = -73.98;
    l.lat = 40.75;
    l.bearing = 29;
    l.scale = 1;
    return l;
}

std::vector<Ring> square(double half) {
    const double k = std::cos(40.75 * M_PI / 180) * 111320;
    Ring ring;
    for (const auto& [dx, dy] : std::vector<std::array<double, 2>>{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}) {
        ring.push_back({-73.98 + dx * half / k, 40.75 + dy * half / 110574});
    }
    return {ring};
}

struct TilePlacement {
    std::string id;
    std::string model;
    std::optional<std::string> attribution;
    double lng;
    double lat;
    std::optional<std::string> replaces = std::nullopt;
};

std::array<double, 2> worldTile(double lng, double lat, int z) {
    const double n = std::pow(2, z);
    const double y = std::log(std::tan(M_PI / 4 + lat * M_PI / 360));
    return {(lng + 180) / 360 * n, (1 - y / M_PI) / 2 * n};
}

/// A `landmarks` tile as Barrelman writes it: a point per placement, string properties.
std::string landmarkTile(const std::vector<TilePlacement>& placements, int z, int x, int y) {
    std::vector<std::string> values;
    const auto valueIndex = [&](const std::string& v) -> uint32_t {
        const auto it = std::ranges::find(values, v);
        if (it != values.end()) return static_cast<uint32_t>(it - values.begin());
        values.push_back(v);
        return static_cast<uint32_t>(values.size() - 1);
    };
    const std::vector<std::string> keys{"id", "model", "attribution", "replaces"};
    std::string data;
    protozero::pbf_writer tile(data);
    protozero::pbf_writer layer(tile, 3);
    layer.add_uint32(15, 2);
    layer.add_string(1, "landmarks");
    uint64_t fid = 1;
    for (const auto& p : placements) {
        const auto at = worldTile(p.lng, p.lat, z);
        protozero::pbf_writer feature(layer, 2);
        feature.add_uint64(1, fid++);
        std::vector<uint32_t> tags{0, valueIndex(p.id), 1, valueIndex(p.model)};
        if (p.attribution) tags.insert(tags.end(), {2, valueIndex(*p.attribution)});
        if (p.replaces) tags.insert(tags.end(), {3, valueIndex(*p.replaces)});
        feature.add_packed_uint32(2, tags.begin(), tags.end());
        feature.add_enum(3, 1);
        const auto px = static_cast<int32_t>(std::lround((at[0] - x) * 4096));
        const auto py = static_cast<int32_t>(std::lround((at[1] - y) * 4096));
        const std::vector<uint32_t> geometry{9, protozero::encode_zigzag32(px), protozero::encode_zigzag32(py)};
        feature.add_packed_uint32(4, geometry.begin(), geometry.end());
    }
    for (const auto& key : keys) layer.add_string(3, key);
    for (const auto& value : values) {
        protozero::pbf_writer v(layer, 4);
        v.add_string(1, value);
    }
    layer.add_uint32(5, 4096);
    return data;
}

class CreditObserver : public MapObserver {
public:
    void onLandmarkCreditsChanged(const std::vector<std::string>& credits) override { reported.push_back(credits); }
    std::vector<std::vector<std::string>> reported;
};

/// A thread's scheduler that is not a RunLoop, as the render thread's is on Android (the MapRenderer): it hands its
/// tasks to the loop, but anything that takes it for a RunLoop breaks.
class ForwardingScheduler final : public Scheduler {
public:
    explicit ForwardingScheduler(util::RunLoop& loop_)
        : loop(loop_) {}
    void schedule(std::function<void()>&& fn) override { loop.schedule(std::move(fn)); }
    void schedule(const util::SimpleIdentity tag, std::function<void()>&& fn) override {
        loop.schedule(tag, std::move(fn));
    }
    mapbox::base::WeakPtr<Scheduler> makeWeakPtr() override { return weakFactory.makeWeakPtr(); }
    void waitForEmpty(const util::SimpleIdentity tag) override { loop.waitForEmpty(tag); }

private:
    util::RunLoop& loop;
    mapbox::base::WeakPtrFactory<Scheduler> weakFactory{this};
};

/// A map over one landmark placement, its model served from the render tests' models once `serve` is set.
struct OnePlacement {
    static constexpr double lng = -73.9755;
    static constexpr double lat = 40.7516;
    static constexpr const char* model = "chrysler-building-low.e68a3b5bf6c1.glb";

    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>();
    StubMapObserver observer;
    HeadlessFrontend frontend{1};
    MapAdapter map{frontend,
                   observer,
                   fileSource,
                   MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize()).withPixelRatio(1)};
    bool serve = true;
    int modelRequests = 0;

    OnePlacement() {
        const auto home = worldTile(lng, lat, 14);
        fileSource->response = [this, home](const Resource& resource) -> std::optional<Response> {
            Response response;
            if (resource.kind != Resource::Kind::Unknown) {
                const auto& t = *resource.tileData;
                if (t.z == 14 && t.x == static_cast<int>(home[0]) && t.y == static_cast<int>(home[1])) {
                    response.data = std::make_shared<std::string>(
                        landmarkTile({{"one", model, std::nullopt, lng, lat, "way/123 way/456"}}, t.z, t.x, t.y));
                } else {
                    response.noContent = true;
                }
                return response;
            }
            modelRequests++;
            if (!serve) return std::nullopt;
            response.data = std::make_shared<std::string>(
                util::read_file(std::string("metrics/integration/models/landmarks/") + model));
            return response;
        };
        map.getStyle().loadJSON(R"({
          "version": 8,
          "sources": {"landmarks": {"type": "vector", "tiles": ["http://tiles/landmarks/{z}/{x}/{y}.mvt"], "maxzoom": 14}},
          "layers": [
            {"id": "background", "type": "background", "paint": {"background-color": "#ffffff"}},
            {"id": "buildings", "type": "fill-extrusion", "source": "landmarks", "source-layer": "buildings_3d"}
          ]
        })");
        map.jumpTo(CameraOptions().withCenter(LatLng{lat, lng}).withZoom(16.5));
    }

    void showLandmarks() {
        LandmarkOptions options;
        options.modelURL = "http://models/{file}";
        options.reducedMotion = true;
        map.setLandmarks(options);
    }

    bool replaced(const std::string& ref = "way/123") {
        const auto state = frontend.getRenderer()->getFeatureState("landmarks", "buildings_3d", ref);
        return state.find("replaced") != state.end();
    }
};

} // namespace

TEST(Landmark, CreditList) {
    const auto credited = [](std::string id, std::optional<std::string> attribution) {
        Landmark l;
        l.id = std::move(id);
        l.attribution = std::move(attribution);
        return l;
    };
    const auto a = credited("a", "Open Landmarks; © OpenStreetMap contributors, ODbL-1.0");
    const auto b = credited("b", "\"Lady Liberty\" by Anna M, CC-BY-4.0");
    const auto c = credited("c", std::nullopt);
    const auto d = credited("d", "Open Landmarks; © OpenStreetMap contributors, ODbL-1.0");
    const std::vector<std::string> expected{"\"Lady Liberty\" by Anna M, CC-BY-4.0",
                                            "Open Landmarks; © OpenStreetMap contributors, ODbL-1.0"};
    EXPECT_EQ(expected, creditList({&a, &b, &c, &d}));
    EXPECT_EQ(expected, creditList({&d, &c, &b, &a}));
    EXPECT_TRUE(creditList({&c}).empty());
    EXPECT_TRUE(creditList({}).empty());
}

TEST(Landmark, CreditsTheModelsDrawn) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    CreditObserver observer;
    HeadlessFrontend frontend{1};
    MapAdapter map(frontend,
                   observer,
                   fileSource,
                   MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize()).withPixelRatio(1));

    const double lng = -73.9755, lat = 40.7516;
    const std::string chrysler = "chrysler-building-low.e68a3b5bf6c1.glb";
    const std::string empireFile = "empire-state-building-low.a9d1376ae056.glb";
    const std::vector<TilePlacement> placements{
        {"one", chrysler, "Zed, CC-BY-4.0", lng - 0.0004, lat},
        {"two", empireFile, "Ann, CC-BY-4.0", lng + 0.0004, lat},
        {"three", chrysler, "Zed, CC-BY-4.0", lng, lat + 0.0004},
        {"four", empireFile, std::nullopt, lng, lat - 0.0004},
    };
    const auto home = worldTile(lng, lat, 14);
    fileSource->tileResponse = [&](const Resource& resource) {
        Response response;
        const auto& t = *resource.tileData;
        if (t.z == 14 && t.x == static_cast<int>(home[0]) && t.y == static_cast<int>(home[1])) {
            response.data = std::make_shared<std::string>(landmarkTile(placements, t.z, t.x, t.y));
        } else {
            response.noContent = true;
        }
        return response;
    };
    fileSource->response = [&](const Resource& resource) -> std::optional<Response> {
        if (resource.kind != Resource::Kind::Unknown) return fileSource->tileResponse(resource);
        Response response;
        const auto file = resource.url.substr(resource.url.rfind('/') + 1);
        response.data = std::make_shared<std::string>(util::read_file("metrics/integration/models/landmarks/" + file));
        return response;
    };

    map.getStyle().loadJSON(R"({
      "version": 8,
      "sources": {"landmarks": {"type": "vector", "tiles": ["http://tiles/landmarks/{z}/{x}/{y}.mvt"], "maxzoom": 14}},
      "layers": [{"id": "background", "type": "background", "paint": {"background-color": "#ffffff"}}]
    })");
    map.jumpTo(CameraOptions().withCenter(LatLng{lat, lng}).withZoom(16.5));
    LandmarkOptions options;
    options.modelURL = "http://models/{file}";
    options.reducedMotion = true;
    map.setLandmarks(options);
    frontend.render(map);

    const std::vector<std::string> expected{"Ann, CC-BY-4.0", "Zed, CC-BY-4.0"};
    EXPECT_EQ(expected, map.getLandmarkCredits());
    ASSERT_FALSE(observer.reported.empty());
    EXPECT_EQ(expected, observer.reported.back());

    map.setLandmarks(std::nullopt);
    frontend.render(map);
    EXPECT_TRUE(map.getLandmarkCredits().empty());
    EXPECT_TRUE(observer.reported.back().empty());
}

TEST(Landmark, ParsesAPlacementAsBarrelmanWritesIt) {
    const StubGeometryTileFeature feature{PropertyMap{
        {"id", std::string("nyc-chrysler")},
        {"name", std::string("Chrysler Building")},
        {"model", std::string("chrysler-building-low.e68a3b5bf6c1.glb")},
        {"bearing", 29.0},
        {"scale", 1.0},
        {"elevation", -4.5},
        {"minzoom", 13.0},
        {"detail", std::string("chrysler-building-detail.0123456789ab.glb")},
        {"detailzoom", 17.0},
        {"entrances", std::string("[[1,0,2],[3,0,\"x\"],[5,0,6]]")},
        {"replaces", std::string("way/1 node/2 bogus relation/3")},
        {"attribution", std::string("  CC-BY someone ")},
    }};
    const auto l = parseLandmark(feature, -73.97, 40.75);
    ASSERT_TRUE(l);
    EXPECT_EQ("nyc-chrysler", l->id);
    EXPECT_EQ(-4.5, l->elevation);
    EXPECT_EQ(13, l->minzoom);
    ASSERT_TRUE(l->detail);
    EXPECT_EQ(17, l->detail->zoom);
    EXPECT_EQ(2u, l->entrances.size());
    EXPECT_EQ((std::vector<std::string>{"way/1", "node/2", "relation/3"}), l->replaces);
    EXPECT_EQ("CC-BY someone", *l->attribution);

    // A model name that is not a content-addressed file is not drawn: it becomes part of a URL.
    const StubGeometryTileFeature unsafe{PropertyMap{{"id", std::string("x")}, {"model", std::string("../x.glb")}}};
    EXPECT_FALSE(parseLandmark(unsafe, 0, 0));
    // A detail model without its zoom is left out, and the low model kept.
    const StubGeometryTileFeature noZoom{PropertyMap{{"id", std::string("x")},
                                                     {"model", std::string("a.0123456789ab.glb")},
                                                     {"detail", std::string("b.0123456789ab.glb")}}};
    const auto low = parseLandmark(noZoom, 0, 0);
    ASSERT_TRUE(low);
    EXPECT_FALSE(low->detail);
    EXPECT_EQ(14, low->minzoom);
}

TEST(Landmark, RolesAndEmissions) {
    EXPECT_EQ(Window, materialRole("window-2"));
    EXPECT_EQ(Plain, materialRole("glass"));
    EXPECT_EQ(Lamp, materialRole("lamp"));
    EXPECT_EQ(Neon, materialRole("neon-coke-red"));
    EXPECT_EQ(FineWire, materialRole("wire-steel-fine"));
    EXPECT_EQ(Wire, materialRole("wire-steel"));
    EXPECT_EQ(PathCasing, materialRole("path-casing"));
    EXPECT_EQ(Path, materialRole("path-2"));
    EXPECT_EQ(Plain, materialRole("pathway"));
    EXPECT_TRUE(isStandable("grass-podium"));
    EXPECT_FALSE(isStandable("foliage"));
    EXPECT_FALSE(materialEmission("entrance", false));
    EXPECT_FLOAT_EQ(2.4f, materialEmission("entrance", true)->intensity);
    EXPECT_FLOAT_EQ(1, materialEmission("lamp-2", true)->intensity);
    const auto surfaces = defaultSurfaces(false);
    EXPECT_EQ(surfaces.grass, materialColor("grass-podium", {1, 0, 0}, surfaces));
    EXPECT_EQ((RGB{1, 0, 0}), materialColor("stone", {1, 0, 0}, surfaces));
}

TEST(Landmark, MatchesTheWebOnTheRenderTestModels) {
    const auto& models = webValues()["models"];
    ASSERT_GT(models.MemberCount(), 5u);
    for (const auto& entry : models.GetObject()) {
        const std::string file = entry.name.GetString();
        SCOPED_TRACE(file);
        const auto& web = entry.value;
        const auto glb = modelOf(file);
        for (int c = 0; c < 3; c++) {
            EXPECT_NEAR(web["min"][c].GetDouble(), glb.min[c], 1e-4);
            EXPECT_NEAR(web["max"][c].GetDouble(), glb.max[c], 1e-4);
        }
        ASSERT_EQ(web["primitives"].GetUint(), glb.primitives.size());
        for (std::size_t i = 0; i < glb.primitives.size(); i++) {
            EXPECT_EQ(web["nodes"][i].GetInt(), glb.primitives[i].node);
            EXPECT_EQ(web["roles"][i].GetInt(), materialRole(glb.primitives[i].material));
        }
        EXPECT_EQ(web["animated"].GetBool(), glb.animation.has_value());
        if (glb.animation) {
            const auto pose = objects::poseGlb(*glb.animation, 1.25);
            for (const auto& node : web["pose"].GetObject()) {
                const auto& matrix = pose.at(std::stoi(node.name.GetString()));
                for (int i = 0; i < 16; i++) EXPECT_NEAR(node.value[i].GetDouble(), matrix[i], 1e-4);
            }
        }

        std::map<int, std::array<float, 16>> rest;
        if (glb.animation) rest = objects::poseGlb(*glb.animation, 0);
        const auto coverage = planCoverage(glb, &rest);
        EXPECT_NEAR(web["coverage"]["cell"].GetDouble(), coverage.cell, 1e-5);
        EXPECT_EQ(web["coverage"]["cols"].GetInt(), coverage.cols);
        EXPECT_EQ(web["coverage"]["rows"].GetInt(), coverage.rows);
        EXPECT_EQ(web["coverage"]["covered"].GetInt(), coverage.sums.back());
        for (const auto& near : web["near"].GetArray()) {
            EXPECT_EQ(near[2].GetBool(), coveredNear(coverage, near[0].GetDouble(), near[1].GetDouble(), 1.5));
        }

        const Footprint footprint{glb.min[0], glb.max[0], glb.min[2], glb.max[2]};
        const auto contacts = groundContacts(glb.primitives, footprint);
        ASSERT_EQ(web["contacts"].Size(), contacts.size());
        for (std::size_t i = 0; i < contacts.size(); i++) {
            for (int c = 0; c < 3; c++) EXPECT_NEAR(web["contacts"][i][c].GetDouble(), contacts[i][c], 1e-5);
        }

        const auto batches = batchPrimitives(glb.primitives);
        ASSERT_EQ(web["batches"].Size(), batches.size());
        for (std::size_t i = 0; i < batches.size(); i++) {
            const auto& b = web["batches"][i];
            EXPECT_EQ(b["primitives"].GetUint(), batches[i].primitives.size());
            EXPECT_EQ(b["vertices"].GetUint(), batches[i].position.size() / 3);
            EXPECT_EQ(b["indices"].GetUint(), batches[i].index.size());
            EXPECT_NEAR(b["opacity"].GetDouble(), batches[i].opacity, 1e-6);
            EXPECT_EQ(b["floodlight"].GetBool(), !batches[i].floodlight.empty());
            EXPECT_EQ(b["uv"].GetBool(), !batches[i].uv.empty());
        }

        const auto surface = standingSurface(glb.primitives);
        for (const auto& sample : web["surface"].GetArray()) {
            const auto height = surface ? surfaceHeight(*surface, sample[0].GetDouble(), sample[1].GetDouble())
                                        : std::nullopt;
            if (sample[2].IsNull()) {
                EXPECT_FALSE(height);
            } else {
                ASSERT_TRUE(height);
                EXPECT_NEAR(sample[2].GetDouble(), *height, 1e-4);
            }
        }

        const auto halos = packHalos(neonHalos(glb.primitives));
        ASSERT_EQ(web["halos"].Size(), halos.size());
        for (std::size_t i = 0; i < halos.size(); i++) EXPECT_NEAR(web["halos"][i].GetDouble(), halos[i], 1e-3);
        const auto pools = landmarkPools(glb.primitives, neonHalos(glb.primitives));
        ASSERT_EQ(web["pools"].Size(), pools.size());
        for (std::size_t i = 0; i < pools.size(); i++) EXPECT_NEAR(web["pools"][i].GetDouble(), pools[i], 1e-3);
        const auto glows = landmarkGlows(glb.primitives);
        ASSERT_EQ(web["glows"].Size(), glows.size());
        for (std::size_t i = 0; i < glows.size(); i++) EXPECT_NEAR(web["glows"][i].GetDouble(), glows[i], 1e-3);

        const auto l = placed(file);
        EXPECT_EQ(web["inside"]["small"].GetBool(), insideFootprint(l, coverage, square(2)));
        EXPECT_EQ(web["inside"]["large"].GetBool(), insideFootprint(l, coverage, square(400)));
        const auto grid = groundGrid(l, footprint);
        for (int i = 0; i < 3; i++) {
            EXPECT_NEAR(web["grid"][i][0].GetDouble(), grid[i][0], 1e-8);
            EXPECT_NEAR(web["grid"][i][1].GetDouble(), grid[i][1], 1e-8);
        }
        EXPECT_EQ(std::string(web["key"].GetString()), placementKey(l));
    }
}

TEST(Landmark, GroundMatchesTheWeb) {
    for (const auto& c : webValues()["ground"].GetArray()) {
        SCOPED_TRACE(c["name"].GetString());
        std::vector<Contact> contacts;
        for (const auto& p : c["contacts"].GetArray()) contacts.push_back({p[0].GetDouble(), p[1].GetDouble(), p[2].GetDouble()});
        std::vector<double> raw;
        for (const auto& h : c["raw"].GetArray()) raw.push_back(h.GetDouble());
        const double scale = c["scale"].GetDouble();
        const auto ground = modelGround(contacts, raw, scale);
        EXPECT_EQ(c["model"]["follows"].GetBool(), ground.follows);
        if (ground.follows) EXPECT_NEAR(c["model"]["offset"].GetDouble(), ground.offset, 1e-9);
        std::vector<double> heights, bare;
        for (const auto& h : c["heights"].GetArray()) {
            heights.push_back(h.GetDouble());
            bare.push_back(h.GetDouble() / 1.5 - 0.2);
        }
        const auto grounded = groundModel(heights, 1.5, ground, scale, 0.3, bare, {});
        EXPECT_NEAR(c["grounded"]["lowest"].GetDouble(), grounded.lowest, 1e-6);
        EXPECT_NEAR(c["grounded"]["offset"].GetDouble(), grounded.offset, 1e-6);
        for (std::size_t i = 0; i < grounded.ground.size(); i++) {
            EXPECT_NEAR(c["grounded"]["ground"][i].GetDouble(), grounded.ground[i], 1e-4);
        }
    }
    for (const auto& e : webValues()["elevation"].GetArray()) {
        const auto g = elevationGround(e["e"].GetDouble(), e["s"].GetDouble(), e["t"].GetBool());
        EXPECT_NEAR(e["groundAt"].GetDouble(), g.groundAt, 1e-9);
        EXPECT_NEAR(e["floor"].GetDouble(), g.floor, 1e-9);
    }
}

// Objects stand on the highest lawn under them, in the terrain's metres: the model's origin plus the lawn, scaled.
TEST(Landmark, ObjectsStandOnTheHighestLawn) {
    const auto glb = modelOf("dubai-museum-of-the-future-low.b05290b683cf.glb");
    const auto surface = std::make_shared<const StandingSurface>(*standingSurface(glb.primitives));
    Landmark l;
    l.id = "museum";
    l.lng = 55.2818;
    l.lat = 25.2191;
    l.bearing = 30;
    l.scale = 1.5;
    GroundSurfaces ground;
    EXPECT_FALSE(ground.standOn(l.lng, l.lat));
    ground.entries.push_back({.landmark = l, .origin = 4, .surface = surface});
    const auto at = modelToLngLat(l, -19, 22);
    const auto lawn = surfaceHeight(*surface, -19, 22);
    ASSERT_TRUE(lawn);
    ASSERT_TRUE(ground.standOn(at[0], at[1]));
    EXPECT_NEAR(4 + *lawn * 1.5, *ground.standOn(at[0], at[1]), 1e-6);
    // A lower lawn over the same point does not win; off every lawn there is none
    auto lower = l;
    lower.id = "lower";
    ground.entries.push_back({.landmark = lower, .origin = -50, .surface = surface});
    EXPECT_NEAR(4 + *lawn * 1.5, *ground.standOn(at[0], at[1]), 1e-6);
    EXPECT_FALSE(ground.standOn(l.lng + 0.01, l.lat));
}

TEST(Landmark, PrincipalAxesOfAStretchedRotatedCovariance) {
    // 9 along (1, 1, 0)/√2, 4 along (1, -1, 0)/√2, 1 along z
    const auto axes = principalAxes({{{6.5, 2.5, 0}, {2.5, 6.5, 0}, {0, 0, 1}}});
    std::vector<double> along;
    for (const auto& a : axes) along.push_back(std::abs(a[0] + a[1]) / std::sqrt(2.0));
    EXPECT_TRUE(std::ranges::any_of(along, [](double v) { return std::abs(v - 1) < 1e-9; }));
}

// The replacements wait for the models loading (1.5 s at most) on the frames' clock. A timer cannot keep it on Android,
// whose render thread schedules through the MapRenderer, not a RunLoop.
TEST(Landmark, HoldsWhileModelsLoadWithoutARunLoop) {
    OnePlacement scene;
    scene.serve = false;
    scene.showLandmarks();
    bool done = false;
    std::exception_ptr error;
    scene.map.renderStill([&](const std::exception_ptr& e) {
        error = e;
        done = true;
    });
    ForwardingScheduler renderThread(scene.loop);
    Scheduler::SetCurrent(&renderThread);
    const auto start = util::MonotonicTimer::now();
    while (!done && util::MonotonicTimer::now() - start < std::chrono::seconds(10)) {
        if (scene.modelRequests > 0 && util::MonotonicTimer::now() - start > std::chrono::milliseconds(300)) {
            scene.serve = true;
        }
        scene.loop.runOnce();
    }
    Scheduler::SetCurrent(&scene.loop);
    ASSERT_TRUE(done);
    EXPECT_FALSE(error);
    EXPECT_TRUE(scene.replaced());
}

// Turning the landmarks off gives back every building they replaced, not only the first of a source-layer.
TEST(Landmark, RemovingTheLayerGivesTheBuildingsBack) {
    OnePlacement scene;
    scene.showLandmarks();
    scene.frontend.render(scene.map);
    ASSERT_TRUE(scene.replaced("way/123"));
    ASSERT_TRUE(scene.replaced("way/456"));

    scene.map.setLandmarks(std::nullopt);
    scene.frontend.render(scene.map);
    EXPECT_FALSE(scene.replaced("way/123"));
    EXPECT_FALSE(scene.replaced("way/456"));
}
