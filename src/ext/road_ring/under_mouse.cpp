// src/ext/road_ring/under_mouse.cpp -- under_mouse.h
#include "ext/road_ring/under_mouse.h"

#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/WorldGeometry.h"
#include "Player/exe_bodies.h"
#include "input/Input.h"
#include "math/Math.h"
#include "picking/Scene.h"

#include <algorithm>

namespace Ext {

namespace {
constexpr float kPickDistance = 400.0f;   // EditTool::OnKey's
}

ComponentEntity* EntityUnderMouse() {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    const Input::KeyMap* keys = Input::Configuration::_singleton->_keyMap;
    float origin[3] = { 0.0f, 0.0f, 0.0f };
    float dir[3] = { 0.0f, 0.0f, 0.0f };
    if (PlayerRay_GetMouseRay_1005a0(keys, origin, dir) == 0) return nullptr;
    ComponentEntity* found = nullptr;
    float nearest = kPickDistance;   // the ground hides what is behind it
    float reach[2] = { kPickDistance, 0.0f };
    float hit[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (game->m_worldGeometry->TerrainMarch(origin, dir, reach, hit, &nearest) != 0) {
        const int size = game->m_game->size;
        const int col = std::min(std::max(static_cast<int>(hit[0] + static_cast<float>(size >> 1)), 0), size - 1);
        const int row = std::min(std::max(static_cast<int>(hit[1] + static_cast<float>(size >> 1)), 0), size - 1);
        game->m_game->EntityAtCell(&found, size * row + col);
    }
    Math::Vector3 point(0.0f, 0.0f, 0.0f);
    Math::Vector3 normal(0.0f, 0.0f, 0.0f);
    const int id = game->m_pickingScene->Intersect(Math::Vector3(origin[0], origin[1], origin[2]),
                                                   Math::Vector3(dir[0], dir[1], dir[2]), Math::Scalar(nearest),
                                                   point, normal);
    if (id >= 0) {
        // retail's user data of a picking mesh is its entity (EditTool::OnKey)
        found = static_cast<ComponentEntity*>(game->m_pickingScene->GetUserData(static_cast<uint32_t>(id)));
    }
    return found;
}

}  // namespace Ext
