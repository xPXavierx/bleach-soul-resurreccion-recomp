#pragma once
#include "camera.h"
#include <array>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace temporal {
// The depth compute samples floor((pixel + 0.5) * samplesPerPixel).
// An even integer source grid selects the subsample to the right of centre.
inline float depthSampleOffset(unsigned sourceExtent, unsigned outputExtent) {
    if (!outputExtent || sourceExtent % outputExtent)
        return 0.f;
    const unsigned samples = sourceExtent / outputExtent;
    return samples && samples % 2 == 0 ? .5f / samples : 0.f;
}
using ClipPoint = std::array<float, 4>;
struct MotionVertex {
    ClipPoint now, before;
};
struct MeshKey {
    uint32_t uv;
    uint64_t program, texture;
    bool operator==(const MeshKey &b) const {
        return uv == b.uv && program == b.program && texture == b.texture;
    }
};
struct MeshHash {
    size_t operator()(const MeshKey &k) const {
        return size_t((uint64_t(k.uv) * 0x9e3779b185ebca87ULL) ^ k.program ^ (k.texture + (k.program >> 23)));
    }
};
struct MeshPose {
    unsigned first = 0;
    bool ambiguous = false;
    std::vector<ClipPoint> points;
    std::vector<unsigned> indices;
};
inline void appendMotion(const MeshPose &now, const MeshPose &old, std::vector<MotionVertex> &vertices,
                         std::vector<unsigned> &indices) {
    const unsigned begin = std::max(now.first, old.first);
    const unsigned end =
        std::min(now.first + unsigned(now.points.size()), old.first + unsigned(old.points.size()));
    if (end <= begin)
        return;
    const unsigned base = unsigned(vertices.size());
    for (unsigned i = begin; i < end; ++i)
        vertices.push_back({now.points[i - now.first], old.points[i - old.first]});
    for (size_t j = 0; j < now.indices.size(); j += 3) {
        unsigned a = now.indices[j], b = now.indices[j + 1], c = now.indices[j + 2];
        if (std::min({a, b, c}) < begin || std::max({a, b, c}) >= end)
            continue;
        indices.insert(indices.end(), {base + (a - begin), base + (b - begin), base + (c - begin)});
    }
}
class MotionHistory {
    using Poses = std::unordered_map<MeshKey, MeshPose, MeshHash>;
    Poses current, previous;
    unsigned stored = 0, indexCount = 0;

  public:
    static constexpr unsigned vertexLimit = 262144, indexLimit = 1048576;
    void record(MeshKey key, const Matrix &transform, const unsigned char *data, unsigned stride,
                unsigned first, unsigned length, const unsigned *indices, unsigned n) {
        if (!length || length > 8192 || n < 3 || n % 3 || n > indexLimit || current.size() >= 4096)
            return;
        auto [it, inserted] = current.try_emplace(key);
        MeshPose &pose = it->second;
        if (!inserted) {
            pose.ambiguous = true;
            return;
        }
        if (length > vertexLimit - stored || n > indexLimit - indexCount)
            return;
        stored += length;
        indexCount += n;
        pose.first = first;
        pose.points.resize(length);
        for (unsigned i = 0; i < length; ++i) {
            float xyz[3];
            for (int lane = 0; lane < 3; ++lane) {
                const unsigned char *p = data + size_t(i) * stride + lane * 4;
                uint32_t u = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
                std::memcpy(xyz + lane, &u, 4);
            }
            for (int r = 0; r < 4; ++r) {
                auto row = transform.m[r];
                pose.points[i][r] = row[0] * xyz[0] + row[1] * xyz[1] + row[2] * xyz[2] + row[3];
            }
        }
        pose.indices.assign(indices, indices + n);
    }
    void build(std::vector<MotionVertex> &vertices, std::vector<unsigned> &indices) const {
        vertices.clear();
        indices.clear();
        for (const auto &[key, now] : current) {
            auto found = previous.find(key);
            if (now.ambiguous || found == previous.end() || found->second.ambiguous)
                continue;
            const auto &old = found->second;
            appendMotion(now, old, vertices, indices);
        }
    }
    void finish(bool valid) {
        previous.clear();
        if (valid)
            previous.swap(current);
        current.clear();
        stored = indexCount = 0;
    }
};
} // namespace temporal
