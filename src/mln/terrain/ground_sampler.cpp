#include <mln/terrain/ground_sampler.hpp>

#include <mln/actor/scheduler.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/premultiply.hpp>

#include <cmath>
#include <limits>

namespace mln {
namespace terrain {

HeightsLoader fileSourceHeights(std::shared_ptr<FileSource> fileSource, const Tileset& tileset) {
    const auto encoding = tileset.rasterEncoding.value_or(Tileset::RasterEncoding::Mapbox);
    // Requests in flight, released when they answer
    auto requests = std::make_shared<std::unordered_map<CanonicalTileID, std::unique_ptr<AsyncRequest>>>();
    return [fileSource, tileset, encoding, requests](const CanonicalTileID& id,
                                                     std::function<void(LoadedHeights)> done) {
        const auto resource = Resource::tile(tileset.tiles.at(0),
                                             1.0f,
                                             static_cast<int32_t>(id.x),
                                             static_cast<int32_t>(id.y),
                                             static_cast<int8_t>(id.z),
                                             tileset.scheme);
        const std::weak_ptr<std::unordered_map<CanonicalTileID, std::unique_ptr<AsyncRequest>>> pending = requests;
        (*requests)[id] = fileSource->request(resource, [id, encoding, done, pending](const Response& response) {
            if (auto held = pending.lock()) {
                held->erase(id);
            }
            if (response.error && response.error->reason != Response::Error::Reason::NotFound) {
                done({.heights = std::nullopt, .failed = true});
                return;
            }
            if (response.noContent || !response.data || response.error) {
                done({.heights = std::nullopt, .failed = false});
                return;
            }
            Scheduler::GetBackground()->scheduleAndReplyValue(
                util::SimpleIdentity::Empty,
                [data = response.data, encoding]() -> std::shared_ptr<LoadedHeights> {
                    try {
                        return std::make_shared<LoadedHeights>(
                            LoadedHeights{.heights = decodeHeights(decodeImage(*data), encoding), .failed = false});
                    } catch (...) {
                        return std::make_shared<LoadedHeights>(LoadedHeights{.heights = std::nullopt, .failed = true});
                    }
                },
                [done](const std::shared_ptr<LoadedHeights>& loaded) { done(std::move(*loaded)); });
        });
    };
}

GroundSampler::GroundSampler(HeightsLoader load_, Options options_)
    : load(std::move(load_)),
      options(std::move(options_)),
      self(std::make_shared<GroundSampler*>(this)) {}

GroundSampler::~GroundSampler() {
    *self = nullptr;
}

std::optional<double> GroundSampler::at(const Point& point) {
    const auto [x, y] = point;
    for (int z = options.zoom; z >= options.minZoom; z--) {
        const double n = std::exp2(z);
        const auto tx = static_cast<uint32_t>(std::floor(x * n));
        const auto ty = static_cast<uint32_t>(std::floor(y * n));
        const Entry& found = entry({static_cast<uint8_t>(z), tx, ty});
        if (std::holds_alternative<Loading>(found)) return std::nullopt;
        if (const auto* heights = std::get_if<Heights>(&found)) return sampleHeights(*heights, x * n - tx, y * n - ty);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

const GroundSampler::Entry& GroundSampler::entry(const CanonicalTileID& id) {
    if (!rollScheduled) {
        // The pass ends when the run loop next turns: what it read is kept through the next one
        rollScheduled = true;
        if (auto* scheduler = Scheduler::GetCurrent(false)) {
            scheduler->schedule([weak = std::weak_ptr<GroundSampler*>(self)] {
                if (const auto held = weak.lock(); held && *held) {
                    GroundSampler& sampler = **held;
                    sampler.read = std::move(sampler.reading);
                    sampler.reading.clear();
                    sampler.rollScheduled = false;
                }
            });
        }
    }
    reading.insert(id);
    if (const auto found = index.find(id); found != index.end()) {
        tiles.splice(tiles.end(), tiles, found->second);
        return found->second->second;
    }
    tiles.emplace_back(id, Loading{});
    index[id] = std::prev(tiles.end());
    load(id, [weak = std::weak_ptr<GroundSampler*>(self), id](LoadedHeights loaded) {
        if (const auto held = weak.lock(); held && *held) {
            if (loaded.failed) {
                (*held)->forget(id);
            } else {
                (*held)->settle(id, loaded.heights ? Entry{std::move(*loaded.heights)} : Entry{Missing{}});
            }
        }
    });
    // The loader may have answered at once, or failed and been forgotten
    static const Entry loading{Loading{}};
    const auto after = index.find(id);
    return after != index.end() ? after->second->second : loading;
}

void GroundSampler::forget(const CanonicalTileID& id) {
    if (const auto found = index.find(id); found != index.end()) {
        tiles.erase(found->second);
        index.erase(found);
    }
}

void GroundSampler::settle(const CanonicalTileID& id, Entry settled) {
    const auto found = index.find(id);
    if (found == index.end()) {
        return;
    }
    found->second->second = std::move(settled);
    for (auto it = tiles.begin(); it != tiles.end() && tiles.size() > options.capacity;) {
        const auto& [key, held] = *it;
        if (key != id && !std::holds_alternative<Loading>(held) && !read.contains(key) && !reading.contains(key)) {
            index.erase(key);
            it = tiles.erase(it);
        } else {
            ++it;
        }
    }
    if (options.onLoad) options.onLoad();
}

} // namespace terrain
} // namespace mln
