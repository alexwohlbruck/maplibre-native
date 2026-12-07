#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/stub_map_observer.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/renderer/renderer_frontend.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/style/style.hpp>
#include <mln/util/io.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/vehicle/vehicle_models.hpp>

#include <rapidjson/document.h>

using namespace mln;

namespace {

rapidjson::Document webFixture() {
    rapidjson::Document document;
    document.Parse(util::read_file("test/fixtures/vehicle/web.json").c_str());
    return document;
}

constexpr std::array<std::pair<const char*, VehicleModel>, 4> models{{
    {"hatchback", VehicleModel::Hatchback},
    {"suv", VehicleModel::Suv},
    {"pickup", VehicleModel::Pickup},
    {"bike", VehicleModel::Bike},
}};

} // namespace

TEST(VehiclePuck, MeshesMatchTheWeb) {
    const auto web = webFixture();
    ASSERT_FALSE(web.HasParseError());
    for (const auto& [name, model] : models) {
        SCOPED_TRACE(name);
        const auto& expected = web[name];
        const auto& mesh = vehicle::vehicleMesh(model);
        EXPECT_EQ(expected["count"].GetUint(), mesh.count);
        EXPECT_DOUBLE_EQ(expected["length"].GetDouble(), mesh.length);
        EXPECT_DOUBLE_EQ(expected["width"].GetDouble(), mesh.width);
        double sum = 0, weighted = 0;
        for (std::size_t i = 0; i < mesh.vertices.size(); i++) {
            sum += mesh.vertices[i];
            weighted += mesh.vertices[i] * static_cast<double>((i % 97) + 1);
        }
        EXPECT_NEAR(expected["sum"].GetDouble(), sum, 1e-3);
        EXPECT_NEAR(expected["weighted"].GetDouble(), weighted, 1e-2);
        const auto& head = expected["head"];
        for (rapidjson::SizeType i = 0; i < head.Size(); i++) {
            EXPECT_FLOAT_EQ(static_cast<float>(head[i].GetDouble()), mesh.vertices[i]);
        }
    }
}

TEST(VehiclePuck, HoldsASteadySizeOnScreenBetweenLifeSizeAndTenTimes) {
    const auto web = webFixture();
    for (const auto& [name, model] : models) {
        SCOPED_TRACE(name);
        const auto& mesh = vehicle::vehicleMesh(model);
        for (const auto& sample : web[name]["scales"].GetArray()) {
            EXPECT_NEAR(sample[2].GetDouble(),
                        vehicle::vehicleScale(model, mesh.length, sample[0].GetDouble(), sample[1].GetDouble()),
                        1e-9);
        }
        EXPECT_EQ(10, vehicle::vehicleScale(model, mesh.length, 12, 40));
        EXPECT_EQ(1, vehicle::vehicleScale(model, mesh.length, 23, 40));
    }
}

// Setting the puck each frame is a repaint, not a style change: a new pose publishes new update parameters with the
// same style, and the same pose publishes nothing.
TEST(VehiclePuck, PublishesEachNewPoseWithoutRestyling) {
    util::RunLoop loop;
    class Frontend final : public RendererFrontend {
    public:
        std::shared_ptr<UpdateParameters> parameters;
        TaggedScheduler scheduler{Scheduler::GetBackground(), {}};
        void reset() override {}
        void setObserver(RendererObserver&) override {}
        void update(std::shared_ptr<UpdateParameters> value) override { parameters = std::move(value); }
        const TaggedScheduler& getThreadPool() const override { return scheduler; }
    } frontend;
    StubMapObserver observer;
    MapAdapter map{
        frontend, observer, std::make_shared<StubFileSource>(), MapOptions().withMapMode(MapMode::Continuous)};
    map.getStyle().loadJSON(R"({"version":8,"sources":{},"layers":[{"id":"bg","type":"background"}]})");
    ASSERT_TRUE(frontend.parameters);
    const auto layers = frontend.parameters->layers;

    VehiclePuck puck;
    puck.position = {40.73, -73.99};
    puck.bearing = 30;
    map.setVehiclePuck(puck);
    auto published = frontend.parameters;
    ASSERT_TRUE(published->vehiclePuck);
    EXPECT_EQ(puck, *published->vehiclePuck);
    EXPECT_EQ(layers, published->layers);
    map.setVehiclePuck(puck);
    EXPECT_EQ(published, frontend.parameters);

    puck.position = {40.7301, -73.9901};
    puck.bearing = 31;
    map.setVehiclePuck(puck);
    EXPECT_NE(published, frontend.parameters);
    EXPECT_EQ(layers, frontend.parameters->layers);
    EXPECT_EQ(puck, map.getVehiclePuck());

    map.setVehiclePuck(std::nullopt);
    EXPECT_FALSE(frontend.parameters->vehiclePuck);
}

// The puck draws over the map at its position, and nothing is left behind once it is cleared.
TEST(VehiclePuck, DrawsOverTheMapAndClears) {
    util::RunLoop loop;
    HeadlessFrontend frontend{{256, 256}, 1};
    MapAdapter map{frontend,
                   MapObserver::nullObserver(),
                   std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions()),
                   MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize())};
    map.getStyle().loadJSON(
        R"({"version":8,"sources":{},"layers":[{"id":"bg","type":"background","paint":{"background-color":"#ffffff"}}]})");
    const LatLng centre{40.73, -73.99};
    map.jumpTo(CameraOptions().withCenter(centre).withZoom(18).withPitch(45));
    const auto at = [](const PremultipliedImage& image) {
        const auto* p = image.data.get() + (128 * 256 + 128) * 4;
        return std::array<int, 3>{p[0], p[1], p[2]};
    };
    EXPECT_EQ((std::array<int, 3>{255, 255, 255}), at(frontend.render(map).image));

    VehiclePuck puck;
    puck.position = centre;
    puck.color = Color::red();
    map.setVehiclePuck(puck);
    const auto drawn = at(frontend.render(map).image);
    EXPECT_GT(drawn[0], drawn[1] + 40);

    map.setVehiclePuck(std::nullopt);
    EXPECT_EQ((std::array<int, 3>{255, 255, 255}), at(frontend.render(map).image));
}
