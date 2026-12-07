#include <mln/landmarks/landmarks.hpp>

#include <algorithm>
#include <map>
#include <string>

namespace mln {
namespace landmarks {

namespace {

Batch merge(const std::vector<const objects::GlbPrimitive*>& primitives) {
    Batch batch;
    batch.primitives = primitives;
    std::size_t vertices = 0, indices = 0;
    bool flood = false;
    for (const auto* p : primitives) {
        vertices += p->position.size() / 3;
        indices += p->index.size();
        flood = flood || !p->floodlight.empty();
    }
    batch.position.reserve(vertices * 3);
    batch.normal.reserve(vertices * 3);
    batch.material.reserve(vertices);
    batch.index.reserve(indices);
    if (flood) batch.floodlight.assign(vertices, 0);
    std::size_t v = 0;
    for (std::size_t m = 0; m < primitives.size(); m++) {
        const auto& p = *primitives[m];
        const std::size_t count = p.position.size() / 3;
        batch.position.insert(batch.position.end(), p.position.begin(), p.position.end());
        batch.normal.insert(batch.normal.end(), p.normal.begin(), p.normal.end());
        batch.material.insert(batch.material.end(), count, static_cast<float>(m));
        if (!p.floodlight.empty()) std::ranges::copy(p.floodlight, batch.floodlight.begin() + v);
        for (const auto i : p.index) batch.index.push_back(i + static_cast<uint32_t>(v));
        v += count;
    }
    if (primitives.size() == 1) batch.uv = primitives[0]->uv;
    batch.opacity = opacityOf(*primitives[0]);
    return batch;
}

} // namespace

float opacityOf(const objects::GlbPrimitive& p) {
    return p.alphaMode == "BLEND" && !p.image ? std::clamp(p.color[3], 0.0f, 1.0f) : 1.0f;
}

std::vector<Batch> batchPrimitives(const std::vector<objects::GlbPrimitive>& primitives) {
    // Keys in the order they were first met, as a JavaScript Map keeps them.
    std::vector<std::string> keys;
    std::map<std::string, std::vector<std::vector<const objects::GlbPrimitive*>>> groups;
    std::vector<std::vector<const objects::GlbPrimitive*>> alone;
    for (const auto& p : primitives) {
        if (p.image && !p.uv.empty()) {
            alone.push_back({&p});
            continue;
        }
        const std::string key = std::to_string(p.node) + ":" + (p.doubleSided ? "1" : "0") + ":" +
                                std::to_string(opacityOf(p));
        auto [it, added] = groups.try_emplace(key);
        if (added) keys.push_back(key);
        auto& runs = it->second;
        if (!runs.empty() && runs.back().size() < maxBatchMaterials) {
            runs.back().push_back(&p);
        } else {
            runs.push_back({&p});
        }
    }
    std::vector<Batch> out;
    for (const auto& key : keys) {
        for (const auto& run : groups[key]) out.push_back(merge(run));
    }
    for (const auto& run : alone) out.push_back(merge(run));
    return out;
}

} // namespace landmarks
} // namespace mln
