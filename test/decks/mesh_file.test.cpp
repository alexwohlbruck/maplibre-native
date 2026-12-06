#include <mln/test/util.hpp>

#include <mln/decks/mesh_file.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

using namespace mln;
using namespace mln::decks;

namespace {

const std::string fixtures = "test/fixtures/parchment/decks/";

std::vector<uint8_t> bytesOf(const std::string& name) {
    const std::string file = util::read_file(fixtures + name + ".brm");
    return {file.begin(), file.end()};
}

DeckMesh decode(const std::string& name) {
    return decodeMesh(bytesOf(name));
}

/// What the web's decoder makes of a fixture, dumped from its TypeScript.
JSDocument golden(const std::string& name) {
    JSDocument document;
    document.Parse<rapidjson::kParseFullPrecisionFlag>(util::read_file(fixtures + name + ".json").c_str());
    EXPECT_FALSE(document.HasParseError());
    return document;
}

std::vector<double> numbers(const JSValue& array) {
    std::vector<double> out;
    for (const auto& v : array.GetArray()) out.push_back(v.GetDouble());
    return out;
}

void expectNear(double actual, double expected, const std::string& what) {
    EXPECT_LE(std::abs(actual - expected), 1e-6 * std::abs(expected) + 1e-15) << what;
}

void expectNumbers(const std::vector<double>& actual, const JSValue& expected, const std::string& what) {
    ASSERT_TRUE(expected.IsArray()) << what;
    ASSERT_EQ(actual.size(), expected.Size()) << what;
    for (rapidjson::SizeType i = 0; i < expected.Size(); i++) {
        expectNear(actual[i], expected[i].GetDouble(), what + "[" + std::to_string(i) + "]");
    }
}

void expectPoints(const std::vector<decks::Point>& actual, const JSValue& expected, const std::string& what) {
    ASSERT_EQ(actual.size(), expected.Size()) << what;
    for (rapidjson::SizeType i = 0; i < expected.Size(); i++) {
        expectNumbers({actual[i][0], actual[i][1]}, expected[i], what);
    }
}

void expectBounds(const Bounds& actual, const JSValue& expected, const std::string& what) {
    expectNear(actual.minX, expected["minX"].GetDouble(), what);
    expectNear(actual.minY, expected["minY"].GetDouble(), what);
    expectNear(actual.maxX, expected["maxX"].GetDouble(), what);
    expectNear(actual.maxY, expected["maxY"].GetDouble(), what);
}

std::string kindName(WayKind kind) {
    switch (kind) {
        case WayKind::Road:
            return "road";
        case WayKind::Rail:
            return "rail";
        case WayKind::Path:
            return "path";
    }
    return "";
}

void expectOptionalNumbers(const std::optional<std::vector<double>>& actual, const JSValue& object, const char* name) {
    const auto it = object.FindMember(name);
    ASSERT_EQ(actual.has_value(), it != object.MemberEnd()) << name;
    if (actual) expectNumbers(*actual, it->value, name);
}

void expectSurfaces(const DeckMesh& mesh, const JSValue& expected) {
    const auto& stands = expected["stands"];
    ASSERT_EQ(mesh.stands.size(), stands.Size());
    for (rapidjson::SizeType i = 0; i < stands.Size(); i++) {
        const auto& chain = mesh.stands[i].chain;
        const auto& wantChain = stands[i]["chain"];
        expectPoints(chain.points, wantChain["points"], "chain.points");
        EXPECT_EQ(chain.layer, wantChain["layer"].GetInt());
        expectNear(chain.width, wantChain["width"].GetDouble(), "chain.width");
        EXPECT_EQ(kindName(chain.kind), wantChain["kind"].GetString());
        EXPECT_EQ(chain.grounded[0], wantChain["grounded"][0].GetBool());
        EXPECT_EQ(chain.grounded[1], wantChain["grounded"][1].GetBool());
        expectNumbers({chain.edges[0], chain.edges[1]}, wantChain["edges"], "chain.edges");
        EXPECT_EQ(chain.sides.has_value(), wantChain.HasMember("sides"));
        EXPECT_EQ(chain.caps.has_value(), wantChain.HasMember("caps"));

        const auto& surface = mesh.stands[i].surface;
        const auto& want = stands[i]["surface"];
        expectPoints(surface.points, want["points"], "surface.points");
        expectNumbers(surface.z, want["z"], "surface.z");
        expectNumbers(surface.d, want["d"], "surface.d");
        expectNear(surface.width, want["width"].GetDouble(), "surface.width");
        ASSERT_EQ(surface.bounds.has_value(), want.HasMember("bounds"));
        if (surface.bounds) expectBounds(*surface.bounds, want["bounds"], "surface.bounds");
        expectOptionalNumbers(surface.bias, want, "bias");
        expectOptionalNumbers(surface.low, want, "low");
        expectOptionalNumbers(surface.ground, want, "ground");
        expectOptionalNumbers(surface.lift, want, "lift");
        ASSERT_EQ(surface.kind.has_value(), want.HasMember("kind"));
        if (surface.kind) EXPECT_EQ(kindName(*surface.kind), want["kind"].GetString());
        ASSERT_EQ(surface.edges.has_value(), want.HasMember("edges"));
        if (surface.edges) {
            expectPoints((*surface.edges)[0], want["edges"][0], "surface.edges[0]");
            expectPoints((*surface.edges)[1], want["edges"][1], "surface.edges[1]");
        }
        ASSERT_EQ(surface.tops.has_value(), want.HasMember("tops"));
        if (surface.tops) {
            ASSERT_EQ(surface.tops->size(), want["tops"].Size());
            for (rapidjson::SizeType t = 0; t < want["tops"].Size(); t++) {
                for (rapidjson::SizeType c = 0; c < 4; c++) {
                    const auto& corner = (*surface.tops)[t][c];
                    expectNumbers({corner[0], corner[1], corner[2]}, want["tops"][t][c], "surface.tops");
                }
            }
        }
        EXPECT_EQ(surface.sidewalks, want.HasMember("sidewalks") && want["sidewalks"].GetBool());
        EXPECT_EQ(surface.roofed, want.HasMember("roofed") && want["roofed"].GetBool());
    }
    for (const auto& [ways, name] : {std::pair{&mesh.under, "under"}, std::pair{&mesh.tracks, "tracks"}}) {
        const auto& want = expected[name];
        ASSERT_EQ(ways->size(), want.Size()) << name;
        for (rapidjson::SizeType i = 0; i < want.Size(); i++) {
            expectPoints((*ways)[i].points, want[i]["points"], name);
            expectNear((*ways)[i].half, want[i]["half"].GetDouble(), name);
            expectBounds((*ways)[i].bounds, want[i]["bounds"], name);
        }
    }
}

/// The decoded mesh against the web decoder's streams, normalised to the one vertex layout.
void expectGolden(const std::string& name) {
    SCOPED_TRACE(name);
    const DeckMesh mesh = decode(name);
    const JSDocument expected = golden(name);
    const uint32_t version = expected["version"].GetUint();
    const bool compact = version == 3;

    EXPECT_EQ(mesh.version, version);
    EXPECT_EQ(mesh.lifted, version > 1);
    EXPECT_EQ(mesh.origin[0], expected["origin"][0].GetDouble());
    EXPECT_EQ(mesh.origin[1], expected["origin"][1].GetDouble());
    EXPECT_EQ(mesh.ranges.paintFrom, expected["ranges"]["paintFrom"].GetUint());
    EXPECT_EQ(mesh.ranges.railsFrom, expected["ranges"]["railsFrom"].GetUint());
    EXPECT_EQ(mesh.ranges.routesFrom, expected["ranges"]["routesFrom"].GetUint());

    const auto count = expected["vertexCount"].GetUint();
    ASSERT_EQ(mesh.vertices.size(), count);
    const auto indices = numbers(expected["indices"]);
    ASSERT_EQ(mesh.indices.size(), indices.size());
    for (std::size_t i = 0; i < indices.size(); i++) EXPECT_EQ(mesh.indices[i], indices[i]);

    const auto position = numbers(expected["position"]), normal = numbers(expected["normal"]),
               color = numbers(expected["color"]), low = numbers(expected["low"]), bias = numbers(expected["bias"]),
               spread = numbers(expected["spread"]), lift = numbers(expected["lift"]);
    ASSERT_EQ(lift.size(), mesh.lifted ? count : 0u);
    for (std::size_t v = 0; v < count; v++) {
        const auto& vertex = mesh.vertices[v];
        const std::string at = "vertex " + std::to_string(v);
        for (std::size_t k = 0; k < 3; k++) {
            expectNear(vertex.position[k], position[v * 3 + k], at + " position");
            expectNear(vertex.spread[k], spread[v * 3 + k], at + " spread");
            const double n = normal[v * 3 + k];
            EXPECT_EQ(vertex.normal[k], compact ? n : std::lround(std::clamp(n, -1.0, 1.0) * 127)) << at;
        }
        EXPECT_EQ(vertex.normal[3], 0);
        EXPECT_EQ(vertex.slots[0], color[v * 3]) << at;
        EXPECT_EQ(vertex.slots[1], low[v * 3]) << at;
        expectNear(vertex.bias, bias[v], at + " bias");
        expectNear(vertex.lift, mesh.lifted ? lift[v] : 0.0, at + " lift");
    }
    expectSurfaces(mesh, expected);
}

/// Each drawn vertex's values, in index order.
template <class Read>
std::vector<double> drawn(const DeckMesh& mesh, Read read) {
    std::vector<double> out;
    for (const auto i : mesh.indices) {
        for (const double value : read(mesh.vertices[i])) out.push_back(value);
    }
    return out;
}

} // namespace

TEST(DeckMeshFile, MatchesTheWebDecoderForEveryVersion) {
    expectGolden("arched-bridge");
    expectGolden("arched-bridge-v2");
    expectGolden("arched-bridge-v1");
}

TEST(DeckMeshFile, ExpandsTheCompactFixtureToTheStreamsTheFloatOneHolds) {
    const DeckMesh mesh = decode("arched-bridge");
    const DeckMesh floats = decode("arched-bridge-v2");
    EXPECT_EQ(mesh.indices.size(), 276u);
    EXPECT_LT(*std::max_element(mesh.indices.begin(), mesh.indices.end()), mesh.vertices.size());
    EXPECT_EQ(mesh.stands.size(), 1u);

    const auto position = [](const DeckVertex& v) {
        return std::vector<double>(v.position.begin(), v.position.end());
    };
    const auto slots = [](const DeckVertex& v) {
        return std::vector<double>{double(v.slots[0]), double(v.slots[1])};
    };
    const auto normal = [](const DeckVertex& v) {
        return std::vector<double>(v.normal.begin(), v.normal.end());
    };
    const auto compactPositions = drawn(mesh, position), floatPositions = drawn(floats, position);
    ASSERT_EQ(compactPositions.size(), floatPositions.size());
    for (std::size_t k = 0; k < compactPositions.size(); k++) {
        EXPECT_LT(std::abs(compactPositions[k] - floatPositions[k]), 1.1e-10);
    }
    EXPECT_EQ(drawn(mesh, slots), drawn(floats, slots));
    const auto compactNormals = drawn(mesh, normal), floatNormals = drawn(floats, normal);
    for (std::size_t k = 0; k < compactNormals.size(); k++) {
        EXPECT_LT(std::abs(compactNormals[k] / 127 - floatNormals[k] / 127), 0.01);
    }
}

TEST(DeckMeshFile, ReadsAMeshBakedBeforeLiftsWhichDrawsExaggeratedAsAWhole) {
    const DeckMesh mesh = decode("arched-bridge-v1");
    EXPECT_FALSE(mesh.lifted);
    EXPECT_TRUE(std::all_of(mesh.vertices.begin(), mesh.vertices.end(), [](const auto& v) { return v.lift == 0; }));
    EXPECT_EQ(mesh.indices.size(), 276u);
}

TEST(DeckMeshFile, RejectsTruncatedBuffersAndIncompatibleHeadersBeforeUpload) {
    for (const auto* name : {"arched-bridge", "arched-bridge-v2"}) {
        SCOPED_TRACE(name);
        auto bytes = bytesOf(name);
        auto outOfRange = bytes;
        const int32_t far = 1000000;
        std::memcpy(outOfRange.data() + outOfRange.size() - 4, &far, 4);
        EXPECT_THROW(
            {
                try {
                    decodeMesh(outOfRange);
                } catch (const std::runtime_error& error) {
                    EXPECT_STREQ(error.what(), "Invalid bridge mesh indices");
                    throw;
                }
            },
            std::runtime_error);
        EXPECT_THROW(decodeMesh(std::span(bytes).first(bytes.size() - 4)), std::runtime_error);
        EXPECT_THROW(decodeMesh(std::span(bytes).first(8)), std::runtime_error);
        std::fill_n(bytes.begin(), 4, 0);
        EXPECT_THROW(
            {
                try {
                    decodeMesh(bytes);
                } catch (const std::runtime_error& error) {
                    EXPECT_STREQ(error.what(), "Unsupported bridge mesh");
                    throw;
                }
            },
            std::runtime_error);
    }
}

TEST(DeckMeshFile, AcceptsOnlyContentAddressedMeshFilenames) {
    EXPECT_TRUE(isMeshFile(std::string(64, 'a') + ".brm"));
    EXPECT_FALSE(isMeshFile("../secret"));
    EXPECT_FALSE(isMeshFile(std::string(64, 'a') + ".brm/extra"));
    EXPECT_FALSE(isMeshFile(std::string(64, 'A') + ".brm"));
}

TEST(DeckMeshFile, PacksEveryVertexIntoOneInterleavedLayout) {
    EXPECT_EQ(offsetof(DeckVertex, position), 0u);
    EXPECT_EQ(offsetof(DeckVertex, normal), 12u);
    EXPECT_EQ(offsetof(DeckVertex, slots), 16u);
    EXPECT_EQ(offsetof(DeckVertex, bias), 20u);
    EXPECT_EQ(offsetof(DeckVertex, spread), 24u);
    EXPECT_EQ(offsetof(DeckVertex, lift), 36u);
    const DeckMesh mesh = decode("arched-bridge");
    EXPECT_EQ(gpuBytes(mesh), mesh.vertices.size() * 40 + mesh.indices.size() * 4);
}
