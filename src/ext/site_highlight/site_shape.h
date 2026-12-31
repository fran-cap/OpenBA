#pragma once
// ============================================================================
// src/ext/site_highlight/site_shape.h -- ext.site_highlight's pure part: the edge of a site and its line
// ============================================================================
// NOT RETAIL. docs/extensions/handins/SITEHIGHLIGHT.md. Standard C++, no engine. A building is a rectangle of
// tiles; ordered road tiles are one shape together, with a line only where the road ends.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <tuple>
#include <vector>

namespace Ext {
namespace SiteHighlight {

// Tiles of the map, both ends included.
struct Area {
    int col0, row0, col1, row1;
};

// One side of one tile, between two tile corners.
struct Edge {
    int col0, row0, col1, row1;
    bool operator==(const Edge& o) const {
        return col0 == o.col0 && row0 == o.row0 && col1 == o.col1 && row1 == o.row1;
    }
};

inline void AddEdges(const Area& area, std::vector<Edge>& out) {
    for (int c = area.col0; c <= area.col1; ++c) {
        out.push_back(Edge{ c, area.row0, c + 1, area.row0 });
        out.push_back(Edge{ c, area.row1 + 1, c + 1, area.row1 + 1 });
    }
    for (int r = area.row0; r <= area.row1; ++r) {
        out.push_back(Edge{ area.col0, r, area.col0, r + 1 });
        out.push_back(Edge{ area.col1 + 1, r, area.col1 + 1, r + 1 });
    }
}

// The sides of `cells` (map cell numbers, sorted) that no other of them shares, on a map `size` tiles wide.
inline void AddEdges(const std::vector<int>& cells, int size, std::vector<Edge>& out) {
    const auto has = [&](int col, int row) {
        return col >= 0 && col < size && row >= 0 && row < size &&
               std::binary_search(cells.begin(), cells.end(), size * row + col);
    };
    for (const int cell : cells) {
        const int c = cell % size;
        const int r = cell / size;
        if (!has(c, r - 1)) out.push_back(Edge{ c, r, c + 1, r });
        if (!has(c, r + 1)) out.push_back(Edge{ c, r + 1, c + 1, r + 1 });
        if (!has(c - 1, r)) out.push_back(Edge{ c, r, c, r + 1 });
        if (!has(c + 1, r)) out.push_back(Edge{ c + 1, r, c + 1, r + 1 });
    }
}

struct Point {
    float x, y, z;
};

inline Point operator-(const Point& a, const Point& b) { return Point{ a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Point operator+(const Point& a, const Point& b) { return Point{ a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Point operator*(const Point& a, float k) { return Point{ a.x * k, a.y * k, a.z * k }; }
inline float Dot(const Point& a, const Point& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Point Cross(const Point& a, const Point& b) {
    return Point{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline Point Normalized(const Point& a) {
    const float length = std::sqrt(Dot(a, a));
    return length > 1e-6f ? a * (1.0f / length) : Point{ 0.0f, 0.0f, 0.0f };
}

// How the camera sees a line: from where, which way it looks, and how wide one pixel is one unit away.
struct View {
    Point eye;
    Point forward;
    float pixel = 0.0f;
};

// Every side once: two sites side by side share one, and a see-through line drawn twice is a stronger line.
inline void KeepOneOfEach(std::vector<Edge>& edges) {
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
        return std::tie(a.col0, a.row0, a.col1, a.row1) < std::tie(b.col0, b.row0, b.col1, b.row1);
    });
    edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
}

// The two triangles of a strip along a..b that is `pixels` wide on the screen at both ends, turned to the camera
// and always wound the same way round for it. It ends where the side ends: the line is see-through, and where two
// strips lie on each other it would show a dot.
inline void Ribbon(const View& view, const Point& a, const Point& b, float pixels, Point (&out)[6]) {
    const auto halfAt = [&](const Point& p) {
        return 0.5f * pixels * view.pixel * std::max(Dot(p - view.eye, view.forward), 0.1f);
    };
    const Point along = Normalized(b - a);
    const float halfA = halfAt(a);
    const float halfB = halfAt(b);
    const Point sideA = Normalized(Cross(along, a - view.eye)) * halfA;
    const Point sideB = Normalized(Cross(along, b - view.eye)) * halfB;
    out[0] = a + sideA;
    out[1] = b - sideB;
    out[2] = a - sideA;
    out[3] = a + sideA;
    out[4] = b + sideB;
    out[5] = b - sideB;
}

}  // namespace SiteHighlight
}  // namespace Ext
