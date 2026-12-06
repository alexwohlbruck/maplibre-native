#include <mln/decks/tile_pieces.hpp>

#include <mln/util/logging.hpp>

#include <mutex>
#include <span>
#include <stdexcept>
#include <unordered_map>

namespace mln {
namespace decks {

namespace {

struct Entry {
    std::weak_ptr<const std::string> data;
    std::weak_ptr<const TilePieces> pieces;
};

class Cache {
public:
    std::shared_ptr<const TilePieces> find(const std::shared_ptr<const std::string>& data) {
        const std::lock_guard lock(mutex);
        const auto it = entries.find(data.get());
        return it != entries.end() && it->second.data.lock() == data ? it->second.pieces.lock() : nullptr;
    }

    void insert(const std::shared_ptr<const std::string>& data, const std::shared_ptr<const TilePieces>& pieces) {
        const std::lock_guard lock(mutex);
        std::erase_if(entries, [](const auto& entry) { return entry.second.pieces.expired(); });
        entries[data.get()] = {.data = data, .pieces = pieces};
    }

private:
    std::mutex mutex;
    std::unordered_map<const std::string*, Entry> entries;
};

Cache& cache() {
    static Cache instance;
    return instance;
}

} // namespace

std::shared_ptr<const TilePieces> readTilePieces(const std::shared_ptr<const std::string>& data) {
    if (!data) return nullptr;
    if (auto cached = cache().find(data)) return cached;

    const std::span bytes{reinterpret_cast<const uint8_t*>(data->data()), data->size()};
    auto pieces = std::make_shared<TilePieces>();
    try {
        const auto payload = deckField(bytes);
        if (!payload) return nullptr;
        pieces->tile = decodeDeckTile(*payload);
    } catch (const std::exception& error) {
        pieces->error = error.what();
        Log::Warning(Event::ParseTile, std::string("Deck pieces: ") + error.what());
    }
    cache().insert(data, pieces);
    return pieces;
}

} // namespace decks
} // namespace mln
