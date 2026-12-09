#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
namespace temporal {
struct Matrix {
    float m[4][4]{};
};
inline Matrix product(const Matrix &a, const Matrix &b) {
    Matrix out{};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 4; ++k)
                out.m[r][c] += a.m[r][k] * b.m[k][c];
    return out;
}
inline bool inverse(const Matrix &in, Matrix &out) {
    double a[4][8]{};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j)
            a[i][j] = in.m[i][j];
        a[i][4 + i] = 1;
    }
    for (int i = 0; i < 4; ++i) {
        int p = i;
        for (int r = i + 1; r < 4; ++r)
            if (std::abs(a[r][i]) > std::abs(a[p][i]))
                p = r;
        if (!std::isfinite(a[p][i]) || std::abs(a[p][i]) < 1e-9)
            return false;
        for (int c = 0; c < 8; ++c)
            std::swap(a[p][c], a[i][c]);
        const double s = a[i][i];
        for (double &v : a[i])
            v /= s;
        for (int r = 0; r < 4; ++r)
            if (r != i) {
                const double f = a[r][i];
                for (int c = 0; c < 8; ++c)
                    a[r][c] -= f * a[i][c];
            }
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            out.m[i][j] = (float)a[i][4 + j];
    return true;
}
struct Camera {
    Matrix clip{}, inverseClip{}, projection{}, inverseProjection{};
    float right[3]{}, up[3]{}, forward[3]{}, position[3]{}, nearZ{}, farZ{}, fov{};
};
inline float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// Decompose the game's perspective transform after its RSX viewport correction.
// Rows 0/1 may contain an off-centre projection; row 3 measures view-space distance.
inline bool camera(const Matrix &m, Camera &c) {
    float len = std::sqrt(dot(m.m[3], m.m[3]));
    if (!(len > 0.0001f) || !inverse(m, c.inverseClip))
        return false;
    c.clip = m;
    for (int i = 0; i < 3; ++i)
        c.forward[i] = m.m[3][i] / len;
    float t[3]{};
    for (int r = 0; r < 2; ++r) {
        auto axis = r ? c.up : c.right;
        float shift = dot(m.m[r], c.forward) / len;
        for (int i = 0; i < 3; ++i)
            axis[i] = m.m[r][i] / len - shift * c.forward[i];
        float scale = std::sqrt(dot(axis, axis));
        if (!(scale > 0.01f))
            return false;
        for (int i = 0; i < 3; ++i)
            axis[i] /= scale;
        c.projection.m[r][r] = scale;
        c.projection.m[r][2] = shift;
        t[r] = (m.m[r][3] - shift * m.m[3][3]) / (len * scale);
    }
    if (std::abs(dot(c.right, c.up)) > 0.02f)
        return false;
    t[2] = m.m[3][3] / len;
    for (int i = 0; i < 3; ++i)
        c.position[i] = -t[0] * c.right[i] - t[1] * c.up[i] - t[2] * c.forward[i];
    const double a = dot(m.m[2], c.forward) / len, b = m.m[2][3] / len - a * t[2];
    c.nearZ = float(-b / a);
    c.farZ = float(b / (1 - a));
    if (!(c.nearZ > 0 && c.farZ > c.nearZ && std::isfinite(c.farZ)))
        return false;
    c.projection.m[2][2] = (float)a;
    c.projection.m[2][3] = (float)b;
    c.projection.m[3][2] = 1;
    c.fov = 2 * std::atan(1 / c.projection.m[1][1]);
    return inverse(c.projection, c.inverseProjection);
}
} // namespace temporal
