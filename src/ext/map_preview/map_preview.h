#pragma once
// ============================================================================
// src/ext/map_preview/map_preview.h -- ext.map_preview: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/MAPPREVIEW.md. The New Game dialog's preview panel shows the terrain
// the game would build for the chosen terrain type, size and seed.
// This header holds what needs no engine: the cache key, the next and previous seed, the height-to-color
// ramp and the downscale of a height grid to a small image.
// The generator entry (map_preview_gen.h) and the dialog panel (map_preview_dialog.cpp) are the engine side.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Ext {
namespace MapPreview {

// The New Game seed box's range: 0 to 999,999,999
// (the dialog's own number box limits it; the steps stay in it).
constexpr int32_t kSeedMax = 999999999;

// A cell at or below this height (in world units, -64/256) is shore or water; custom_maps/bmap.h kWaterLevel.
constexpr float kWaterHeight = -0.25f;
// At or above this height a cell is drawn as the darkest brown. A display choice, not a game rule.
constexpr float kHighHeight = 8.0f;
// From this height up a cell is counted (and drawn) as mountain: half way along the ramp below, where the
// ground color turns from tan to brown. A display choice, not a game rule.
constexpr float kMountainHeight = kWaterHeight + 0.5f * (kHighHeight - kWaterHeight);
// A land cell below kMountainHeight counts as flat when its height differs from each of its four neighbors
// by no more than this. A display choice for "flat, buildable land", not the game's placement rule.
constexpr float kFlatStep = 0.3f;

// What a preview was made from. Two previews with an equal key are the same picture.
struct Key {
    int terrain = -1;      // the terrain generator's index in the dialog's list
    int size = -1;         // the size row's index
    int32_t seed = -1;
    uint64_t customMap = 0; // 0: none picked, else a hash of the picked map (the map brings its own heights)
    bool channel = false;   // river channel on: it changes the heights
};
inline bool operator==(const Key& a, const Key& b) {
    return a.terrain == b.terrain && a.size == b.size && a.seed == b.seed && a.customMap == b.customMap &&
           a.channel == b.channel;
}
inline bool operator!=(const Key& a, const Key& b) { return !(a == b); }

// The seed one step on, wrapping at both ends of the box's range.
inline int32_t NextSeed(int32_t seed) { return seed >= kSeedMax ? 0 : (seed < 0 ? 0 : seed + 1); }
inline int32_t PreviousSeed(int32_t seed) {
    return seed <= 0 ? kSeedMax : (seed > kSeedMax ? kSeedMax : seed - 1);
}

// A pixel, blue-green-red-alpha in memory order as the images the UI draws from use.
struct Pixel {
    uint8_t b, g, r, a;
};

inline uint8_t Mix(uint8_t from, uint8_t to, float t) {
    const float v = static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * t;
    return static_cast<uint8_t>(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v + 0.5f));
}

// The color of a cell. Water is a flat blue, deeper water a little darker; ground runs from a green at the
// shore to a tan, then a brown that darkens to kHighHeight and above. A cell that is not a number draws as
// water.
inline Pixel HeightColor(float h) {
    if (!(h == h)) return Pixel{150, 105, 45, 255};
    if (h <= kWaterHeight) {
        float depth = (kWaterHeight - h) / 4.0f;
        if (depth > 1.0f) depth = 1.0f;
        return Pixel{Mix(190, 120, depth), Mix(130, 80, depth), Mix(60, 30, depth), 255};
    }
    float t = (h - kWaterHeight) / (kHighHeight - kWaterHeight);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (t < 0.5f) {                       // green to brown
        const float u = t / 0.5f;
        return Pixel{Mix(70, 80, u), Mix(150, 120, u), Mix(90, 150, u), 255};
    }
    const float u = (t - 0.5f) / 0.5f;    // the mountains: brown to dark brown
    return Pixel{Mix(80, 40, u), Mix(120, 70, u), Mix(150, 100, u), 255};
}

// The picture shows the middle half of the held heights (200 percent): the valley's mountain rim is not the
// play area, and the whole map or the middle two thirds showed a lot of it.
constexpr int kZoomPercent = 200;

// The square of the grid a zoom shows: its first row and column (start) and its side (side), centered.
// A zoom below 100 is taken as 100. A side is at least 1.
struct Window {
    int start;
    int side;
};
inline Window ZoomWindow(int edge, int zoomPercent) {
    const int z = zoomPercent < 100 ? 100 : zoomPercent;
    int side = static_cast<int>(static_cast<int64_t>(edge) * 100 / z);
    if (side < 1) side = 1;
    if (side > edge) side = edge;
    return Window{(edge - side) / 2, side};
}

// A square grid of `edge` x `edge` heights drawn as an `outEdge` x `outEdge` image, one sample per output
// pixel (the nearest cell, centered), so a big map costs the same to draw as a small one. The grid is
// row-major. Only the middle of the grid is drawn when `zoomPercent` is above 100 (the valley is in the
// middle, the mountains round it).
// Returns an empty vector when the grid does not match `edge` or a size is not positive.
inline std::vector<Pixel> Render(const std::vector<float>& heights, int edge, int outEdge,
                                    int zoomPercent = 100) {
    std::vector<Pixel> out;
    if (edge <= 0 || outEdge <= 0 ||
        heights.size() != static_cast<size_t>(edge) * static_cast<size_t>(edge)) {
        return out;
    }
    const Window w = ZoomWindow(edge, zoomPercent);
    out.resize(static_cast<size_t>(outEdge) * static_cast<size_t>(outEdge));
    for (int y = 0; y < outEdge; ++y) {
        const int sy = w.start + static_cast<int>((static_cast<int64_t>(y) * 2 + 1) * w.side /
                                                  (static_cast<int64_t>(outEdge) * 2));
        for (int x = 0; x < outEdge; ++x) {
            const int sx = w.start + static_cast<int>((static_cast<int64_t>(x) * 2 + 1) * w.side /
                                                      (static_cast<int64_t>(outEdge) * 2));
            out[static_cast<size_t>(y) * outEdge + x] =
                HeightColor(heights[static_cast<size_t>(sy) * edge + sx]);
        }
    }
    return out;
}

// The shares of the part of the map shown (a zoom's window), each 0 to 1, adding up to 1: water, flat land,
// and mountain, which is all the land that is not flat (the high ground and the slopes up to it: neither can
// be built on). See kMountainHeight and kFlatStep.
struct Shares {
    float water = 0.0f;
    float mountain = 0.0f;
    float flat = 0.0f;
};

inline Shares ComputeShares(const std::vector<float>& heights, int edge, int zoomPercent) {
    Shares out;
    if (edge <= 0 || heights.size() != static_cast<size_t>(edge) * static_cast<size_t>(edge)) return out;
    const Window w = ZoomWindow(edge, zoomPercent);
    size_t water = 0;
    size_t mountain = 0;
    size_t flat = 0;
    for (int y = w.start; y < w.start + w.side; ++y) {
        for (int x = w.start; x < w.start + w.side; ++x) {
            const float h = heights[static_cast<size_t>(y) * edge + x];
            if (!(h == h) || h <= kWaterHeight) {
                ++water;
                continue;
            }
            if (h >= kMountainHeight) {
                ++mountain;
                continue;
            }
            bool level = true;
            const int nx[4] = {x - 1, x + 1, x, x};
            const int ny[4] = {y, y, y - 1, y + 1};
            for (int i = 0; i < 4 && level; ++i) {
                if (nx[i] < 0 || ny[i] < 0 || nx[i] >= edge || ny[i] >= edge) continue;
                const float d = heights[static_cast<size_t>(ny[i]) * edge + nx[i]] - h;
                if (d > kFlatStep || d < -kFlatStep) level = false;
            }
            if (level) {
                ++flat;
            } else {
                ++mountain;   // a slope counts with the mountain it climbs
            }
        }
    }
    const float cells = static_cast<float>(w.side) * static_cast<float>(w.side);
    out.water = static_cast<float>(water) / cells;
    out.mountain = static_cast<float>(mountain) / cells;
    out.flat = static_cast<float>(flat) / cells;
    return out;
}

// What a finished preview keeps: the picture's pixels and the shares it is captioned with. `label` names a
// picked custom map (empty: the picture is for the seed).
struct Entry {
    Key key;
    std::vector<Pixel> pixels;
    int waterPercent = 0;
    int mountainPercent = 0;   // 100 less the water and the flat land
    int flatPercent = 0;
    std::string label;
};

// The pictures made so far, newest last. A key found here is shown at once; a new one past `capacity` drops
// the oldest. Not thread safe: the dialog's thread owns it.
class Cache {
public:
    explicit Cache(size_t capacity = 48) : capacity_(capacity < 1 ? 1 : capacity) {}
    const Entry* Find(const Key& key) const {
        for (const Entry& e : entries_) {
            if (e.key == key) return &e;
        }
        return nullptr;
    }
    // Adds `entry`; an entry with the same key is replaced.
    void Put(Entry entry) {
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].key == entry.key) {
                entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        entries_.push_back(std::move(entry));
        while (entries_.size() > capacity_) entries_.erase(entries_.begin());
    }
    size_t Size() const { return entries_.size(); }

private:
    size_t capacity_;
    std::vector<Entry> entries_;
};

// How long the dialog's choices must stay as they are before a picture is made for them, so stepping through
// seeds or typing one does not start a picture for every value passed.
constexpr int kSettleMs = 150;

// True once `sinceChangeMs` (time since the choices last changed) has reached the settle time.
inline bool Settled(int64_t sinceChangeMs) { return sinceChangeMs >= kSettleMs; }

// The character of the waiting caption's spinner for a time in milliseconds (bar, slash, dash, backslash),
// a quarter turn every 120.
inline char SpinnerChar(int64_t ms) {
    static const char frames[4] = {'|', '/', '-', '\\'};
    const int64_t step = (ms < 0 ? 0 : ms) / 120;
    return frames[step % 4];
}

// A 64-bit FNV-1a hash of what a picked custom map is made of (its size, its heights and its water paths),
// so a map edited and loaded again under the same name and size gets its own picture. Never 0: the key's 0
// means "no custom map".
class ContentHash {
public:
    void Bytes(const void* data, size_t size) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < size; ++i) {
            hash_ ^= p[i];
            hash_ *= 1099511628211ull;
        }
    }
    // A text and its end, so "ab" + "c" and "a" + "bc" differ.
    void Text(const std::string& text) {
        Bytes(text.data(), text.size());
        const uint8_t end = 0;
        Bytes(&end, 1);
    }
    uint64_t Value() const { return hash_ == 0 ? 1 : hash_; }

private:
    uint64_t hash_ = 14695981039346656037ull;
};

}  // namespace MapPreview
}  // namespace Ext
