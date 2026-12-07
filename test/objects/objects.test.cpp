#include <mln/test/util.hpp>
#include <mln/test/stub_geometry_tile_feature.hpp>

#include <mln/objects/object_specs.hpp>
#include <mln/objects/palette.hpp>
#include <mln/objects/vary.hpp>

#include <cmath>

using namespace mln;
using namespace mln::objects;

// Expected values are the web app's own (`vary.ts`, `trees.ts`, `furniture.ts`, `seasons.ts`), run with bun.

namespace {

const CanonicalTileID tile{16, 19298, 24636};

std::optional<ObjectInstance> tree(PropertyMap properties, std::string_view suffix = "") {
    const StubGeometryTileFeature feature{std::move(properties)};
    return treeInstance(TileFeature{feature, tile}, -73.99, 40.73, suffix);
}

std::optional<ObjectInstance> furniture(PropertyMap properties) {
    const StubGeometryTileFeature feature{std::move(properties)};
    return furnitureInstance(TileFeature{feature, tile}, -73.99, 40.73);
}

} // namespace

TEST(ObjectVary, HashMatchesTheWeb) {
    EXPECT_NEAR(hash("node/1044", 5), 0.644367970293, 1e-11);
    EXPECT_NEAR(hash("node/1044", 0), 0.129946146859, 1e-11);
    EXPECT_NEAR(hash("way/77#3", 5), 0.0454727900214, 1e-11);
    EXPECT_NEAR(hash("ünïcode", 5), 0.649932630826, 1e-11);
    EXPECT_NEAR(hash("12345", 0), 0.442380486755, 1e-11);
    EXPECT_NEAR(cellHash(0, 0, 1), 0.00241992156953, 1e-12);
    EXPECT_NEAR(cellHash(123, -45, 9), 0.818240868859, 1e-11);
    EXPECT_NEAR(cellHash(-7, 99999, 4), 0.194957572967, 1e-11);
}

TEST(ObjectVary, TaggedReadsNumbersAsParseFloatDoes) {
    EXPECT_EQ(tagged(Value(std::string("12m")), 0.1, 500), 12.0);
    EXPECT_EQ(tagged(Value(std::string(" 5.5 ")), 0.1, 500), 5.5);
    EXPECT_EQ(tagged(Value(std::string(".5")), 0.1, 500), 0.5);
    EXPECT_EQ(tagged(Value(std::string("1e3")), 0.1, 500), std::nullopt);
    EXPECT_EQ(tagged(Value(std::string("abc")), 0.1, 500), std::nullopt);
    EXPECT_EQ(tagged(Value(uint64_t(400)), 0.1, 500), 400.0);
    EXPECT_EQ(tagged(Value(7.0), 0.1, 500), 7.0);
}

TEST(ObjectVary, NumbersPrintAsJavaScriptDoes) {
    EXPECT_EQ(jsString(-73.99), "-73.99");
    EXPECT_EQ(jsString(1044.0), "1044");
    EXPECT_EQ(jsString(1e21), "1e+21");
    EXPECT_EQ(jsString(1.5e-7), "1.5e-7");
    EXPECT_EQ(jsString(0.000001), "0.000001");
    EXPECT_EQ(jsString(40.73000000000001), "40.73000000000001");
}

TEST(ObjectKinds, BearingOf) {
    EXPECT_DOUBLE_EQ(*bearingOf(Value(std::string("NE"))), -2.356194490192345);
    EXPECT_DOUBLE_EQ(*bearingOf(Value(uint64_t(130))), -0.8726646259971648);
    EXPECT_DOUBLE_EQ(*bearingOf(Value(std::string(" s "))), 0);
    EXPECT_DOUBLE_EQ(*bearingOf(Value(std::string("-90"))), -4.71238898038469);
    EXPECT_EQ(bearingOf(Value(std::string("up"))), std::nullopt);
}

TEST(ObjectKinds, TreesMatchTheWeb) {
    struct Case {
        PropertyMap properties;
        std::string suffix;
        std::string model;
        double height, spread;
        std::optional<double> width;
        double heading, shade, tint;
    };
    const std::vector<Case> cases{
        {{{"id", std::string("node/1044")}, {"denotation", std::string("street")}, {"genus", std::string("Platanus")}},
         "",
         "tree-broadleaf-c",
         9.37438596075,
         8.32277044841,
         std::nullopt,
         0.723395005083,
         0.934896176513,
         0.048793990165},
        {{{"id", std::string("node/1060")}, {"genus", std::string("Pinus")}, {"height", uint64_t(18)}},
         "",
         "tree-pine-b",
         18,
         15.8094009975,
         std::nullopt,
         3.16607285116,
         1.08969527798,
         0.952668710612},
        {{{"id", std::string("node/1062")}, {"genus", std::string("Washingtonia")}},
         "",
         "tree-palm-fan-b",
         13.9014648739,
         13.7083546114,
         std::nullopt,
         2.30631097472,
         0.973908425681,
         0.320284429239},
        {{{"id", std::string("node/1065")}, {"genus", std::string("Picea")}, {"est_height", uint64_t(14)}},
         "",
         "tree-conifer-c",
         14,
         11.5085622056,
         std::nullopt,
         1.014975321,
         1.11688918505,
         0.2970502635},
        {{{"id", std::string("node/1068")}, {"circumference", 1.4}},
         "",
         "tree-broadleaf-c",
         15.4,
         13.5898355486,
         std::nullopt,
         5.00734320525,
         1.11250701806,
         0.969928440871},
        {{{"id", std::string("node/1069")}, {"diameter_crown", uint64_t(12)}},
         "",
         "tree-broadleaf-c",
         7.74714172259,
         8.43768912952,
         12,
         0.180645855505,
         0.964653111771,
         0.0586435128935},
        {{{"id", std::string("node/1071")}, {"species", std::string("Acer rubrum")}},
         "",
         "tree-broadleaf-b",
         7.58052474447,
         7.02789693468,
         std::nullopt,
         3.01005006912,
         1.02109920489,
         0.745346813928},
        {{{"leaf_type", std::string("palm")}},
         "2",
         "tree-palm-date-a",
         14.3396715112,
         13.0616584666,
         std::nullopt,
         2.25823600489,
         1.08330223508,
         0.169717906509},
    };
    for (const auto& c : cases) {
        const auto t = tree(c.properties, c.suffix);
        ASSERT_TRUE(t);
        EXPECT_EQ(t->model, c.model);
        EXPECT_NEAR(t->height, c.height, 1e-9);
        EXPECT_NEAR(t->spread, c.spread, 1e-9);
        EXPECT_EQ(t->width, c.width);
        EXPECT_NEAR(t->heading, c.heading, 1e-9);
        EXPECT_NEAR(t->shade, c.shade, 1e-9);
        EXPECT_NEAR(t->tint, c.tint, 1e-9);
    }
}

TEST(ObjectKinds, FurnitureMatchesTheWeb) {
    const auto lamp = furniture({{"id", std::string("node/1000")}, {"kind", std::string("street_lamp")}});
    ASSERT_TRUE(lamp);
    EXPECT_EQ(lamp->model, "street-lamp");
    EXPECT_DOUBLE_EQ(lamp->height, 4.42);
    EXPECT_NEAR(lamp->heading, 3.72205421034, 1e-9);
    EXPECT_NEAR(lamp->shade, 1.02148758708, 1e-9);

    const auto bench = furniture(
        {{"id", std::string("node/1013")}, {"kind", std::string("bench")}, {"direction", uint64_t(180)}});
    ASSERT_TRUE(bench);
    EXPECT_NEAR(bench->heading, 0, 1e-12);
    EXPECT_NEAR(bench->shade, 1.02138194341, 1e-9);

    // Without an id the seed is the position, as JavaScript prints it.
    const auto rack = furniture({{"kind", std::string("bicycle_parking")}});
    ASSERT_TRUE(rack);
    EXPECT_NEAR(rack->heading, 4.06086666363, 1e-9);
    EXPECT_NEAR(rack->shade, 0.997683363724, 1e-9);

    // A bench without a direction would face the wrong way.
    EXPECT_FALSE(furniture({{"id", std::string("n")}, {"kind", std::string("bench")}}));
}

TEST(ObjectKinds, WalkLineMatchesTheWeb) {
    const auto walked = walkLine({{-73.99, 40.73}, {-73.989, 40.7302}, {-73.9885, 40.7305}});
    ASSERT_EQ(walked.size(), 16u);
    EXPECT_NEAR(walked[1][0], -73.9898968435, 1e-9);
    EXPECT_NEAR(walked[1][1], 40.7300206313, 1e-9);
    EXPECT_NEAR(walked[10][0], -73.9889744052, 1e-9);
    EXPECT_NEAR(walked[15][1], 40.7304662906, 1e-9);
}

TEST(ObjectSeasons, RampsMatchTheWeb) {
    const auto [color, leaf] = seasonRamps(ObjectFlavor::Dark, true).at("foliage", 0.82, 0.3);
    EXPECT_NEAR(color[0], 0.400835539699, 1e-6);
    EXPECT_NEAR(color[1], 0.250949468017, 1e-6);
    EXPECT_NEAR(color[2], 0.0679070555419, 1e-6);
    EXPECT_NEAR(leaf, 1, 1e-6);
    // With seasons off, cherries stay in blossom.
    const auto [blossom, _] = seasonRamps(ObjectFlavor::Light, false).at("blossom", 0.5, 1);
    EXPECT_NEAR(blossom[0], 0.96, 1e-6);
    EXPECT_NEAR(blossom[1], 0.64, 1e-6);
    EXPECT_NEAR(blossom[2], 0.78, 1e-6);
}

