// ============================================================================
// src/ext/site_highlight/site_highlight.cpp -- ext.site_highlight (see site_highlight.h)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/SITEHIGHLIGHT.md.
//
// Each frame the sites of the town (town_sites.h) are drawn with the material of the
// game's placement squares, Terrain/Selection.rsc: it has no depth test, so they show through what is in front.
// ============================================================================

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "video/Context.h"
#include "graphics/Camera.h"
#include "graphics/Material.h"
#include "math/Math.h"
#include "volume/Volume.h"
#include "object/External.h"
#include "system/Filename.h"

#include "ext/registry.h"
#include "ext/show_grid/show_grid_math.h"   // LineVertex, the overlay's solid column
#include "ext/site_highlight/site_highlight.h"
#include "ext/site_highlight/site_shape.h"
#include "ext/tile_ground.h"
#include "ext/town_sites.h"

#include "Component/MapComponent.h"
#include "Component/MultiObjectComponent.h"
#include "Entity/CitizenBehavior.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/WorldGeometry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Ext {
namespace SiteHighlight {

namespace {

constexpr uint32_t kLine = 0x55fccc4cu;     // ARGB, the gold of the game's highlight at a third of its strength
constexpr uint32_t kFill = 0x0bfccc4cu;     // the same, hardly there
constexpr float kLinePixels = 2.0f;         // the highlight's width, the same on every screen
constexpr float kWaterTop = -0.75f;         // the water mesh's height (water_contour_mesh.cpp): a bridge's line lies on it
constexpr size_t kVerticesPerDraw = 6 * 8192;   // whole triangles, a part of the context's stream (show_grid.cpp)

using ShowGrid::LineVertex;

const void* g_open = nullptr;   // the drawing thread's

// What one draw works with, kept for its memory only; one thread draws at a time. Leaked on purpose, as
// ext.show_grid's: the draw may still run on the render thread while statics are destroyed at exit.
struct Lists {
    std::vector<const ComponentEntity*> sites;
    std::vector<Area> areas;            // the sites' tiles that are in view
    std::vector<int> roads;             // every ordered road tile
    std::vector<int> seen;              // those in view
    std::vector<char> blocks;           // CellsInView's
    std::vector<Edge> edges;
    std::vector<LineVertex> triangles;
};
Lists& Kept() {
    static Lists* lists = new Lists();
    return *lists;
}

void AddRoads(const AvlNode28* node, int cells, std::vector<int>& roads) {
    if (node == nullptr) return;
    AddRoads(node->left, cells, roads);
    if (node->key >= 0 && node->key < cells) roads.push_back(node->key);
    AddRoads(node->right, cells, roads);
}

// The tiles a building stands on; one without a place of its own stands on those of its pieces.
void AddAreas(const ComponentEntity& entity, std::vector<Area>& areas) {
    if (const MapComponent* map = entity.FindComponent<MapComponent>()) {
        // tileX1 and tileY1 are the width and the height
        areas.push_back(Area{ map->tileX0, map->tileY0, map->tileX0 + map->tileX1 - 1, map->tileY0 + map->tileY1 - 1 });
        return;
    }
    const MultiObjectComponent* pieces = entity.FindComponent<MultiObjectComponent>();
    for (int i = 0; pieces != nullptr && i < pieces->children._size; ++i) {
        const ComponentEntity* piece = pieces->children._data[i].Get();
        if (piece != nullptr && piece->FindComponent<MapComponent>() != nullptr) AddAreas(*piece, areas);
    }
}

// Whether some of the area can be on the screen.
bool InView(const Area& area, const TileGround& ground, const ::Frustum& frustum) {
    float low = kWaterTop;
    float high = kWaterTop;
    for (int row = area.row0; row <= area.row1 + 1; ++row) {
        for (int col = area.col0; col <= area.col1 + 1; ++col) {
            low = std::min(low, ground(col, row));
            high = std::max(high, ground(col, row));
        }
    }
    ::Box box;
    box.min = Math::Vector3(ground.origin + static_cast<float>(area.col0), ground.origin + static_cast<float>(area.row0), low);
    box.max = Math::Vector3(ground.origin + static_cast<float>(area.col1 + 1),
                            ground.origin + static_cast<float>(area.row1 + 1), high);
    return RtVolume_Frustum_Contains(&frustum, &box, static_cast<uint32_t>(FrustumPlanes::All)) !=
           static_cast<uint32_t>(FrustumPlanes::Outside);
}

::Frustum WorldFrustum(const Graphics::Camera& camera) {
    const ::Frustum local(camera.GetFrustum());
    ::Frustum world;
    RtVolume_Frustum_MulTransform3(&local, &world, &camera._cameraToWorld);
    return world;
}

Point ToPoint(const Math::Vector3& v) { return Point{ v.x, v.y, v.z }; }

View ViewOf(const Graphics::Camera& camera, int screenHeight) {
    const Math::Transform3& place = camera._cameraToWorld;
    const Math::Vector3 zero((Math::Scalar(0.0f)));
    ::Frustum frustum(camera.GetFrustum());
    const auto through = [&](float v) {
        Math::Vector3 out;
        return Normalized(ToPoint(place.Rotate(*RtVolume_Frustum_GetScreenDirection(&frustum, &out, 0.5f, v))));
    };
    View view;
    view.eye = ToPoint(place.operator*(zero));
    view.forward = through(0.5f);
    const float cosine = std::min(std::max(Dot(view.forward, through(0.0f)), 0.01f), 1.0f);
    const float tangent = std::sqrt(1.0f - cosine * cosine) / cosine;
    view.pixel = 2.0f * tangent / static_cast<float>(std::max(screenHeight, 1));
    return view;
}

// The triangles of all sites.
class Picture {
public:
    Picture(const TileGround& ground, const View& view, std::vector<LineVertex>& out)
        : ground_(ground), view_(view), out_(out) {}

    void Fill(int col, int row) {
        // cut along the same diagonal as the ground (PlayerTileRender_TerrainCorners_b10e0)
        static const int kEven[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
        static const int kOdd[6][2] = { { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } };
        for (const auto& corner : ((col + row) & 1) == 0 ? kEven : kOdd) {
            Add(At(col + corner[0], row + corner[1]), kFill);
        }
    }

    void Line(const Edge& edge) {
        Point strip[6];
        Ribbon(view_, At(edge.col0, edge.row0), At(edge.col1, edge.row1), kLinePixels, strip);
        for (const Point& p : strip) Add(p, kLine);
    }

private:
    Point At(int col, int row) const {
        return Point{ ground_.origin + static_cast<float>(col), ground_.origin + static_cast<float>(row),
                      std::max(ground_(col, row), kWaterTop) };
    }
    void Add(const Point& p, uint32_t color) {
        out_.push_back(LineVertex{ p.x, p.y, p.z, ShowGrid::kSolidU, ShowGrid::kSolidV, color });
    }

    const TileGround& ground_;
    const View& view_;
    std::vector<LineVertex>& out_;
};

void Submit(Video::Context& context, const std::vector<LineVertex>& triangles) {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const Graphics::MaterialInstance* material =
        factory != nullptr ? factory->FindOrLoadAs<Graphics::MaterialInstance>(System::Filename("Terrain/Selection.rsc"))
                           : nullptr;
    if (material == nullptr) return;
    material->Setup(context, 0);
    const Math::Matrix identity = Math::Matrix::Identity();
    context.SetTransform(0, identity);
    // what was drawn last left its own colour here (the rain, half faded in)
    const Math::Vector4 before = context._color;
    context.SetColor(Math::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
    for (size_t first = 0; first < triangles.size(); first += kVerticesPerDraw) {
        const size_t count = std::min(triangles.size() - first, kVerticesPerDraw);
        if (!context.BeginVertices(static_cast<int32_t>(count), sizeof(LineVertex))) break;
        context.AddVertices(static_cast<int32_t>(count), &triangles[first]);
        g_open = &triangles[first];
        context.EndVertices(0);
        g_open = nullptr;
    }
    context.SetColor(before);
}

}  // namespace

void Draw(Video::Context& context, const Graphics::Camera& camera) {
    if (!Ext().site_highlight) return;
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_game == nullptr || game->m_citizenList == nullptr) return;
    const WorldGeometry* terrain = game->m_worldGeometry;
    if (terrain == nullptr || terrain->_heights.data == nullptr || terrain->_heightRowStride <= 0) return;
    Lists& kept = Kept();
    TownSites(*game->m_citizenList, kept.sites);
    const int size = game->m_game->size;
    kept.roads.clear();
    AddRoads(game->m_game->pendingRoadCells.root, size * size, kept.roads);   // in the order of their keys: sorted
    if (kept.sites.empty() && kept.roads.empty()) return;

    const TileGround ground(*terrain);
    const ::Frustum frustum = WorldFrustum(camera);
    const auto outside = [&](const Area& area) { return !InView(area, ground, frustum); };
    kept.areas.clear();
    for (const ComponentEntity* site : kept.sites) AddAreas(*site, kept.areas);
    kept.areas.erase(std::remove_if(kept.areas.begin(), kept.areas.end(), outside), kept.areas.end());
    CellsInView(kept.roads, size, [&](const Area& area) { return !outside(area); }, kept.blocks, kept.seen);
    if (kept.areas.empty() && kept.seen.empty()) return;
    kept.edges.clear();
    for (const Area& area : kept.areas) AddEdges(area, kept.edges);
    AddEdges(kept.seen, kept.roads, size, kept.edges);
    KeepOneOfEach(kept.edges);

    kept.triangles.clear();
    const View view = ViewOf(camera, context._viewport.height);
    Picture picture(ground, view, kept.triangles);
    for (const Area& area : kept.areas) {
        for (int row = area.row0; row <= area.row1; ++row) {
            for (int col = area.col0; col <= area.col1; ++col) picture.Fill(col, row);
        }
    }
    for (const int cell : kept.seen) picture.Fill(cell % size, cell / size);
    for (const Edge& edge : kept.edges) picture.Line(edge);
    Submit(context, kept.triangles);
}

const void* OpenVertices() { return g_open; }

}  // namespace SiteHighlight
}  // namespace Ext
