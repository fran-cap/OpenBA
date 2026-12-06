// ============================================================================
// src/ext/minimap_resize/minimap_resize_ui.cpp -- ext.minimap_resize: the grip on the map window
// ============================================================================
// See minimap_resize_ui.h. The grip is Dialog/MinimapResize.rsc:imageMinimapGrip, added to the group that
// holds the map's three pictures (imageMap, imageOverlay and the camera frustum outline), which are all sized
// together (ImageElement::SetWidthHeight for the two images, the frustum element's own _width and _height).
// Standalone code, not a retail body: each failed step is logged as [MinimapResize] and leaves the window as
// the game made it.
// ============================================================================
#include "ui/ImageElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "ui/UserInterface.h"
#include "input/Input.h"
#include "Game/inputbindings.h"   // GameKey (the KeyMap ids)
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"

#include "Component/FrustumOutlineElement.h"
#include "Dialog/MapUI.h"
#include "Game/GameUpdateLoop.h"

#include "ext/minimap_resize/minimap_resize.h"
#include "ext/minimap_resize/minimap_resize_ui.h"
#include "ext/registry.h"

#include <cstdint>
#include <cstdio>

namespace Ext {
namespace MinimapResize {

namespace {

constexpr const char* kGripObject = "Dialog/MinimapResize.rsc:imageMinimapGrip";

// The one map window: its three pictures, the grip, the size now and the drag in progress.
struct State {
    MapUI* map = nullptr;                    // null: no window is served
    UI::ImageElement* terrain = nullptr;     // "imageMap"
    UI::ImageElement* overlay = nullptr;     // "imageOverlay"
    FrustumOutlineElement* frustum = nullptr;
    UI::Element* group = nullptr;            // the pictures' parent
    UI::Element* grip = nullptr;             // the grip (a child of the group, which owns it)
    int32_t original = kRetailSize;          // the size this window was made with (the game's, or a mod's)
    int32_t size = kRetailSize;
    bool dragging = false;
    int32_t startSize = kRetailSize;
    int32_t startX = 0;                      // the mouse at the press, in the window's own coordinates
    int32_t startY = 0;
};
State g;

// Sizes the three pictures. Cheap enough to call every frame of a drag.
void Apply(int32_t size) {
    size = Clamp(size, g.original);
    g.size = size;
    if (g.terrain != nullptr) g.terrain->SetWidthHeight(size, size);
    if (g.overlay != nullptr) g.overlay->SetWidthHeight(size, size);
    if (g.frustum != nullptr) {
        g.frustum->_width = size;
        g.frustum->_height = size;
        g.frustum->SetNeedsSizeCalc();
    }
    if (g.group != nullptr) g.group->SetNeedsSizeCalc();
}

// Keeps the size in settings.cfg (ext.minimap_size), once a drag ends or the size is reset: 0 for the
// window's own.
void Remember(int32_t size) {
    if (const ValueKey* key = FindValueKey("minimap_size")) {
        SetValueAndRecord(*key, ToSetting(size, g.original));
    }
}

// The mouse in the window's own coordinates (what a press event reports), as the toolbar's drag reads it.
bool MousePosition(int32_t& x, int32_t& y, bool& leftDown) {
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_userInterface == nullptr || Input::Configuration::_singleton == nullptr) {
        return false;
    }
    const Input::KeyMap* keyMap = Input::Configuration::_singleton->_keyMap;
    const float scale = loop->m_userInterface->_uiScale;
    const int mouseX = static_cast<int>(keyMap->GetValue(0, ToUnderlying(GameKey::MouseX)));
    const int mouseY = static_cast<int>(keyMap->GetValue(0, ToUnderlying(GameKey::MouseY)));
    x = static_cast<int32_t>(static_cast<float>(mouseX) * scale);
    y = static_cast<int32_t>(static_cast<float>(mouseY) * scale);
    leftDown = keyMap->GetValue(0, ToUnderlying(GameKey::MouseLeft)) != 0;
    return true;
}

}  // namespace

void MapOpened(MapUI* map) {
    g = State();
    if (map == nullptr || !::Ext::Ext().minimap_resize) return;
    if (map->_container == nullptr) {
        std::fprintf(stderr, "[MinimapResize] this map window has no container: left as it is\n");
        return;
    }
    std::fprintf(stderr, "[MinimapResize] the map window opened with the row on\n");
    UI::Element* terrain = map->_container->FindElement(System::String("imageMap")).Get();
    UI::Element* overlay = map->_container->FindElement(System::String("imageOverlay")).Get();
    UI::Element* frustum = map->_container->FindElement(System::String("frustum")).Get();
    if (!::Object::IsDerivedFromNullSafe(terrain, UI::ImageElement::TypeId()) ||
        !::Object::IsDerivedFromNullSafe(overlay, UI::ImageElement::TypeId()) ||
        terrain->_parent == nullptr) {
        std::fprintf(stderr,
                     "[MinimapResize] this map window has no imageMap and imageOverlay: left as it is\n");
        return;
    }
    g.map = map;
    g.terrain = static_cast<UI::ImageElement*>(terrain);
    // The size this window was made with, before anything here changes it: Dialog/Map.rsc's 192, or a mod's
    // own (MegaMod's map windows are 128, 370, 550 and 1000).
    g.original = g.terrain->_height > 0 ? g.terrain->_height : kRetailSize;
    g.size = g.original;
    g.overlay = static_cast<UI::ImageElement*>(overlay);
    g.group = terrain->_parent;
    if (::Object::IsDerivedFromNullSafe(frustum, FrustumOutlineElement::TypeId())) {
        g.frustum = static_cast<FrustumOutlineElement*>(frustum);
    }
    // The grip, on top of the pictures (the last child of their group).
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* res =
        factory != nullptr ? factory->FindOrLoad(System::Filename(kGripObject)) : nullptr;
    if (::Object::IsDerivedFromNullSafe(res, UI::ElementDescription::TypeId())) {
        Object::InternalPtr<UI::Element> grip;
        static_cast<const UI::ElementDescription*>(res)->CreateInstance(&grip, map->_dialog->_dialog);
        if (grip.Get() != nullptr) {
            grip.Get()->SetElementId(kGripId);
            grip.Get()->SetFlagsOnOff(UI::kElementFlagRaisesEvents, 0);
            g.group->AddChild(&grip);
            g.grip = grip.Get();
            std::fprintf(stderr, "[MinimapResize] grip added (id %d)\n", static_cast<int>(kGripId));
        } else {
            std::fprintf(stderr, "[MinimapResize] %s made no element: no grip\n", kGripObject);
        }
    } else {
        std::fprintf(stderr, "[MinimapResize] %s did not load: no grip\n", kGripObject);
    }
    const int32_t wanted = FromSetting(Val().minimap_size, g.original);
    if (wanted != g.original) Apply(wanted);
    std::fprintf(stderr, "[MinimapResize] the map window was made %d x %d and is %d x %d\n",
                 static_cast<int>(g.original), static_cast<int>(g.original), static_cast<int>(g.size),
                 static_cast<int>(g.size));
}

void MapUpdate(MapUI* map) {
    if (!g.dragging || g.map != map) return;
    int32_t x = 0;
    int32_t y = 0;
    bool down = false;
    if (!MousePosition(x, y, down)) {
        g.dragging = false;
        return;
    }
    Apply(DraggedSize(g.startSize, x - g.startX, y - g.startY, g.original));
    if (!down) {   // released: keep the size
        g.dragging = false;
        Remember(g.size);
    }
}

int32_t MadeSize(const MapUI* map, int32_t seen) {
    return (::Ext::Ext().minimap_resize && g.map != nullptr && g.map == map) ? g.original : seen;
}

bool UserSized(const MapUI* map) {
    return ::Ext::Ext().minimap_resize && g.map != nullptr && g.map == map && g.size != g.original;
}

bool MapEvent(MapUI* map, UI::EventId msg, int32_t id, int32_t x, int32_t y) {
    // The press that lands on the grip reaches the map picture under it as well (its id, 1000): the map must
    // not take it for a click that moves the camera.
    if (id == 1000 && msg == UI::EventId::LeftPress && g.map == map && g.grip != nullptr &&
        x >= g.grip->_layoutLeft && x < g.grip->_layoutRight && y >= g.grip->_layoutTop &&
        y < g.grip->_layoutBottom) {
        return true;
    }
    if (id != kGripId || g.map != map) return false;
    if (msg == UI::EventId::LeftPress) {
        g.dragging = true;
        g.startSize = g.size;
        // The drag reads the mouse from the input map each frame, so the start is read the same way (the
        // press event's own x and y are in the window's coordinates, a different space).
        bool down = false;
        if (!MousePosition(g.startX, g.startY, down)) {
            g.startX = x;
            g.startY = y;
        }
        std::fprintf(stderr, "[MinimapResize] grip pressed at %d,%d (event %d,%d), size %d\n",
                     static_cast<int>(g.startX), static_cast<int>(g.startY), static_cast<int>(x),
                     static_cast<int>(y), static_cast<int>(g.size));
    } else if (msg == UI::EventId::LeftRelease && g.dragging) {
        g.dragging = false;
        Remember(g.size);
    } else if (msg == UI::EventId::RightPress) {
        g.dragging = false;
        Apply(g.original);   // the size this window was made with, not the game's 192
        Remember(g.original);
    }
    return true;
}

}  // namespace MinimapResize
}  // namespace Ext
