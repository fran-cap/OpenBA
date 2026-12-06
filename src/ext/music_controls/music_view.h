#pragma once
// ============================================================================
// src/ext/music_controls/music_view.h -- the music controls as one view, for the page and the player window
// ============================================================================
// NOT RETAIL (docs/extensions/handins/MUSICCONTROLS.md). The Music page of the extension window
// (toolbar_page.cpp) and the player window (player_window.cpp) show the same thing: the track, what the
// channel is doing, the clock and bar, and the four buttons. One View binds the elements of whichever of the
// two holds them (the names are the ones Dialog/MusicControlsPage.rsc gives), keeps their texts and pictures
// current and acts on the buttons, so the two cannot differ. Main thread only.

#include <cstdint>

namespace UI {
class Element;
class TextElement;
class ImageElement;
}  // namespace UI

namespace Ext {
namespace MusicControls {

// The buttons' ids, local to the view (the host of a page adds its idBase).
constexpr int32_t kPreviousId = 10;
constexpr int32_t kNextId = 11;
constexpr int32_t kRandomId = 12;
constexpr int32_t kPlayPauseId = 13;

class View {
public:
    // Looks up the elements under `root`, gives the four buttons their ids (idBase + k...Id), puts the Speed
    // menu's sprites on the pictures and shows the music as it is now. Missing elements are skipped.
    void Bind(UI::Element* root, int32_t idBase);
    // Lets go of the elements (the page or the window is going away).
    void Unbind();
    // A button press by its local id: does what the button says and shows the result. False for any other id.
    bool Press(int32_t id);
    // Shows the game's music as it is now; texts and pictures are only touched when what they say changes.
    void Show();

private:
    UI::TextElement* track_ = nullptr;
    UI::TextElement* state_ = nullptr;
    UI::TextElement* time_ = nullptr;
    UI::ImageElement* fill_ = nullptr;
    UI::ImageElement* trackImage_ = nullptr;
    UI::ImageElement* previousImage_ = nullptr;
    UI::ImageElement* nextImage_ = nullptr;
    UI::ImageElement* playPauseImage_ = nullptr;

    void SeekToMouse(bool down);
    bool mouseWasDown_ = true;

    int shownIcon_ = -1;        // the play / pause picture: 0 = pause (playing), 1 = play (paused), -1 none
    int shownIndex_ = -2;       // what the texts say now, so a text is only touched when it changes
    int shownCount_ = -2;
    int shownStatus_ = -1;
    int shownElapsed_ = -1;     // the clock's whole seconds
    int shownLength_ = -1;
    float shownFraction_ = -1.0f;
};

}  // namespace MusicControls
}  // namespace Ext
