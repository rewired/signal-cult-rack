#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace sc {

// Source IDs are persistent. Labels and menu order may change between scenes.
struct AttributeDescriptor {
    std::string id;
    std::string label;
};

enum class MappingMode { Add, Modulate };

struct AttributeMapping {
    std::string source;
    MappingMode mode = MappingMode::Add;
    bool bipolar = true;

    bool operator==(const AttributeMapping& other) const {
        return source == other.source && mode == other.mode && bipolar == other.bipolar;
    }
};

// Resolve outside process(). Rebuild whenever the provider changes its schema.
// Pass normalized samples, the unbounded signed CV offset and a separate native amount.
struct ResolvedAttribute {
    int column = -1;
    MappingMode mode = MappingMode::Add;
    bool bipolar = true;

    float evaluate(float base, float cv, float sample, float amount) const noexcept {
        const float safeBase = std::isfinite(base) ? base : 0.f;
        const float safeCv = std::isfinite(cv) ? cv : 0.f;
        float value = safeBase + safeCv;
        if (column >= 0 && std::isfinite(sample) && std::isfinite(amount)) {
            const float u = std::clamp(sample, 0.f, 1.f);
            const float weight = (bipolar ? 2.f * u - 1.f : u) * std::clamp(amount, -1.f, 1.f);
            value += weight * (mode == MappingMode::Add ? (bipolar ? .5f : 1.f) : safeCv);
        }
        return std::clamp(value, 0.f, 1.f);
    }
};

inline ResolvedAttribute resolveAttribute(const AttributeMapping& mapping,
                                          const std::vector<AttributeDescriptor>& schema) {
    if (!mapping.source.empty()) {
        for (size_t i = 0; i < schema.size(); ++i)
            if (schema[i].id == mapping.source)
                return {static_cast<int>(i), mapping.mode, mapping.bipolar};
    }
    return {};
}

} // namespace sc
