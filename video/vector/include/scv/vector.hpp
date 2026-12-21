#pragma once
#include "geometry.hpp"
#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace scv {

using Id = std::uint64_t;
constexpr size_t noParent = size_t(-1);
constexpr size_t group = size_t(-1);
constexpr size_t maxRows = 100000, maxPoints = 1000000, maxDepth = 64;

inline Id mix(Id x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

inline float randomUnit(Id id, Id seed) {
    return float(mix(id ^ mix(seed)) >> 40) / 16777216.f;
}

// Parts share outlines while their enclosing row owns one pivot and one mapping.
struct Part {
    size_t geometry;
    Affine placement;
    uint32_t glyph = 0, cluster = 0;
};

struct Row {
    Id id;
    size_t geometry;
    size_t parent = noParent; // Parents precede children.
    std::shared_ptr<const std::vector<Part>> parts = nullptr;
};

enum class Domain { Scene, Object, Instance };

struct Column {
    Domain domain;
    std::vector<float> values;
    float at(size_t i) const { return values.at(domain == Domain::Scene ? 0 : i); }
};

struct TextSource {
    std::string utf8, face;
    std::unordered_map<std::string,float> variations;
};

struct Topology {
    std::vector<Geometry> library;
    std::vector<Row> rows;
    std::shared_ptr<const TextSource> text = nullptr;
};

// Process-local cache tokens only. Never feed these into saved IDs, time or random seeds.
inline Id nextRevision() {
    static std::atomic<Id> serial{1};
    return serial.fetch_add(1, std::memory_order_relaxed);
}

struct Revisions {
    Id topology = nextRevision(), transforms = nextRevision(), schema = 0, attributes = 0;
};

class Scene {
    using Matrices = std::vector<Affine>;
    std::shared_ptr<const Topology> topology_;
    std::shared_ptr<const Matrices> local_;
    std::unordered_map<std::string, std::shared_ptr<const Column>> columns_;
    Revisions revision_;

    void put(const std::string& key, Column column) {
        const auto* old = find(key);
        if (!old || old->domain != column.domain)
            revision_.schema = nextRevision();
        columns_[key] = std::make_shared<const Column>(std::move(column));
        revision_.attributes = nextRevision();
    }

public:
    explicit Scene(Topology topology = {}, Id seed = 0) {
        const size_t n = topology.rows.size();
        if (n > maxRows || topology.library.size() > maxRows)
            throw std::length_error("Scene row or geometry limit");
        size_t points = 0;
        for (const auto& geometry : topology.library) {
            for (const auto& path : geometry.paths) {
                if (!path.start.finite())
                    throw std::invalid_argument("Invalid path start");
                if (++points > maxPoints)
                    throw std::length_error("Path point limit");
                for (const auto& s : path.segments) {
                    if (!s.end.finite() || !s.c1.finite() || !s.c2.finite())
                        throw std::invalid_argument("Invalid segment");
                    points += s.type == Segment::Type::Line ? 1 : s.type == Segment::Type::Quadratic ? 2 : 3;
                    if (points > maxPoints)
                        throw std::length_error("Path point limit");
                }
            }
        }
        size_t parts = 0;
        std::vector<size_t> depth(n);
        std::unordered_set<Id> ids;
        Column index{Domain::Object, {}}, random{Domain::Object, {}};
        for (size_t i = 0; i < n; ++i) {
            const Row& r = topology.rows[i];
            if (!ids.insert(r.id).second || (r.geometry != group && r.geometry >= topology.library.size()))
                throw std::invalid_argument("Duplicate ID or invalid geometry");
            if (r.parts) {
                if ((parts += r.parts->size()) > maxRows)
                    throw std::length_error("Part limit");
                for (const auto& part : *r.parts)
                    if (part.geometry >= topology.library.size() || !part.placement.finite())
                        throw std::invalid_argument("Invalid part");
            }
            if (r.parent != noParent && r.parent >= i)
                throw std::invalid_argument("Invalid parent order");
            depth[i] = r.parent == noParent ? 1 : depth[r.parent] + 1;
            if (depth[i] > maxDepth)
                throw std::length_error("Hierarchy depth limit");
            index.values.push_back(n == 1 ? .5f : float(i) / float(n-1));
            random.values.push_back(randomUnit(r.id, seed));
        }
        topology_ = std::make_shared<const Topology>(std::move(topology));
        local_ = std::make_shared<const Matrices>(n);
        put("index", std::move(index));
        put("random", std::move(random));
        put("selection", {Domain::Scene, {1.f}});
    }

    size_t size() const { return topology_->rows.size(); }
    const Topology& topology() const { return *topology_; }
    const Revisions& revisions() const { return revision_; }
    const Column* find(const std::string& key) const {
        auto it = columns_.find(key);
        return it == columns_.end() ? nullptr : it->second.get();
    }

    Scene with(const std::string& key, Column column) const {
        if (key.empty() || key == "index" || key == "random" ||
            column.values.size() != (column.domain == Domain::Scene ? 1 : size()))
            throw std::invalid_argument("Invalid attribute name or cardinality");
        for (float& v : column.values) {
            if (!std::isfinite(v))
                throw std::invalid_argument("Non-finite attribute");
            if (key == "selection")
                v = std::clamp(v, 0.f, 1.f);
        }
        Scene out = *this;
        out.put(key, std::move(column));
        return out;
    }

    // Read only from this snapshot. Apply selection once, in object-local coordinates.
    template <class Fn>
    Scene transform(Fn change) const {
        const auto& selection = *find("selection");
        auto next = std::make_shared<Matrices>(*local_);
        for (size_t i = 0; i < size(); ++i) {
            const auto weight = selection.at(i);
            if (weight == 0.f)
                continue;
            (*next)[i] = (*local_)[i] * change(i).matrix(weight);
            if (!(*next)[i].finite())
                throw std::invalid_argument("Non-finite transform");
        }
        Scene out = *this;
        out.local_ = std::move(next);
        out.revision_.transforms = nextRevision();
        return out;
    }

    // Replicate a whole input scene. Keep shared outlines, remap parents within
    // each copy and regenerate only the built-in identity-dependent columns.
    template <class Placement>
    Scene replicate(size_t count, Id seed, Placement placement) const {
        if (!size() || !count)
            return Scene{};
        if (count > maxRows / size())
            throw std::length_error("Instance limit");
        size_t parts = 0;
        for (const auto& row : topology_->rows)
            if (row.parts) parts += row.parts->size();
        if (parts && count > maxRows / parts)
            throw std::length_error("Replicated part limit");
        Topology t{topology_->library, {}, topology_->text};
        t.rows.reserve(count * size());
        auto matrices = std::make_shared<Matrices>();
        matrices->reserve(count * size());
        for (size_t copy = 0; copy < count; ++copy) {
            const auto pose = placement(copy);
            for (size_t i = 0; i < size(); ++i) {
                auto row = topology_->rows[i];
                // Keep the copy coordinate distinct from IDs derived from mix(index).
                row.id = mix(row.id ^ mix(copy + (row.parts ? 0x7265706c696361ULL : 0)));
                auto matrix = (*local_)[i];
                if (row.parent == noParent)
                    matrix = pose * matrix;
                else
                    row.parent += copy * size();
                if (!matrix.finite())
                    throw std::invalid_argument("Invalid instance transform");
                matrices->push_back(matrix);
                t.rows.push_back(row);
            }
        }
        Scene out(std::move(t), seed);
        out.local_ = matrices;
        for (const auto& entry : columns_) {
            if (entry.first == "index" || entry.first == "random")
                continue;
            const auto& col = *entry.second;
            if (col.domain == Domain::Scene) {
                out.columns_[entry.first] = entry.second;
                continue;
            }
            Column result{col.domain, {}};
            result.values.reserve(out.size());
            for (size_t i = 0; i < count; ++i)
                result.values.insert(result.values.end(), col.values.begin(), col.values.end());
            out.put(entry.first, std::move(result));
        }
        return out;
    }

    Matrices world() const {
        auto result = *local_;
        for (size_t i = 0; i < size(); ++i) {
            const auto parent = topology_->rows[i].parent;
            if (parent != noParent) {
                result[i] = result[parent] * result[i];
                if (!result[i].finite())
                    throw std::overflow_error("World transform overflow");
            }
        }
        return result;
    }
};

inline Scene grid(Geometry shape, size_t columns, size_t rows, Vec spacing, Id source, Id seed) {
    if (!columns || !rows)
        return Scene{};
    if (columns > maxRows / rows)
        throw std::length_error("Instance limit");
    Topology t;
    t.library.push_back(std::move(shape));
    t.rows.reserve(columns*rows);
    for (size_t y = 0; y < rows; ++y)
        for (size_t x = 0; x < columns; ++x)
            t.rows.push_back({mix(source ^ mix((Id(y) << 32) | x)), 0});
    return Scene(std::move(t), seed).transform([=](size_t i) {
        return Transform{{(double(i % columns) - .5*(columns-1))*spacing.x,
                          (.5*(rows-1) - double(i / columns))*spacing.y}};
    });
}

} // namespace scv
