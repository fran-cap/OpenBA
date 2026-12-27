// ============================================================================
// src/platform/posix/window_posix.cpp -- Platform::Window hooks (POSIX / Linux)
// ============================================================================
// The POSIX half of src/platform/common/platform_window_hooks.h. Linux has one step of its
// own at these spots, SetDesktopFullscreen; every other body is the identity (or does
// nothing): the window is created with the Vulkan flag and placed exactly as the shared SDL
// code places it. A Darwin twin (src/platform/darwin/window_darwin.cpp) replaces this file
// whole on Apple.
// ============================================================================

#include "platform_window_hooks.h"

#include "app/options.h"

#include <SDL3/SDL_video.h>

namespace Platform {
namespace Window {

uint64_t PrepareCreate(int32_t* width, int32_t* height) {
    (void)width;
    (void)height;
    return SDL_WINDOW_VULKAN;
}

void ConfigureBackgroundWindow(SDL_Window* window) {
    (void)window;
}

void FitToUsableScreen(SDL_Window* window, const FrameBorders& frame, int32_t* clientX,
                       int32_t* clientY, int32_t* clientW, int32_t* clientH) {
    (void)window;
    (void)frame;
    (void)clientX;
    (void)clientY;
    (void)clientW;
    (void)clientH;
}

// xdg_toplevel.set_fullscreen on Wayland, _NET_WM_STATE_FULLSCREEN on X11. The window has no
// fullscreen mode set, so this is SDL's desktop fullscreen: the display keeps its mode, and the
// window is not minimised when it loses the focus. A window manager that refuses leaves the
// borderless window SetWindowPos has just placed.
void SetDesktopFullscreen(SDL_Window* window, bool fullscreen) {
    if (fullscreen && Opt().background) return;   // the harness's small window stays small
    const bool isFullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (isFullscreen == fullscreen) return;
    SDL_SetWindowFullscreen(window, fullscreen);
    SDL_SyncWindow(window);
}

void ApplyInitialWindowGeometry(SDL_Window* window, int savedX, int savedY, int savedPxW,
                                int savedPxH, int videoW, int videoH) {
    (void)window;
    (void)savedX;
    (void)savedY;
    (void)savedPxW;
    (void)savedPxH;
    (void)videoW;
    (void)videoH;
}

void QueryScreenForModes(int* maxW, int* maxH, int* nativeW, int* nativeH) {
    *maxW = 0;
    *maxH = 0;
    *nativeW = 0;
    *nativeH = 0;
}

float RenderScale() {
    return 1.0f;
}

bool RenderScaleAdjustable() {
    return false;
}

void SetRenderScale(int percent) {
    (void)percent;
}

bool FixedDisplaySurface() {
    return false;
}

void SetPreferredFrameRate(float fps) {
    (void)fps;
}

void ReapplyPreferredFrameRate() {
}

}  // namespace Window
}  // namespace Platform
