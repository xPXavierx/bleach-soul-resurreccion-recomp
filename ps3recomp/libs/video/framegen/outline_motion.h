#pragma once
#include "geometry_motion.h"

namespace temporal {
// The black ink pass binds no UV stream. The SPU emits a different visible subset
// of the same original triangles each frame into a rotating index buffer.
struct OutlineTopology {
    static constexpr unsigned capacity = 32;
    std::array<uint64_t, capacity> sample{};
    unsigned count = 0;

    void add(unsigned a, unsigned b, unsigned c) {
        uint64_t hash = (uint64_t(a) * 0x9e3779b185ebca87ULL + b) * 0xc2b2ae3d27d4eb4fULL + c;
        hash ^= hash >> 30;
        hash *= 0xbf58476d1ce4e5b9ULL;
        hash ^= hash >> 27;
        hash *= 0x94d049bb133111ebULL;
        hash ^= hash >> 31;
        if (count == capacity && hash >= sample.back())
            return;
        auto end = sample.begin() + count;
        auto at = std::lower_bound(sample.begin(), end, hash);
        if (at != end && *at == hash)
            return;
        if (count < capacity)
            ++count;
        std::move_backward(at, sample.begin() + count - 1, sample.begin() + count);
        *at = hash;
    }
    bool matches(const OutlineTopology &other) const {
        const unsigned limit = std::min(count, other.count);
        if (limit < 4)
            return false;
        unsigned i = 0, j = 0, common = 0;
        while (i < count && j < other.count) {
            if (sample[i] < other.sample[j])
                ++i;
            else if (other.sample[j] < sample[i])
                ++j;
            else {
                ++common;
                ++i;
                ++j;
            }
        }
        return common * 4 >= std::max(count, other.count) * 3;
    }
};

struct OutlineTransform {
    Matrix raw;
    float viewNormal[2][4];
    float amount[3], blend, viewport[8];
    ClipPoint project(const float *position, const float *normal) const {
        const float nx = dot(normal, viewNormal[0]), ny = dot(normal, viewNormal[1]);
        const float screenLength = std::sqrt(std::max(nx * nx + ny * ny, 1.e-10f));
        const float offset = amount[2] / std::sqrt(std::max(dot(normal, normal), 1.e-10f));
        ClipPoint base{}, shell{};
        for (unsigned r = 0; r < 4; ++r) {
            base[r] = dot(raw.m[r], position) + raw.m[r][3];
            shell[r] = base[r] + dot(raw.m[r], normal) * offset;
        }
        base[0] += nx / screenLength * amount[0] * base[3];
        base[1] += ny / screenLength * amount[1] * base[3];
        ClipPoint clip{};
        for (unsigned r = 0; r < 4; ++r)
            clip[r] = shell[r] + (base[r] - shell[r]) * blend;
        for (unsigned r = 0; r < 3; ++r)
            clip[r] = clip[r] * viewport[r] + clip[3] * viewport[4 + r];
        return clip;
    }
};

class OutlineHistory {
    struct Shape {
        OutlineTopology topology;
        MeshPose pose;
    };
    std::vector<Shape> current, previous;
    unsigned points = 0, indices = 0;
    static constexpr unsigned maxShapes = 128, maxPoints = 65536, maxIndices = 393216;
    bool incomplete = false;

  public:
    template <class Project>
    void record(unsigned first, unsigned length, const unsigned *ids, unsigned n, const Project &project) {
        if (!length || n < 3 || n % 3 || incomplete)
            return;
        if (current.size() >= maxShapes || length > 8192 || length > maxPoints - points ||
            n > maxIndices - indices) {
            incomplete = true;
            return;
        }
        points += length;
        indices += n;
        auto &shape = current.emplace_back();
        for (unsigned i = 0; i < n; i += 3)
            shape.topology.add(ids[i], ids[i + 1], ids[i + 2]);
        shape.pose.first = first;
        shape.pose.indices.assign(ids, ids + n);
        shape.pose.points.resize(length);
        for (unsigned i = 0; i < length; ++i)
            shape.pose.points[i] = project(i);
    }
    void append(std::vector<MotionVertex> &vertices, std::vector<unsigned> &out) const {
        if (incomplete || previous.empty())
            return;
        std::array<unsigned, maxShapes> claims{};
        std::array<int, maxShapes> match{};
        for (unsigned i = 0; i < current.size(); ++i) {
            int index = -1;
            for (unsigned j = 0; j < previous.size(); ++j) {
                if (!current[i].topology.matches(previous[j].topology))
                    continue;
                ++claims[j];
                index = index == -1 ? int(j) : -2;
            }
            match[i] = index;
        }
        for (unsigned i = 0; i < current.size(); ++i) {
            int j = match[i];
            if (j >= 0 && claims[j] == 1)
                appendMotion(current[i].pose, previous[j].pose, vertices, out);
        }
    }
    void finish(bool valid) {
        previous.clear();
        if (valid && !incomplete)
            previous.swap(current);
        current.clear();
        points = indices = 0;
        incomplete = false;
    }
};
} // namespace temporal
