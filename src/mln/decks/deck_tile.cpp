#include <mln/decks/deck_tile.hpp>

#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace mln {
namespace decks {

namespace {

constexpr uint32_t magic = 0x31544442; // "BDT1"

constexpr std::size_t align4(std::size_t n) {
    return (n + 3) / 4 * 4;
}

uint32_t readUint32(const uint8_t* bytes) {
    uint32_t value;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

[[noreturn]] void invalidHeader() {
    throw std::runtime_error("Invalid deck tile header");
}

std::vector<std::string> strings(const JSValue& value) {
    std::vector<std::string> out;
    out.reserve(value.Size());
    for (const auto& item : value.GetArray()) {
        if (!item.IsString()) invalidHeader();
        out.emplace_back(item.GetString(), item.GetStringLength());
    }
    return out;
}

} // namespace

std::optional<std::span<const uint8_t>> deckField(std::span<const uint8_t> tile) {
    std::size_t at = 0;
    const auto varint = [&]() -> uint64_t {
        uint64_t value = 0;
        for (unsigned shift = 0; at < tile.size() && shift < 64; shift += 7) {
            const uint8_t b = tile[at++];
            value |= static_cast<uint64_t>(b & 0x7f) << shift;
            if (b < 0x80) return value;
        }
        throw std::runtime_error("Truncated vector tile");
    };
    while (at < tile.size()) {
        const uint64_t key = varint();
        const uint64_t field = key >> 3;
        switch (key & 7) {
            case 2: {
                const uint64_t length = std::min<uint64_t>(varint(), tile.size() - at);
                if (field == deckTileField) return tile.subspan(at, length);
                at += length;
                break;
            }
            case 0:
                varint();
                break;
            case 1:
                at += 8;
                break;
            case 5:
                at += 4;
                break;
            default:
                return std::nullopt;
        }
    }
    return std::nullopt;
}

DeckTile decodeDeckTile(std::span<const uint8_t> payload) {
    if (payload.size() < 8 || readUint32(payload.data()) != magic) throw std::runtime_error("Unsupported deck tile");
    const uint32_t length = readUint32(payload.data() + 4);
    if (length > payload.size() - 8) invalidHeader();

    JSDocument header;
    header.Parse<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<const char*>(payload.data() + 8), length);
    if (header.HasParseError() || !header.IsObject()) invalidHeader();
    const auto decks = header.FindMember("decks");
    const auto lengths = header.FindMember("lengths");
    const auto failed = header.FindMember("failed");
    if (decks == header.MemberEnd() || !decks->value.IsArray() || lengths == header.MemberEnd() ||
        !lengths->value.IsArray() || decks->value.Size() != lengths->value.Size() ||
        (failed != header.MemberEnd() && !failed->value.IsArray())) {
        invalidHeader();
    }

    DeckTile tile{.pieces = {},
                  .failed = failed == header.MemberEnd() ? std::vector<std::string>{} : strings(failed->value)};
    const std::vector<std::string> files = strings(decks->value);
    std::size_t at = align4(8 + std::size_t{length});
    tile.pieces.reserve(files.size());
    for (rapidjson::SizeType i = 0; i < files.size(); i++) {
        const JSValue& size = lengths->value[i];
        if (!size.IsUint64() || at > payload.size() || size.GetUint64() > payload.size() - at) invalidHeader();
        const auto bytes = payload.subspan(at, static_cast<std::size_t>(size.GetUint64()));
        tile.pieces.push_back({.file = files[i], .mesh = decodeMesh(bytes)});
        at += align4(bytes.size());
    }
    return tile;
}

} // namespace decks
} // namespace mln
