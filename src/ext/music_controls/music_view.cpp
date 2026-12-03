// ============================================================================
// src/ext/music_controls/music_view.cpp -- ext.music_controls' view of the music (NOT RETAIL)
// ============================================================================
// docs/extensions/handins/MUSICCONTROLS.md, music_view.h. Two lines (the track the game played last,
// "Track 7 of 15", and what the channel is doing), the clock "1:23 / 3:41" with its bar, and the Previous /
// Play-Pause / Next / Random buttons. It reads the game's music each frame it shows and touches a text only
// when what it says changed; the buttons act at once (music_controls.h). Previous, Play / Pause and Next
// carry the sprites of the game's own Speed menu (slower, pause, play, faster): their toolbar items are
// looked up in Dialog/Toolbar.rsc when a view is bound.
// ============================================================================

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "ui/TextElement.h"
#include "ui/ButtonElement.h"
#include "ui/ImageElement.h"
#include "ui/Sprite.h"
#include "ui/SpriteSheet.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"
#include "ui/UserInterface.h"
#include "input/Input.h"
#include "input/Device.h"
#include "Game/GameUpdateLoop.h"
#include "Game/game.h"
#include "Game/inputbindings.h"   // GameKey (the KeyMap ids)
#include "Game/Toolbar.h"

#include "ext/music_controls/music_controls.h"
#include "ext/music_controls/music_view.h"
#include "ext/toolbar/toolbar.h"
#include "ext/ui/find_element.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace Ext {
namespace MusicControls {

namespace {

// ToolbarDialog's action types (Game/Toolbar.h actionType) of the Speed menu's buttons.
constexpr uint32_t kActionSlower = 6;
constexpr uint32_t kActionPause = 7;
constexpr uint32_t kActionPlay = 8;
constexpr uint32_t kActionFaster = 9;
// The bar's track is 304 x 6 (MusicControlsPage.rsc); the fill is that wide at the end of the track.
constexpr int kBarWidth = 304;
constexpr int kBarHeight = 6;
constexpr const char* kToolbarRsc = "Dialog/Toolbar.rsc";

// The string-table keys of the status line, by Status.
const char* const kStatusKeys[] = {
    "MusicStateNone", "MusicStateBetween", "MusicStatePlaying", "MusicStatePaused",
};

// A sprite of the Speed menu: its sheet and its name in it. Null sheet = not found.
struct SpriteRef {
    UI::SpriteSheet* sheet = nullptr;
    std::string name;
};
SpriteRef g_slower, g_faster, g_pause, g_play;

// The Speed menu's sprites: the toolbar items of Dialog/Toolbar.rsc with the four speed actions.
void FindSpeedSprites() {
    g_slower = g_faster = g_pause = g_play = SpriteRef();
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) return;
    factory->FindOrLoad(System::Filename(kToolbarRsc));
    const uint32_t tid = ::Toolbar::TypeId();
    const ::Object::External* ext = nullptr;
    int guard = 0;
    while ((ext = factory->FindNext(tid, ext)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(ext, tid)) continue;
        const ::Toolbar* item = static_cast<const ::Toolbar*>(ext);
        if (item->spriteSheet == nullptr || item->spriteName._data == nullptr || !item->spriteName._data[0]) {
            continue;
        }
        SpriteRef* slot = nullptr;
        if (item->actionType == kActionSlower) slot = &g_slower;
        else if (item->actionType == kActionFaster) slot = &g_faster;
        else if (item->actionType == kActionPause) slot = &g_pause;
        else if (item->actionType == kActionPlay) slot = &g_play;
        if (slot == nullptr || slot->sheet != nullptr) continue;   // the first item of each action
        slot->sheet = item->spriteSheet;
        slot->name = item->spriteName._data;
    }
}

void SetIcon(UI::ImageElement* image, const SpriteRef& ref) {
    if (image == nullptr || ref.sheet == nullptr) return;
    UI::Sprite sprite(::Object::ExternalPtr<UI::SpriteSheet>(ref.sheet), System::String(ref.name.c_str()));
    if (sprite.IsValid()) image->SetSprite(&sprite);
}

// True when `element` is `root` or one of its descendants (the walk is bounded: a tree is never this deep).
bool IsInside(const UI::Element* root, const UI::Element* element) {
    int steps = 0;
    while (element != nullptr && steps < 64) {
        if (element == root) return true;
        element = element->_parent;
        ++steps;
    }
    return false;
}

}  // namespace

void View::Bind(UI::Element* root, int32_t idBase) {
    Unbind();
    if (root == nullptr) return;
    track_ = FindElement<UI::TextElement>(root, "textMusicTrack");
    state_ = FindElement<UI::TextElement>(root, "textMusicState");
    time_ = FindElement<UI::TextElement>(root, "textMusicTime");
    fill_ = FindElement<UI::ImageElement>(root, "imageMusicFill");
    trackImage_ = FindElement<UI::ImageElement>(root, "imageMusicTrack");
    mouseWasDown_ = true;   // a press that began before the view showed is not a click on the bar
    previousImage_ = FindElement<UI::ImageElement>(root, "imageMusicPrevious");
    nextImage_ = FindElement<UI::ImageElement>(root, "imageMusicNext");
    playPauseImage_ = FindElement<UI::ImageElement>(root, "imageMusicPlayPause");
    FindSpeedSprites();
    SetIcon(previousImage_, g_slower);
    SetIcon(nextImage_, g_faster);
    UI::ButtonElement* previous = FindElement<UI::ButtonElement>(root, "buttonMusicPrevious");
    if (previous != nullptr) previous->SetElementId(idBase + kPreviousId);
    UI::ButtonElement* next = FindElement<UI::ButtonElement>(root, "buttonMusicNext");
    if (next != nullptr) next->SetElementId(idBase + kNextId);
    UI::ButtonElement* random = FindElement<UI::ButtonElement>(root, "buttonMusicRandom");
    if (random != nullptr) random->SetElementId(idBase + kRandomId);
    UI::ButtonElement* playPause = FindElement<UI::ButtonElement>(root, "buttonMusicPlayPause");
    if (playPause != nullptr) playPause->SetElementId(idBase + kPlayPauseId);
    Show();
}

// A press of the left button on the bar (`down` is the button now): the track restarts at the clicked
// place, the mouse's share of the track's width.
void View::SeekToMouse(bool down) {
    const bool pressed = down && !mouseWasDown_;
    mouseWasDown_ = down;
    if (!pressed) return;
    const GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (trackImage_ == nullptr || loop == nullptr || loop->m_userInterface == nullptr ||
        Input::Configuration::_singleton == nullptr) {
        return;
    }
    const float scale = loop->m_userInterface->_uiScale;
    const Input::KeyMap* keyMap = Input::Configuration::_singleton->_keyMap;
    const int mouseX = static_cast<int>(static_cast<float>(
        keyMap->GetValue(0, ToUnderlying(GameKey::MouseX))) * scale);
    const int mouseY = static_cast<int>(static_cast<float>(
        keyMap->GetValue(0, ToUnderlying(GameKey::MouseY))) * scale);
    const int left = trackImage_->GetLayoutLeft();
    const int width = trackImage_->GetLayoutRight() - left;
    const int top = trackImage_->GetLayoutTop();
    const int bottom = trackImage_->GetLayoutBottom();
    // Only a click on the bar (a few pixels of slack above and below: it is thin).
    if (width <= 0 || mouseX < left || mouseX > left + width) return;
    if (mouseY < top - 4 || mouseY > bottom + 4) return;
    // ... and only when this view's own dialog is the one under the mouse, not a window lying over the bar.
    Object::InternalPtr<UI::DialogInstance> hit =
        loop->m_userInterface->GetFirstContainedDialog(mouseX, mouseY);
    const UI::DialogInstance* topDialog = hit.Get();
    if (topDialog == nullptr || !IsInside(topDialog->_root.Get(), trackImage_)) return;
    float share = static_cast<float>(mouseX - left) / static_cast<float>(width);
    if (share < 0.0f) share = 0.0f;
    if (share > 1.0f) share = 1.0f;
    Seek(share * Current().length);
}

void View::Unbind() {
    track_ = nullptr;
    state_ = nullptr;
    time_ = nullptr;
    fill_ = nullptr;
    trackImage_ = nullptr;
    previousImage_ = nullptr;
    nextImage_ = nullptr;
    playPauseImage_ = nullptr;
    shownIcon_ = -1;
    shownIndex_ = -2;
    shownCount_ = -2;
    shownStatus_ = -1;
    shownElapsed_ = -1;
    shownLength_ = -1;
    shownFraction_ = -1.0f;
}

bool View::Press(int32_t id) {
    if (id == kPreviousId) {
        Step(-1);
    } else if (id == kNextId) {
        Step(1);
    } else if (id == kRandomId) {
        Shuffle();
    } else if (id == kPlayPauseId) {
        SetPaused(Current().status != Status::Paused);
    } else {
        return false;
    }
    Show();
    return true;
}

// The view as the game's music is now. The play / pause picture follows the channel's own pause flag, which
// the game's main menu also sets.
void View::Show() {
    if (trackImage_ != nullptr && Input::Configuration::_singleton != nullptr) {
        const Input::KeyMap* keyMap = Input::Configuration::_singleton->_keyMap;
        SeekToMouse(keyMap->GetValue(0, ToUnderlying(GameKey::MouseLeft)) != 0);
    }
    const Now now = Current();

    if (track_ != nullptr && (now.index != shownIndex_ || now.count != shownCount_)) {
        shownIndex_ = now.index;
        shownCount_ = now.count;
        char number[16] = "-";
        if (now.index >= 0) std::snprintf(number, sizeof number, "%d", now.index + 1);
        char total[16] = "-";
        if (now.count > 0) std::snprintf(total, sizeof total, "%d", now.count);
        track_->SetParameter(0, System::String(number));
        track_->SetParameter(1, System::String(total));
    }

    const int status = static_cast<int>(now.status);
    if (state_ != nullptr && status != shownStatus_) {
        shownStatus_ = status;
        Toolbar::SetTableText(state_, kStatusKeys[status]);
    }

    // "1:23 / 3:41" and the bar under it. The text is touched when a whole second changes, the bar when it
    // moves by at least a thousandth.
    const int elapsed = WholeSeconds(now.elapsed);
    const int length = WholeSeconds(now.length);
    if (time_ != nullptr && (elapsed != shownElapsed_ || length != shownLength_)) {
        shownElapsed_ = elapsed;
        shownLength_ = length;
        char at[16] = "-:--";
        char total[16] = "-:--";
        std::snprintf(at, sizeof at, "%d:%02d", elapsed / 60, elapsed % 60);
        if (length > 0) std::snprintf(total, sizeof total, "%d:%02d", length / 60, length % 60);
        time_->SetParameter(0, System::String(at));
        time_->SetParameter(1, System::String(total));
    }
    const float fraction = Fraction(now.elapsed, now.length);
    if (fill_ != nullptr && (fraction - shownFraction_ > 0.001f || shownFraction_ - fraction > 0.001f)) {
        shownFraction_ = fraction;
        int width = static_cast<int>(fraction * static_cast<float>(kBarWidth));
        if (width < 1) width = 1;
        fill_->SetWidthHeight(width, kBarHeight);
    }

    // The play / pause button shows what pressing it does: play when the channel is paused, pause otherwise.
    const int icon = now.status == Status::Paused ? 1 : 0;
    if (playPauseImage_ != nullptr && icon != shownIcon_) {
        shownIcon_ = icon;
        SetIcon(playPauseImage_, icon == 1 ? g_play : g_pause);
    }
}

}  // namespace MusicControls
}  // namespace Ext
