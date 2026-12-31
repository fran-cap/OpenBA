// ============================================================================
// tests/unit/ext_site_highlight_test.cpp -- ext.site_highlight's edges and the line along one
// ============================================================================
// src/ext/site_highlight/site_shape.h without the game.
// ============================================================================
#include "unit.h"

#include "ext/site_highlight/site_shape.h"
#include "ext/town_look.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace Ext::SiteHighlight;

namespace {

bool Has(const std::vector<Edge>& edges, const Edge& edge) {
    return std::find(edges.begin(), edges.end(), edge) != edges.end();
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

}  // namespace

UNIT_TEST(ext_site_highlight_edges_of_a_building) {
    std::vector<Edge> edges;
    AddEdges(Area{ 4, 7, 6, 8 }, edges);   // 3 x 2 tiles
    CHECK_EQ(edges.size(), static_cast<size_t>(2 * (3 + 2)));
    CHECK(Has(edges, Edge{ 4, 7, 5, 7 }) && Has(edges, Edge{ 6, 9, 7, 9 }));
    CHECK(Has(edges, Edge{ 4, 8, 4, 9 }) && Has(edges, Edge{ 7, 7, 7, 8 }));
}

UNIT_TEST(ext_site_highlight_a_shared_side_is_drawn_once) {
    std::vector<Edge> edges;
    AddEdges(Area{ 4, 7, 5, 8 }, edges);
    AddEdges(Area{ 6, 7, 7, 8 }, edges);   // beside it: two tile sides are both's
    KeepOneOfEach(edges);
    CHECK_EQ(edges.size(), static_cast<size_t>(8 + 8 - 2));
    CHECK(Has(edges, Edge{ 6, 7, 6, 8 }) && Has(edges, Edge{ 6, 8, 6, 9 }));
}

UNIT_TEST(ext_site_highlight_edges_of_a_road) {
    const int size = 10;
    std::vector<Edge> edges;
    AddEdges(std::vector<int>{ 22, 23, 33 }, size, edges);   // (2,2) (3,2) (3,3): a corner
    CHECK_EQ(edges.size(), static_cast<size_t>(3 * 4 - 2 * 2));
    CHECK(!Has(edges, Edge{ 3, 2, 3, 3 }));   // between two road tiles
    CHECK(!Has(edges, Edge{ 3, 3, 4, 3 }));
    CHECK(Has(edges, Edge{ 2, 3, 3, 3 }));
    // a row's last tile is no neighbour of the next row's first
    edges.clear();
    AddEdges(std::vector<int>{ 19, 20 }, size, edges);
    CHECK_EQ(edges.size(), static_cast<size_t>(8));
}

UNIT_TEST(ext_site_highlight_line_is_as_wide_on_the_screen_everywhere) {
    View view;
    view.eye = Point{ 0.0f, 0.0f, 10.0f };
    view.forward = Point{ 0.0f, 0.0f, -1.0f };
    view.pixel = 0.01f;
    Point strip[6];
    Ribbon(view, Point{ 1.0f, 0.0f, 0.0f }, Point{ 2.0f, 0.0f, 0.0f }, 4.0f, strip);
    CHECK(Near(strip[0].y - strip[2].y, 0.4f));   // four pixels, ten units away
    CHECK(Near(strip[2].x, 1.0f) && Near(strip[1].x, 2.0f));   // no strip lies on the next one
    // half as far, half as wide
    Ribbon(view, Point{ 1.0f, 0.0f, 5.0f }, Point{ 2.0f, 0.0f, 5.0f }, 4.0f, strip);
    CHECK(Near(strip[0].y - strip[2].y, 0.2f));
    // both triangles are wound the same way, whichever way the line runs
    for (const float end : { 2.0f, 0.5f }) {
        Ribbon(view, Point{ 1.0f, 0.0f, 0.0f }, Point{ end, 0.0f, 0.0f }, 4.0f, strip);
        CHECK(Cross(strip[1] - strip[0], strip[2] - strip[0]).z < 0.0f);
        CHECK(Cross(strip[4] - strip[3], strip[5] - strip[3]).z < 0.0f);
    }
}

UNIT_TEST(ext_site_highlight_reads_the_sites_again_when_the_town_changed) {
    const int one = 0;
    const int other = 0;
    Ext::TownLook last;
    CHECK(LookAgain(last, Ext::TownLook{ &one, 1, 0, 0, 0 }));   // the first time
    last = Ext::TownLook{ &one, 1, 200, 3, 1000 };
    CHECK(!LookAgain(last, last));
    CHECK(!LookAgain(last, Ext::TownLook{ &one, 1, 200, 3, 1000 + Ext::kLookAgainMs - 1 }));
    CHECK(LookAgain(last, Ext::TownLook{ &one, 1, 200, 3, 1000 + Ext::kLookAgainMs }));
    CHECK(LookAgain(last, Ext::TownLook{ &one, 1, 201, 3, 1000 }));     // a site was placed
    CHECK(LookAgain(last, Ext::TownLook{ &one, 1, 199, 3, 1000 }));     // or is gone
    CHECK(LookAgain(last, Ext::TownLook{ &one, 1, 200, 4, 1000 }));     // a bridge
    CHECK(LookAgain(last, Ext::TownLook{ &one, 2, 200, 3, 1000 }));     // another town, loaded in the same place
    CHECK(LookAgain(last, Ext::TownLook{ &other, 1, 200, 3, 1000 }));
}
