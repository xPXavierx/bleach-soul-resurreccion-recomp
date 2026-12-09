#include "../framegen/outline_motion.h"
#include <array>
#include <cstdio>
using temporal::Camera;
using temporal::Matrix;
using Point = std::array<float, 4>;

static Point transformPoint(const Matrix &matrix, const Point &p) {
    Point result{};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            result[r] += matrix.m[r][c] * p[c];
    return result;
}
static bool checkSkinnedMotion() {
    temporal::MotionHistory history;
    const temporal::MeshKey key{1024, 2, 3};
    Matrix identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    auto moved = identity;
    moved.m[0][3] = .25f;
    // Original vertex IDs 7..10. Big-endian x = 1, 2, 3, 4.
    unsigned char positions[48]{};
    unsigned char x[][2] = {{0x3f, 0x80}, {0x40, 0}, {0x40, 0x40}, {0x40, 0x80}};
    for (int i = 0; i < 4; ++i)
        std::memcpy(positions + i * 12, x[i], 2);
    unsigned order[] = {8, 10, 9, 7, 8, 9};
    std::vector<temporal::MotionVertex> vertices;
    std::vector<unsigned> indices;
    history.record(key, identity, positions, 12, 7, 4, order, 6);
    history.finish(true);
    positions[12] = 0x41; // Vertex 8 moves from x=2 to x=8 before the camera moves.
    history.record(key, moved, positions + 12, 12, 8, 3, order, 6);
    history.build(vertices, indices);
    if (indices != std::vector<unsigned>{0, 2, 1} || vertices.size() != 3 || vertices[0].before[0] != 2 ||
        vertices[0].now[0] != 8.25f)
        return false;
    history.record(key, moved, positions + 12, 12, 8, 3, order, 6);
    history.build(vertices, indices);
    if (!indices.empty())
        return false;
    history.finish(true);
    history.record(key, identity, positions, 12, 7, 4, order, 6);
    history.build(vertices, indices);
    if (!indices.empty())
        return false;
    history.finish(false);
    history.record(key, identity, positions, 12, 7, 4, order, 6);
    history.build(vertices, indices);
    return indices.empty();
}
static bool checkOutlineMotion() {
    temporal::OutlineTransform t{};
    for (unsigned i = 0; i < 4; ++i)
        t.raw.m[i][i] = 1;
    t.viewport[0] = 2;
    t.viewport[1] = t.viewport[2] = 1;
    t.viewport[4] = .25f;
    t.viewNormal[0][0] = t.viewNormal[1][1] = 1;
    t.amount[0] = .25f;
    t.amount[2] = .5f;
    t.blend = .5f;
    const float p[] = {2, 3, 4}, n[] = {4, 0, 0}, zero[] = {0, 0, 0};
    if (t.project(p, n) != Point{5, 3, 4, 1} || t.project(p, zero) != Point{4.25f, 3, 4, 1})
        return false;
    std::vector<unsigned> ids;
    for (unsigned i = 0; i < 50; ++i)
        ids.insert(ids.end(), {i, i + 1, i + 2});
    auto visible = ids;
    visible.erase(visible.begin() + 15, visible.begin() + 18);
    temporal::OutlineHistory history;
    float x = 1;
    auto position = [&](unsigned i) { return Point{float(i) + x, 0, 0, 1}; };
    history.record(0, 52, ids.data(), unsigned(ids.size()), position);
    history.finish(true);
    x = 2;
    history.record(0, 52, visible.data(), unsigned(visible.size()), position);
    std::vector<temporal::MotionVertex> vertices;
    std::vector<unsigned> res;
    history.append(vertices, res);
    if (res != visible || vertices[17].now[0] != 19 || vertices[17].before[0] != 18)
        return false;
    // Two current instances claim the same old mesh. Neither can identify it.
    history.record(0, 52, ids.data(), unsigned(ids.size()), position);
    vertices.clear();
    res.clear();
    history.append(vertices, res);
    if (!res.empty())
        return false;
    history.finish(true);
    history.record(0, 52, ids.data(), unsigned(ids.size()), position);
    history.append(vertices, res);
    if (!res.empty())
        return false;
    history.finish(false);
    history.record(0, 52, ids.data(), unsigned(ids.size()), position);
    history.append(vertices, res);
    return res.empty();
}
int main() {
    if (temporal::depthSampleOffset(7680,3840)!=.25f || temporal::depthSampleOffset(2160,2160)!=0 ||
        temporal::depthSampleOffset(15360,3840)!=.125f || temporal::depthSampleOffset(3840,1280)!=0)
        return 9;
    if (!checkOutlineMotion())
        return 8;
    if (!checkSkinnedMotion())
        return 7;
    constexpr float nearPlane = .5f, farPlane = 128.f;
    const float a = farPlane / (farPlane - nearPlane);
    Matrix projection{{{1.25f, 0, .13f, 0}, {0, 2.f, -.08f, 0}, {0, 0, a, -nearPlane * a}, {0, 0, 1, 0}}};
    Matrix view{{{0, 0, -1, 3}, {0, 1, 0, -2}, {1, 0, 0, -1}, {0, 0, 0, 1}}};
    Camera previous{}, current{};
    if (!temporal::camera(temporal::product(projection, view), previous))
        return 1;
    if (std::abs(previous.nearZ - nearPlane) > .0001f || std::abs(previous.farZ - farPlane) > .01f ||
        std::abs(previous.position[0] - 1.f) > .0001f || std::abs(previous.position[1] - 2.f) > .0001f ||
        std::abs(previous.position[2] - 3.f) > .0001f)
        return 2;
    view.m[0][3] += .5f;
    if (!temporal::camera(temporal::product(projection, view), current))
        return 3;
    const Point point{16, 3, 5, 1};
    auto prev = transformPoint(previous.clip, point), now = transformPoint(current.clip, point);
    auto reprojected = transformPoint(temporal::product(previous.clip, current.inverseClip), now);
    for (int i = 0; i < 3; ++i)
        if (std::abs(prev[i] / prev[3] - reprojected[i] / reprojected[3]) > .0001f)
            return 4;
    // Current-to-previous UV motion is leftward for this horizontal camera move.
    if (!(.5f * (prev[0] / prev[3] - now[0] / now[3]) < 0))
        return 5;
    if (temporal::camera(Matrix{}, current) || temporal::camera(view, current))
        return 6;
    puts("Camera projection, skinned motion, outline extrusion, topology and history reset passed");
    return 0;
}
