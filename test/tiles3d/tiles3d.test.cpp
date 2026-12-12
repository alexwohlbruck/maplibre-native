#include <mln/test/util.hpp>

#include <mln/tiles3d/content.hpp>
#include <mln/storage/response.hpp>
#include <mln/tiles3d/selection.hpp>
#include <mln/tiles3d/session.hpp>
#include <mln/tiles3d/tileset.hpp>
#include <mln/util/io.hpp>

#include <cmath>

using namespace mln;
using namespace mln::tiles3d;

namespace {

const std::string fixtures = "metrics/integration/tiles/3dtiles/charlotte/";

std::shared_ptr<Tile> fixtureRoot(UrlRules& rules) {
    return parseTileset(util::read_file(fixtures + "tileset.json"), rules.root(), rules, nullptr);
}

/// Looking straight down on uptown Charlotte from `height` metres, a 400 px high view with MapLibre's field of view.
View viewFrom(double height) {
    View view;
    view.eye = toEcef({-80.8431, 35.2271, height});
    // Every Mercator point maps inside the clip box: nothing is culled.
    view.clip = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    view.sseFactor = 400 / (2 * std::tan(0.6435011087932844 / 2));
    view.maxError = 16;
    view.frame = 1;
    return view;
}

void markReady(Tile& tile) {
    tile.state = Tile::State::Ready;
}

} // namespace

TEST(Tiles3D, GeodeticRoundTrip) {
    const Geodetic g{-80.8431, 35.2271, 198};
    const auto back = toGeodetic(toEcef(g));
    EXPECT_NEAR(back.lng, g.lng, 1e-9);
    EXPECT_NEAR(back.lat, g.lat, 1e-9);
    EXPECT_NEAR(back.height, g.height, 1e-4);
    const auto [x, y] = mercator(-80.8431, 35.2271);
    const auto [lng, lat] = lngLatOfMercator(x, y);
    EXPECT_NEAR(lng, -80.8431, 1e-9);
    EXPECT_NEAR(lat, 35.2271, 1e-9);
}

TEST(Tiles3D, UrlsGoThroughTheProxyWithGooglesSession) {
    UrlRules rules("https://api.example/proxy/google/3dtiles/root.json");
    EXPECT_EQ(rules.resolve(rules.root(), "/v1/3dtiles/datasets/CgA/files/a.json?session=S1"),
              "https://api.example/proxy/google/3dtiles/datasets/CgA/files/a.json?session=S1");
    EXPECT_EQ(rules.session(), std::optional<std::string>("S1"));
    // Later tilesets name their children without the session; every request still carries it.
    EXPECT_EQ(rules.resolve("https://api.example/proxy/google/3dtiles/datasets/CgA/files/a.json?session=S1",
                            "/v1/3dtiles/datasets/CgA/files/b.glb"),
              "https://api.example/proxy/google/3dtiles/datasets/CgA/files/b.glb?session=S1");
    EXPECT_EQ(rules.resolve(rules.root(), "https://tile.googleapis.com/v1/3dtiles/datasets/X/files/c.glb"),
              "https://api.example/proxy/google/3dtiles/datasets/X/files/c.glb?session=S1");
    UrlRules local("local://tiles/3dtiles/charlotte/tileset.json");
    EXPECT_EQ(local.resolve(local.root(), "q0.glb"), "local://tiles/3dtiles/charlotte/q0.glb");
}

TEST(Tiles3D, ParsesATileset) {
    UrlRules rules("local://tiles/3dtiles/charlotte/tileset.json");
    const auto root = fixtureRoot(rules);
    EXPECT_EQ(root->content, Tile::Content::Mesh);
    EXPECT_EQ(root->url, "local://tiles/3dtiles/charlotte/root.glb");
    ASSERT_EQ(root->children.size(), 4u);
    EXPECT_EQ(root->children[2]->content, Tile::Content::Tileset);
    // The box is in the root's east-north-up frame, which its transform places over uptown
    const auto centre = toGeodetic(root->volume.centre);
    EXPECT_NEAR(centre.lat, 35.2271, 1e-6);
    EXPECT_NEAR(centre.lng, -80.8431, 1e-6);
    EXPECT_NEAR(root->volume.largestHalfAxis(), 200, 1e-6);
    // The south-west quadrant
    const auto q0 = toGeodetic(root->children[0]->volume.centre);
    EXPECT_LT(q0.lat, 35.2271);
    EXPECT_LT(q0.lng, -80.8431);
}

TEST(Tiles3D, DecodesDracoContentIntoTheMapsFrame) {
    UrlRules rules("local://tiles/3dtiles/charlotte/tileset.json");
    const auto root = fixtureRoot(rules);
    const auto& q0 = *root->children[0];
    const auto content = parseGlbContent(
        util::read_file(fixtures + "q0.glb"), q0.transform, toGeodetic(q0.volume.centre));
    ASSERT_EQ(content->parts.size(), 1u);
    const auto& part = content->parts[0];
    EXPECT_EQ(part.indices.size(), 126u);
    EXPECT_EQ(part.image, 0);
    float west = 1e9, east = -1e9, low = 1e9, high = -1e9;
    for (const auto& v : part.vertices) {
        west = std::min(west, v.position[0]);
        east = std::max(east, v.position[0]);
        low = std::min(low, v.position[2]);
        high = std::max(high, v.position[2]);
    }
    // 200 m across, east of its anchor by the Mercator scale there; heights above the ellipsoid
    EXPECT_NEAR(east - west, 200, 1);
    EXPECT_NEAR(low, 198, 0.1);
    EXPECT_NEAR(high, 318, 0.1);
    EXPECT_EQ(content->credits, (std::vector<std::string>{"Fixture Survey", "Quadrant 0 Imagery"}));
    // A ray down onto the 60 m tower in the quadrant's south-west corner, and onto the street beside it
    const auto [x, y] = mercator(-80.8431, 35.2271);
    const double perMetre = content->perMetre;
    EXPECT_NEAR(*content->ground.at(x - 150 * perMetre, y + 150 * perMetre), 258, 0.5);
    EXPECT_NEAR(*content->ground.at(x - 105 * perMetre, y + 105 * perMetre), 198, 0.5);
}

TEST(Tiles3D, CreditsSplitAtSemicolons) {
    EXPECT_EQ(splitCredits(" Google; Landsat / Copernicus ;; Data SIO "),
              (std::vector<std::string>{"Google", "Landsat / Copernicus", "Data SIO"}));
}

TEST(Tiles3D, ParentDrawsUntilEveryVisibleChildCan) {
    UrlRules rules("local://tiles/3dtiles/charlotte/tileset.json");
    const auto root = fixtureRoot(rules);

    // From 20 km up the root is fine enough
    auto far = select(*root, viewFrom(20'000));
    EXPECT_TRUE(far.draw.empty());
    ASSERT_EQ(far.requests.size(), 1u);
    EXPECT_EQ(far.requests[0].tile, root.get());

    // From 600 m it refines: the children are asked for, and the root stands in while they load
    markReady(*root);
    auto near = select(*root, viewFrom(600));
    EXPECT_EQ(near.draw, std::vector<Tile*>{root.get()});
    EXPECT_EQ(near.requests.size(), 4u);

    for (const auto& child : root->children) markReady(*child);
    // The external tileset is loaded but its own tile is not yet: still the root
    root->children[2]->children = {parseTileset(util::read_file(fixtures + "q2.json"),
                                                "local://tiles/3dtiles/charlotte/q2.json",
                                                rules,
                                                root->children[2].get())};
    auto waiting = select(*root, viewFrom(600));
    EXPECT_EQ(waiting.draw, std::vector<Tile*>{root.get()});

    markReady(*root->children[2]->children[0]);
    auto refined = select(*root, viewFrom(600));
    EXPECT_EQ(refined.draw.size(), 4u);
    EXPECT_EQ(std::ranges::count(refined.draw, root.get()), 0);
}

TEST(Tiles3D, CullsTilesOffScreen) {
    UrlRules rules("local://tiles/3dtiles/charlotte/tileset.json");
    const auto root = fixtureRoot(rules);
    auto view = viewFrom(600);
    // A clip that puts every Mercator point far to the right of the screen
    view.clip = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 0, 0, 1};
    EXPECT_FALSE(visible(root->volume, view));
    EXPECT_TRUE(select(*root, view).requests.empty());
}

// Before the ground is measured, a box is culled as if it stood on the map's ground, where the mesh will be drawn
TEST(Tiles3D, CullsUnmeasuredTilesOnTheMapGround) {
    UrlRules rules("local://tiles/3dtiles/charlotte/tileset.json");
    const auto root = fixtureRoot(rules);
    const auto& block = *root->children.front();
    auto view = viewFrom(600);
    // A clip whose top edge is 100 m up: clip y = height / 50 m − 1
    view.clip = {0, 0, 0, 0, 0, 0, 0, 0, 0, 1 / (50 * perMetreAt(35.2271)), 0, 0, 0, -1, 0, 1};
    EXPECT_FALSE(visible(block.volume, view)) << "the block at its own height, 198 m and up";
    view.groundMeasured = false;
    EXPECT_TRUE(visible(block.volume, view)) << "the block on the ground";
    view.groundHeight = 150;
    EXPECT_FALSE(visible(block.volume, view)) << "the block on ground 150 m up";
}

namespace {

SessionAttempt expiredAttempt() {
    return {.status = 400,
            .sentSession = "old",
            .session = "old",
            .renewing = false,
            .renewedAt = std::nullopt,
            .now = TimePoint{} + 3 * renewInterval};
}

} // namespace

// The web app's photorealistic-session suite: Google answers a request whose session expired with a 400.
TEST(Tiles3DSession, RenewsASessionGoogleCallsExpired) {
    EXPECT_EQ(SessionVerdict::Renew, verdictFor(expiredAttempt()));
}

TEST(Tiles3DSession, StopsOnARefusalEvenMidSession) {
    for (const int status : {401, 403, 429, 501}) {
        auto attempt = expiredAttempt();
        attempt.status = status;
        EXPECT_EQ(SessionVerdict::Refuse, verdictFor(attempt)) << status;
    }
}

TEST(Tiles3DSession, KeepsABadRequestThatCarriedNoSession) {
    auto attempt = expiredAttempt();
    attempt.sentSession.reset();
    EXPECT_EQ(SessionVerdict::Keep, verdictFor(attempt));
}

TEST(Tiles3DSession, KeepsAnswersThatAreNotAboutTheSession) {
    for (const std::optional<int> status : {std::optional<int>(404), std::optional<int>(500), std::optional<int>()}) {
        auto attempt = expiredAttempt();
        attempt.status = status;
        EXPECT_EQ(SessionVerdict::Keep, verdictFor(attempt));
    }
}

TEST(Tiles3DSession, RetriesWithTheCurrentSessionWhileARenewalRunsOrAfterOneLanded) {
    auto renewing = expiredAttempt();
    renewing.renewing = true;
    EXPECT_EQ(SessionVerdict::Retry, verdictFor(renewing));
    auto landed = expiredAttempt();
    landed.session = "new";
    EXPECT_EQ(SessionVerdict::Retry, verdictFor(landed));
}

TEST(Tiles3DSession, RenewsAtMostOnceAnInterval) {
    auto attempt = expiredAttempt();
    attempt.renewedAt = attempt.now - renewInterval + Seconds(1);
    EXPECT_EQ(SessionVerdict::Keep, verdictFor(attempt));
    attempt.renewedAt = attempt.now - renewInterval;
    EXPECT_EQ(SessionVerdict::Renew, verdictFor(attempt));
}

TEST(Tiles3DSession, ReadsTheStatusOfAFailedResponse) {
    Response response;
    EXPECT_EQ(std::nullopt, statusOf(response));
    response.error = std::make_unique<Response::Error>(Response::Error::Reason::Other, "HTTP status code 400");
    EXPECT_EQ(400, statusOf(response));
    response.error = std::make_unique<Response::Error>(Response::Error::Reason::RateLimit, "HTTP status code 429");
    EXPECT_EQ(429, statusOf(response));
    response.error = std::make_unique<Response::Error>(Response::Error::Reason::Connection, "offline");
    EXPECT_EQ(std::nullopt, statusOf(response));
}

TEST(Tiles3DSession, FindsTheSessionInTheRootsLinks) {
    EXPECT_EQ(std::optional<std::string>("fresh"),
              sessionOf(R"({"root":{"children":[{"children":[{"content":{"uri":"/v1/3dtiles/datasets/a/files/x.json?session=fresh"}}]}]}})"));
    EXPECT_EQ(std::nullopt, sessionOf(R"({"root":{"content":{"uri":"/v1/3dtiles/x.glb"}}})"));
    EXPECT_EQ(std::nullopt, sessionOf("not json"));
}

// The links read before a renewal still name the expired session; every request made after it carries the new one.
TEST(Tiles3DSession, ARenewedSessionReplacesTheOneALinkCarries) {
    UrlRules rules("https://api.example/proxy/google/3dtiles/root.json");
    const auto a = rules.resolve(rules.root(), "/v1/3dtiles/datasets/CgA/files/a.json?session=S1");
    const auto b = rules.resolve(a, "/v1/3dtiles/datasets/CgA/files/b.glb");
    EXPECT_EQ(rules.sign(a), a);
    // A later link naming another session does not take over before a renewal
    rules.resolve(rules.root(), "/v1/3dtiles/datasets/CgA/files/c.json?session=S0");
    EXPECT_EQ(rules.session(), std::optional<std::string>("S1"));
    rules.renew("S2");
    EXPECT_EQ(rules.sign(a), "https://api.example/proxy/google/3dtiles/datasets/CgA/files/a.json?session=S2");
    EXPECT_EQ(rules.sign(b), "https://api.example/proxy/google/3dtiles/datasets/CgA/files/b.glb?session=S2");
    EXPECT_EQ(rules.sign(rules.resolve(rules.root(), "https://tile.googleapis.com/v1/3dtiles/datasets/X/files/d.glb?key=k&session=S1")),
              "https://api.example/proxy/google/3dtiles/datasets/X/files/d.glb?key=k&session=S2");
}
