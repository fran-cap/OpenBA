// ============================================================================
// tests/unit/ext_map_preview_test.cpp -- ext.map_preview: the rules in src/ext/map_preview/map_preview.h
// ============================================================================
#include <limits>
#include <vector>

#include "unit.h"
#include "ext/map_preview/map_preview.h"

using namespace Ext::MapPreview;

UNIT_TEST(ext_map_preview_seed_steps_wrap) {
    CHECK(NextSeed(0) == 1);
    CHECK(NextSeed(kSeedMax) == 0);
    CHECK(PreviousSeed(5) == 4);
    CHECK(PreviousSeed(0) == kSeedMax);
    CHECK(NextSeed(-3) == 0);
    CHECK(PreviousSeed(kSeedMax + 10) == kSeedMax);
}

UNIT_TEST(ext_map_preview_key_equality) {
    Key a;
    a.terrain = 1; a.size = 2; a.seed = 77;
    Key b = a;
    CHECK(a == b);
    b.seed = 78;
    CHECK(a != b);
    b = a; b.customMap = 5;
    CHECK(a != b);
    b = a; b.channel = true;
    CHECK(a != b);
}

UNIT_TEST(ext_map_preview_water_line) {
    const Pixel water = HeightColor(kWaterHeight);
    const Pixel ground = HeightColor(kWaterHeight + 0.01f);
    CHECK(water.b > water.r);          // blue-ish
    CHECK(ground.g >= ground.b);       // green-ish
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(HeightColor(nan).b > HeightColor(nan).r);   // not a number draws as water
    const Pixel high = HeightColor(100.0f);
    CHECK(high.r > high.b && high.r >= high.g && high.g > high.b);   // brown at the top, not gray
    const Pixel mid = HeightColor(kMountainHeight);
    CHECK(mid.r > mid.b);              // brown from the mountain height up
    CHECK(high.r < mid.r);             // and darker the higher it goes
}

UNIT_TEST(ext_map_preview_render_picks_cells) {
    // a 4x4 grid: left half water, right half ground, drawn at 2x2
    std::vector<float> g(16);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) g[y * 4 + x] = x < 2 ? -2.0f : 3.0f;
    const std::vector<Pixel> img = Render(g, 4, 2);
    CHECK(img.size() == 4);
    CHECK(img[0].b > img[0].r);        // water
    CHECK(img[1].g >= img[1].b);       // ground
    CHECK(Render(g, 3, 2).empty());    // grid size does not match edge
    CHECK(Render(g, 4, 0).empty());
}

UNIT_TEST(ext_map_preview_zoom_window_is_centered) {
    CHECK(ZoomWindow(1001, 100).start == 0);
    CHECK(ZoomWindow(1001, 100).side == 1001);
    CHECK(ZoomWindow(1000, 200).side == 500);    // the middle half
    CHECK(ZoomWindow(1000, 200).start == 250);
    CHECK(ZoomWindow(1000, 150).side == 666);    // the middle two thirds
    CHECK(ZoomWindow(1000, 150).start == 167);
    CHECK(ZoomWindow(1000, 50).side == 1000);    // below 100 is the whole map
    CHECK(ZoomWindow(3, 10000).side == 1);       // never empty
    CHECK(kZoomPercent == 200);
}

UNIT_TEST(ext_map_preview_zoom_draws_only_the_middle) {
    // A 4 x 4 grid: water all round, ground in the middle 2 x 2. Whole map: the picture has both; at 200 it
    // is all ground.
    std::vector<float> g(16, -2.0f);
    g[1 * 4 + 1] = g[1 * 4 + 2] = g[2 * 4 + 1] = g[2 * 4 + 2] = 2.0f;
    const std::vector<Pixel> whole = Render(g, 4, 4, 100);
    const std::vector<Pixel> zoomed = Render(g, 4, 2, 200);
    CHECK(whole.size() == 16 && zoomed.size() == 4);
    const Pixel ground = HeightColor(2.0f);
    for (const Pixel& p : zoomed) CHECK(p.r == ground.r && p.g == ground.g && p.b == ground.b);
    CHECK(whole[0].b != ground.b || whole[0].r != ground.r);   // the corner of the whole map is water
    CHECK(ComputeShares(g, 4, 100).water == 0.75f);
    CHECK(ComputeShares(g, 4, 200).water == 0.0f);
    CHECK(ComputeShares(g, 5, 100).water == 0.0f);   // the grid does not match the edge
}

UNIT_TEST(ext_map_preview_cache_finds_replaces_and_drops_oldest) {
    Cache cache(2);
    Entry a; a.key.seed = 1; a.waterPercent = 10;
    Entry b; b.key.seed = 2;
    Entry c; c.key.seed = 3;
    cache.Put(a);
    cache.Put(b);
    CHECK(cache.Size() == 2);
    CHECK(cache.Find(a.key) != nullptr && cache.Find(a.key)->waterPercent == 10);
    Entry a2 = a; a2.waterPercent = 20;
    cache.Put(a2);                        // same key: replaced, and now the newest
    CHECK(cache.Size() == 2 && cache.Find(a.key)->waterPercent == 20);
    cache.Put(c);                         // over the capacity: the oldest (b) goes
    CHECK(cache.Size() == 2);
    CHECK(cache.Find(b.key) == nullptr && cache.Find(a.key) != nullptr && cache.Find(c.key) != nullptr);
    Key other; other.seed = 9;
    CHECK(cache.Find(other) == nullptr);
}

UNIT_TEST(ext_map_preview_settle_and_spinner) {
    CHECK(!Settled(0) && !Settled(kSettleMs - 1) && Settled(kSettleMs) && Settled(5000));
    CHECK(SpinnerChar(0) == '|' && SpinnerChar(119) == '|');
    CHECK(SpinnerChar(120) == '/' && SpinnerChar(240) == '-' && SpinnerChar(360) == '\\');
    CHECK(SpinnerChar(480) == '|');       // a full turn
    CHECK(SpinnerChar(-5) == '|');
}

UNIT_TEST(ext_map_preview_shares_split_water_mountain_flat_and_slope) {
    // A 5 x 5 grid at 100 percent: column 0 water, column 1 mountain, columns 2 to 4 level ground. Column 2
    // touches the mountain (a step of 5): a slope, counted with the mountain. Only columns 3 and 4 are flat.
    std::vector<float> g(25, 1.0f);
    for (int y = 0; y < 5; ++y) {
        g[y * 5 + 0] = -2.0f;
        g[y * 5 + 1] = 6.0f;
    }
    const Shares s = ComputeShares(g, 5, 100);
    CHECK(s.water == 0.2f);
    CHECK(s.mountain == 0.4f);
    CHECK(s.flat == 0.4f);
    CHECK(s.water + s.mountain + s.flat == 1.0f);
    const Shares none = ComputeShares(g, 4, 100);   // the grid does not match the edge
    CHECK(none.water == 0.0f && none.flat == 0.0f);
}

UNIT_TEST(ext_map_preview_content_hash_tells_an_edited_map_from_the_same_name_and_size) {
    const int16_t heights[4] = {1, 2, 3, 4};
    int16_t edited[4] = {1, 2, 3, 4};
    edited[3] = 5;
    ContentHash a;
    a.Text("Valley");
    a.Bytes(heights, sizeof(heights));
    ContentHash same;
    same.Text("Valley");
    same.Bytes(heights, sizeof(heights));
    ContentHash other;
    other.Text("Valley");
    other.Bytes(edited, sizeof(edited));
    CHECK(a.Value() == same.Value());
    CHECK(a.Value() != other.Value());   // one height changed, the name and size did not
    ContentHash joined;
    joined.Text("ab");
    joined.Text("c");
    ContentHash split;
    split.Text("a");
    split.Text("bc");
    CHECK(joined.Value() != split.Value());   // the end of a text is part of the hash
    CHECK(ContentHash().Value() != 0);        // 0 is "no custom map"
}
