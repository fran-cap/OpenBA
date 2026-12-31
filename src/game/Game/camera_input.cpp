// src/game/Game/camera_input.cpp
// In-game camera controller — keyboard/mouse driven view movement.
//
// Clean reimplementation of two helpers that live inside the tool manager's
// Update (0x1401026a0; the object at GameUpdateLoop+0x120, PlayerToolManager):
//   FUN_1400feec0  PlayerToolManager::UpdateCamera  — WASD pan, Q/E rotate, wheel zoom, pitch
//   FUN_1400ff6e0  PlayerToolManager::UpdateHotkeys — TogglePause, the tool's OnKey, camera presets, right-click cancel
//   FUN_1400fe8d0  PlayerToolManager::ApplyCameraView — one preset
//
// Their caller is PlayerToolManager::Update (0x1401026a0, Dialog/entityui.cpp).
//
// ── Camera state lives on the PlayerController at GameWorld+0xE0 ──
//   +0x1c,+0x20,+0x24  focus/target position (x,y,z) — what panning moves
//   +0x28              yaw    (degrees)               — Q/E rotate
//   +0x2c              pitch  (degrees, auto/smoothed)
//   +0x30              distance (smoothed)            — scroll-wheel zoom
//   +0x98..+0xa0       camera basis (right vector)    — NOT populated in standalone,
//                                                        so we derive it from yaw.
// ── Controller (EntityUI, GameUpdateLoop+0x120) smoothing state ──
//   +0x30 player(spacebar) pause flag   +0x38 wheel-allow   +0x3c zoom target
//   +0x40 pitch target   +0x44 manual-pitch 0..1   +0x48 timer
//   +0x70 camera-preset table (5 × 0x1c)   +0x80 tool-active
//   +0xa4 follow flag   +0xa8/+0xac follow target cells
//
// KeyMap input IDs (see inputbindings.cpp): 0/1 mouseXY, 2 mouseDeltaX, 4 wheel,
//   7 mid-mouse, 9/10 rotate L/R, 0xb/0xc forward/back, 0xd/0xe left/right,
//   0xf/0x10 zoom in/out, 0x11/0x12 pitch up/down, 0x17 toggle-pause, 0x2d..0x31
//   camera presets 0..4.
//
// All magic constants are taken verbatim from the exe .rdata (addresses noted).

#include "Game/exe_bodies.h"   // B3R STORAGE: g_gameSettings
#include "Game/GameUpdateLoop.h"   // B3R STORAGE: GameUpdateLoop::_singleton
#include "Game/GameUpdateLoop.h"   // caller batch CB6: the world's named fields
#include "Game/Map.h"   // m_game's class (B.4 GAME-a)
#include "Game/PlayerToolManager.h"   // the camera bodies' class (B.4 GAME-a)
#include "Game/PlayerController.h"    // m_playerController's class
#include "options.h"
#include "clamped_atoi.h"     // review F-087: BANISHED_CAMERA_PIN read without sscanf
#include "showroom.h"          // BANISHED_SHOWROOM camera focus (src/diag/)
#include "Game/exe_bodies.h"   // g_gameSettings
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "system/Value.h"      // ENDGAME B.3.4b System caller batch (Random/Time/Color)
#include "input/Input.h"       // ENDGAME B.3.7 callers (K3)
#include "Game/inputbindings.h"   // GameKey (the KeyMap binding ids)
#include "video/Device.h"   // ENDGAME B.3.9 SS2: Video::Device::_singleton
#include "Entity/ComponentEntity.h"   // B4 S4 RT2: InternalPtr<ComponentEntity>::Get() needs the class complete
#include "Player/Tool.h"            // UpdateHotkeys: the current tool's OnKey / OnCancel
#include "ext/registry.h"             // EXT SEAM (NOT RETAIL, docs/extensions/handins/EYECAM.md, BETTERCAM.md): Ext::Ext()
#include "ext/edge_scroll_focus/edge_scroll_focus.h"   // EXT SEAM (NOT RETAIL, docs/retail_bugs.md §37): fix.edge_scroll_focus
#include "ext/remove_tool/remove_tool.h" // EXT SEAM (NOT RETAIL, docs/extensions/handins/REMOVETOOL.md): ext.remove_tool's key
#include "ext/eye_camera/eye_camera.h"   // EXT SEAM (NOT RETAIL, docs/extensions/handins/EYECAM.md): ext.eye_camera's zoom
#include "ext/camera_angle/camera_angle.h"     // EXT SEAM (NOT RETAIL, docs/extensions/handins/CAMERAANGLE.md): ext.camera_angle's far pitch pair
#include "ext/better_camera/better_camera.h"   // EXT SEAM (NOT RETAIL, docs/extensions/handins/BETTERCAM.md): ext.better_camera's zoom range + steady tilt
#include "ext/touch_mode/touch_mode.h"   // EXT SEAM (NOT RETAIL, docs/android/TOUCH_MODE.md): ext.touch_mode's camera controls
#include "ext/touch_mode/touch_math.h"   // EXT SEAM (NOT RETAIL, docs/android/TOUCH_MODE.md): ApplyHeldZoom
#include "ext/touch_pointer/touch_pointer.h"   // EXT SEAM (NOT RETAIL, docs/android/P11_TOUCH_POINTER.md): ext.touch_pointer's bar

extern "C" bool StartTown_GetSpawnTile(int* x, int* y);   // starttown.cpp (BANISHED_CAMERA_PIN=town)

namespace Game {

namespace {

// ── .rdata constants (Application-x64.exe), decoded from raw bytes ──
constexpr float kDeg2Rad      = 0.01745329f; // 0x1401720cc
constexpr float kRotSpeed     = 90.0f;       // 0x140172204  deg/sec keyboard rotate
constexpr float kMidDragScale = 0.2f;        // 0x1401720fc  mouse-middle drag rotate
constexpr float kPitchStep    = 0.125f;      // 0x1401720ec  manual pitch increment
constexpr float kZoomStep     = 5.0f;        // 0x140172198  distance per zoom action
constexpr float kZoomMin      = 20.0f;       // 0x1401721c4
constexpr float kZoomMax      = 130.0f;      // 0x140172218
constexpr float kZoomSpan     = 110.0f;      // 0x14017220c  (130-20)
constexpr float kPanSpeedFar  = 70.0f;       // 0x1401721f8  pan speed when zoomed out
constexpr float kPanSpeedNear = 12.0f;       // 0x1401721b8  pan speed when zoomed in
constexpr float kPitchFarMan  = -65.0f;      // 0x140172298
constexpr float kPitchFarFlat = 85.0f;       // 0x140172200
constexpr float kPitchNearMan = -25.0f;      // 0x140172290
constexpr float kPitchNearFlt = 60.0f;       // 0x1401721f0
constexpr float kSmoothNew    = 0.1f;        // 0x1401720e8  exp-smoothing alpha
constexpr float kSmoothOld    = 0.9f;        // 0x140172134
constexpr float kClampBase    = 100.0f;      // 0x140172208
constexpr float kClampSpan    = 150.0f;      // 0x14017221c
constexpr float kHalf         = 0.5f;        // 0x140172114
constexpr float kFollowSnap   = 0.1f;        // 0x1401720e4
constexpr float kFollowLerp   = 0.2f;        // 0x1401720f8  (1 - kSmoothOld_follow)
constexpr float kFollowKeep   = 0.8f;        // 0x140172128

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// KeyMap accessor (the triple-deref exref pattern, same as inputbindings.cpp):
// Input::Configuration's first field.
inline const Input::KeyMap* CamKeyMap() {
    if (Input::Configuration::_singleton == nullptr) return nullptr;
    return Input::Configuration::_singleton->_keyMap;
}

// f3e0 = 0x14009f3e0 grid->world: Map::GetTerrainPos (Game/Map.h).

// Video::Device (screen dims): retail reads **exref 0x140151a80; the class static
// is that cell (ENDGAME B.3.9 SS2). +4=W, +8=H.
inline bool ScreenSize(int& w, int& h) {
    w = h = 0;
    const ::Video::Device* dev = ::Video::Device::_singleton;
    if (!dev) return false;
    w = dev->backBufferWidth;    // +0x04
    h = dev->backBufferHeight;   // +0x08
    return true;
}

// The BANISHED_CAMERA_PIN harness's pin state (NOT RETAIL, harness only: the values are free).
enum class CameraPinState : int {
    Unresolved = -1,   // the option is not parsed yet, or a "town" pin waits for the spawn tile
    Off        = 0,    // no pin: the option is empty or matches neither form
    Pinned     = 1,    // x,y[,dist[,yaw]], the resolved town tile, or the showroom focus
};

} // namespace

} // namespace Game

// ============================================================
// UpdateCamera — port of FUN_1400feec0
// ============================================================
//   this      = GameUpdateLoop::m_toolManager (+0x120 controller)
//   inputFlag = "no UI input focus" (1 = gameplay has input)
//   timeTicks = frame delta as System::Time ticks (int64)
void PlayerToolManager::UpdateCamera(int inputFlag, int64_t timeTicks) {
    using namespace Game;
    if (GameUpdateLoop::_singleton == nullptr) return;

    const Input::KeyMap* keyMap = CamKeyMap();
    if (!keyMap) return;

    PlayerController* pc = GameUpdateLoop::_singleton->m_playerController;
    if (!pc) return;

    System::Time timeObj;
    timeObj._ticks = timeTicks;
    const float dt = timeObj.AsSeconds();

    // ── yaw: keyboard rotate (ids 9/10) + middle-mouse drag (id 7 + mouseDeltaX id 2) ──
    float yaw = pc->yaw;
    if (keyMap->GetValue(0, ToUnderlying(GameKey::RotateLeft)))  yaw -= dt * kRotSpeed;   // RotateLeft
    if (keyMap->GetValue(0, ToUnderlying(GameKey::RotateRight))) yaw += dt * kRotSpeed;   // RotateRight
    if (keyMap->GetValue(0, ToUnderlying(GameKey::MouseMiddle))) {                          // MouseMiddle drag
        short ddx = keyMap->GetValue(0, ToUnderlying(GameKey::MouseDeltaX));
        yaw -= (float)ddx * kMidDragScale;
    }

    // ── pan input axes: edge-scroll (optional) then keyboard overrides ──
    float panX = 0.0f; // left/right axis
    float panY = 0.0f; // forward/back axis
    // Game-settings byte +0x14 (DAT_1401c3de0 -> settings base): edge-scroll enabled.
    // EXT SEAM (NOT RETAIL, docs/retail_bugs.md §37): fix.edge_scroll_focus skips the arm on a frame where the
    // game window is not the foreground window (the mouse poller then reports the cursor at 0, 0, which the
    // tests below read as the left and top edges). Row off: retail's test alone.
    const bool edgeScrollOn = g_gameSettings != nullptr && g_gameSettings->edgeScroll != 0;
    const bool edgeFix = Ext::Fix().edge_scroll_focus;
    if (Ext::EdgeScrollFocus::ReadsPointer(edgeScrollOn, edgeFix,
                                           !edgeFix || Ext::EdgeScrollFocus::WindowIsForeground())) {
        int sw, sh; ScreenSize(sw, sh);
        unsigned mx = (unsigned)(uint16_t)keyMap->GetValue(0, ToUnderlying(GameKey::MouseX));
        unsigned my = (unsigned)(uint16_t)keyMap->GetValue(0, ToUnderlying(GameKey::MouseY));
        if (mx < 4)                               panX = -1.0f;
        if ((int)mx > sw - 5 && (int)mx < sw)     panX =  1.0f;
        if (my < 4)                               panY = -1.0f;
        if ((int)my > sh - 5 && (int)my < sh)     panY =  1.0f;
    }
    if (keyMap->GetValue(0, ToUnderlying(GameKey::Left))) panX = -1.0f; // Left
    if (keyMap->GetValue(0, ToUnderlying(GameKey::Right))) panX =  1.0f; // Right
    if (keyMap->GetValue(0, ToUnderlying(GameKey::Forward))) panY = -1.0f; // Forward
    if (keyMap->GetValue(0, ToUnderlying(GameKey::Back))) panY =  1.0f; // Back

    // ── zoom target (+0x3c) init + wheel/key input ──
    if (zoomTarget == 0.0f)
        zoomTarget = pc->distance; // seed from current distance

    short wheel = keyMap->GetValue(0, ToUnderlying(GameKey::MouseWheel));
    if (inputFlag == 0 && !followActive) wheel = 0; // no wheel zoom if UI focused (+0x38)
    int zoomDir;
    if (keyMap->Pressed(0, ToUnderlying(GameKey::ZoomIn))) {          // ZoomIn
        zoomDir = 1;
    } else if (keyMap->Pressed(0, ToUnderlying(GameKey::ZoomOut))) {  // ZoomOut
        zoomDir = -1;
    } else {
        zoomDir = wheel;
    }
    // EXT SEAM (NOT RETAIL, docs/android/TOUCH_MODE.md): ext.touch_mode's held control (pad, rotate,
    // zoom) drives the same locals the keys above drive; a key that set one keeps it.
    // EXT SEAM (NOT RETAIL, docs/android/P11_TOUCH_POINTER.md): ext.touch_pointer's two-finger camera
    // reaches the same locals through touch_mode's hold, and its action bar follows the current tool.
    // P11b: the pad's ramped pan speed comes back in panGain (1 = retail's speed, the only value without the seam).
    // P11c: a held zoom button's continuous zoom comes back in heldZoom (retail's steps, + in; 0 without the seam).
    float panGain = 1.0f;
    float heldZoom = 0.0f;
    if (Ext::Ext().touch_mode || Ext::Ext().touch_pointer || Ext::TouchMode::Shown())
        Ext::TouchMode::CameraInput(dt, yaw, panX, panY, zoomDir, panGain, heldZoom);
    if (Ext::Ext().touch_pointer || Ext::TouchPointer::Shown())
        Ext::TouchPointer::GameFrame();

    // EXT SEAM (NOT RETAIL, docs/extensions/handins/EYECAM.md): while
    // ext.eye_camera follows a citizen the zoom moves the eye's own distance
    // and retail's zoom target (+0x3C) is left alone.
    if (Ext::Ext().eye_camera && Ext::EyeCamera::Active()) {
        zoomDir = Ext::EyeCamera::Zoom(zoomDir);
        heldZoom = Ext::EyeCamera::ZoomBy(heldZoom);
    }

    // ── manual pitch accumulator +0x44 (0..1) from PitchUp/PitchDown (ids 0x11/0x12) ──
    if (keyMap->Pressed(0, ToUnderlying(GameKey::PitchUp)))
        manualPitch += kPitchStep;
    else if (keyMap->Pressed(0, ToUnderlying(GameKey::PitchDown)))
        manualPitch -= kPitchStep;
    manualPitch = clampf(manualPitch, 0.0f, 1.0f);

    // EXT SEAM (NOT RETAIL, docs/extensions/handins/BETTERCAM.md): ext.better_camera's zoom range ("Wider zoom"),
    // the toggle read once per frame. Off = retail's own constants (the values below are the same floats). The
    // steady tilt it once carried is ext.camera_angle's (below).
    const bool betterCam = Ext::Ext().better_camera;
    const float zMin  = betterCam ? Ext::BetterCamera::kZoomMin  : kZoomMin;
    const float zMax  = betterCam ? Ext::BetterCamera::kZoomMax  : kZoomMax;
    const float zSpan = betterCam ? Ext::BetterCamera::kZoomSpan : kZoomSpan;
    // Row off: a zoom target outside retail's range (a save, or a camera preset, written with the row on) goes back into
    // 20 .. 130 before anything reads it. A no-op for every value retail itself can hold; retail's own seeding of a zero
    // target from the distance (above) has already run.
    // EXT SEAM (NOT RETAIL, docs/android/P11D_ZOOM.md): with ext.touch_mode on the near limit is
    // ext.touch_mode_zoom_min (the nearer of it and zMin) for every zoom input; zMin and zSpan, which normalise the
    // zoom for the pitch and the pan speed below, stay the frame's own. Row off: zNear == zMin.
    const float zNear = Ext::TouchMode::NearZoomLimit(zMin, Ext::Ext().touch_mode, Ext::Val().touch_mode_zoom_min);
    if (!betterCam)
        zoomTarget = Ext::BetterCamera::ClampToRetailRange(zoomTarget, zNear);

    // ── apply zoom step to the zoom target, clamp 20..130 ──
    if (zoomDir != 0) {
        float z = zoomTarget + (zoomDir < 1 ? kZoomStep : -kZoomStep);
        zoomTarget = clampf(z, zNear, zMax);
    }
    // EXT SEAM (NOT RETAIL, docs/android/TOUCH_MODE.md): ext.touch_mode's held zoom button and the pinch, the zoom
    // target and the smoothed distance moved together inside the frame's range (retail's or better_camera's, the
    // near end touch_mode's).
    if (heldZoom != 0.0f)
        Ext::TouchMode::ApplyHeldZoom(heldZoom, kZoomStep, zNear, zMax, zoomTarget, pc->distance);

    // ── pitch/distance coupling ──
    const float manual  = manualPitch;                        // 0..1
    const float normZ   = (zoomTarget - zMin) / zSpan;       // 0..1
    // EXT SEAM (NOT RETAIL, docs/extensions/handins/CAMERAANGLE.md): ext.camera_angle replaces the far pair from
    // ext.camera_tilt (camera_angle.h); row off = retail's two constants, and with steady = false PitchTarget is
    // retail's expression in retail's order, so the faithful pitch is bit-identical.
    float farMan = kPitchFarMan;
    float farFlat = kPitchFarFlat;
    Ext::CameraAngle::FarPair(Ext::Ext().camera_angle, Ext::Val().camera_tilt, kPitchFarMan, kPitchFarFlat,
                              kPitchNearMan, kPitchNearFlt, farMan, farFlat);
    const float newPitchTarget = Ext::BetterCamera::PitchTarget(manual, normZ, farMan, farFlat, kPitchNearMan, kPitchNearFlt, false);
    pitchTarget = newPitchTarget;                             // +0x40

    // pan speed scales with zoom (near=12, far=70)
    const float panSpeed = normZ * kPanSpeedFar + (1.0f - normZ) * kPanSpeedNear;

    // commit yaw; smooth pitch and distance toward their targets
    pc->yaw = yaw;
    pc->pitch = newPitchTarget * kSmoothNew + pc->pitch * kSmoothOld;
    pc->distance = pc->distance * kSmoothOld + zoomTarget * kSmoothNew;

    // ── pan: move focus along the camera's ground-plane basis ──
    // Original reads the camera right-vector from PlayerController+0x98; that field is
    // not populated in standalone, so derive it from yaw (matching Vector3::FromYawPitch:
    // view dir = (-cos·sin yaw, cos·cos yaw, sin), giving right = (cos yaw, sin yaw, 0)).
    float nlen = std::sqrt(panX * panX + panY * panY);
    if (nlen > 0.0f) {
        const float nx = panX / nlen;
        const float ny = panY / nlen;
        const float yawR = yaw * kDeg2Rad;
        const float cy = std::cos(yawR), sy = std::sin(yawR);
        const float rightX =  cy, rightY =  sy;   // camera right basis (PlayerController+0x98)
        const float fwdX   =  sy, fwdY   = -cy;   // cross(right, up=(0,0,1))
        const float aR = panSpeed * panGain * nx; // along right (panGain: the ext seam above, 1 in retail)
        const float aF = panSpeed * panGain * ny; // along forward
        pc->target.x += (rightX * aR + fwdX * aF) * dt;
        pc->target.y += (rightY * aR + fwdY * aF) * dt;
        // z basis is 0 for both vectors, so focus.z is unaffected by panning.
    }

    // ── clamp focus to the (zoom-scaled) map bounds ──
    {
        Map* grid = GameUpdateLoop::_singleton->m_game;
        if (grid) {
            // EXT SEAM (NOT RETAIL, docs/extensions/handins/BETTERCAM.md): with ext.better_camera on, a distance
            // past retail's far limit reads as that limit, so the square stops shrinking at retail's 0.8. Row off:
            // the distance as it is.
            const float clampDist = betterCam ? Ext::BetterCamera::PanClampDistance(pc->distance) : pc->distance;
            float factor = clampf(1.0f - (clampDist - kClampBase) / kClampSpan, 0.0f, 1.0f);
            float halfExtent = (float)grid->size * kHalf * factor;
            // Retail 0x1400ff451..0x1400ff4ae: Math::Vector3::Clamp(target, (-h,-h,0), (h,h,0))
            // (Runtime 0x18007cbe0) on the whole focus, z included (R12D = 0 at +0x48 and
            // +0x58): the look-at height is 0 after every call. A NaN x / y comes out as +h.
            const Math::Vector3 lo(-halfExtent, -halfExtent, 0.0f);
            const Math::Vector3 hi(halfExtent, halfExtent, 0.0f);
            pc->target = pc->target.Clamp(lo, hi);
        }
    }

    // ── follow/center-on-entity smooth move (only when the +0xa4 flag is set) ──
    if (cameraMoveActive) {
        Map* grid = GameUpdateLoop::_singleton->m_game;
        if (grid) {
            const int gw = grid->size;
            const float halfCell = (float)(gw >> 1) - kHalf;
            float worldA[3] = {0,0,0}, worldB[3] = {0,0,0};
            int cellA = cameraMoveEndCell;
            int cellB = cameraMoveStartCell;
            float inA[3] = { (float)(cellA % gw) - halfCell, (float)(cellA / gw) - halfCell, 0.0f };
            float inB[3] = { (float)(cellB % gw) - halfCell, (float)(cellB / gw) - halfCell, 0.0f };
            grid->GetTerrainPos(worldA, inA, '\0', nullptr);   // 0x14009f3e0
            grid->GetTerrainPos(worldB, inB, '\0', nullptr);
            float midX = (worldA[0] + worldB[0]) * kHalf;
            float midY = (worldA[1] + worldB[1]) * kHalf;
            float* fx = &pc->target.x;
            float* fy = &pc->target.y;
            float* fz = &pc->target.z;
            *fx = midX * kFollowLerp + *fx * kFollowKeep;
            *fy = midY * kFollowLerp + *fy * kFollowKeep;
            *fz = 0.0f * kFollowLerp + *fz * kFollowKeep;
            float dx = *fx - midX, dy = *fy - midY, dz = *fz;
            if (std::sqrt(dx*dx + dy*dy + dz*dz) < kFollowSnap)
                cameraMoveActive = false;
        }
    }

    // Harness (env BANISHED_CAMERA_PIN=x,y[,dist[,yaw]]): pin the camera focus to a world
    // position every frame, overriding pan/follow, so a verification run can look at a
    // known spot (e.g. the demo quarry) without keyboard input. World coords are
    // cell - (mapDim/2 - 0.5); dist defaults to 40. The optional yaw (degrees) pins the
    // camera's heading too (an azimuth pair for view-dependence checks, TS-CORE). A fifth value pins the
    // manual pitch (0 top-down .. 1 flat, what the pitch keys move), for a view near the horizon.
    // A trailing `,sweep` (HITCH_BGSAVE scenario 3) keeps the focus pinned but moves the rest of
    // the camera every call, through the same fields the keys write: the yaw turns at 40 deg/s,
    // the zoom target (+0x3C) swings 25 around the pinned distance and the manual pitch (+0x44)
    // sweeps 0..1, so the pitch target (+0x40) and the smoothed distance and pitch follow. A
    // camera that never stops, for the save-while-moving checks.
    static CameraPinState s_pin = CameraPinState::Unresolved;
    static float s_pinX = 0, s_pinY = 0, s_pinDist = 40.0f;
    static float s_pinZ = 0.0f;   // focus height; only the showroom sets it
    static bool s_pinHasYaw = false;
    static float s_pinYaw = 0.0f;
    static bool s_pinHasPitch = false;      // x,y,dist,yaw,pitch: the manual pitch (+0x44), 0 top-down .. 1 flat
    static float s_pinManualPitch = 0.0f;
    static bool s_sweep = false;
    static float s_sweepT = 0.0f;
    if (static_cast<int>(s_pin) < 0) {   // Unresolved (a sign test: == Unresolved compiles differently)
        const char* e = Opt().cameraPin;
        s_pin = CameraPinState::Off;
        if (e && e[0]) {
            s_sweep = std::strstr(e, ",sweep") != nullptr;
            // "%f,%f,%f,%f", read with the checked scanner (review F-087: sscanf's %f is
            // undefined on a value out of float range).
            float pin[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            const int got = ScanClampedFloats(e, pin, 5);
            if (got >= 2) {
                s_pinX = pin[0];
                s_pinY = pin[1];
                if (got >= 3)
                    s_pinDist = pin[2];
                s_pin = CameraPinState::Pinned;
                if (got >= 4) {
                    s_pinYaw = pin[3];
                    s_pinHasYaw = true;
                }
                if (got >= 5) {
                    s_pinManualPitch = clampf(pin[4], 0.0f, 1.0f);
                    s_pinHasPitch = true;
                }
            }
            // "town[,dist]": pin on the start-town spawn tile, whatever seed/map size
            // produced it (the stress harness uses this — the spawn tile differs per map).
            // Resolved lazily: the tile only exists once StartTown_SpawnEntities has run,
            // which is before the first camera tick of the world.
            else if (std::strncmp(e, "town", 4) == 0) {
                int tx = 0, ty = 0;
                if (StartTown_GetSpawnTile(&tx, &ty) && GameUpdateLoop::_singleton != nullptr) {
                    const Map* game = GameUpdateLoop::_singleton->m_game;
                    const int dim = game ? game->size : 0;
                    if (dim > 0) {
                        s_pinX = (float)tx - ((float)(dim >> 1) - 0.5f);
                        s_pinY = (float)ty - ((float)(dim >> 1) - 0.5f);
                        // ",%f,%f" after "town".
                        float town[2] = {0.0f, 0.0f};
                        const int gotTown = e[4] == ',' ? ScanClampedFloats(e + 5, town, 2) : 0;
                        if (gotTown >= 1) s_pinDist = town[0];
                        if (gotTown >= 2) {
                            s_pinYaw = town[1];
                            s_pinHasYaw = true;
                        }
                        s_pin = CameraPinState::Pinned;
                        std::fprintf(stderr, "[CameraPin] town tile=(%d,%d) dim=%d -> world (%.1f,%.1f) dist=%.0f\n",
                                     tx, ty, dim, s_pinX, s_pinY, s_pinDist);
                    }
                }
                if (s_pin == CameraPinState::Off)
                    s_pin = CameraPinState::Unresolved;   // not ready yet — retry next tick
            }
        }
    }
    // BANISHED_SHOWROOM (src/diag/showroom.h): the pin follows the showroom's shot sequence,
    // one placed building at a time, or stays on the forest under a bench line.
    {
        float focusX = 0.0f;
        float focusY = 0.0f;
        float focusZ = 0.0f;
        float focusDist = 0.0f;
        float focusYaw = 0.0f;
        if (Showroom_CameraFocus(&focusX, &focusY, &focusZ, &focusDist, &focusYaw)) {
            s_pin = CameraPinState::Pinned;
            s_pinX = focusX;
            s_pinY = focusY;
            s_pinZ = focusZ;
            s_pinDist = focusDist;
            s_pinYaw = focusYaw;
            s_pinHasYaw = true;
            // A "bench ... sweep" line moves the camera around the forest centre as ,sweep does.
            if (Showroom_BenchSweep())
                s_sweep = true;
        }
    }
    if (s_pin != CameraPinState::Off) {
        pc->target.x = s_pinX;
        pc->target.y = s_pinY;
        pc->target.z = s_pinZ;
        if (s_sweep) {
            s_sweepT += dt;
            pc->yaw = s_pinYaw + 40.0f * s_sweepT;
            zoomTarget = clampf(s_pinDist + 25.0f * std::sin(s_sweepT * 2.0f), kZoomMin, kZoomMax);
            manualPitch = 0.5f + 0.5f * std::sin(s_sweepT * 1.3f);
        } else {
            pc->distance = s_pinDist;
            zoomTarget = s_pinDist;   // zoom target, so smoothing doesn't fight it
            if (s_pinHasYaw) pc->yaw = s_pinYaw;
            if (s_pinHasPitch) manualPitch = s_pinManualPitch;   // read by the next call's pitch target
        }
    }


    // ── decrement the controller's input timer (+0x48) ──
    int64_t* tmr = &tickSoundCooldown;
    *tmr -= timeTicks;
    if (*tmr < 0) *tmr = 0;

}

// ============================================================
// Apply one camera preset (port of FUN_1400fe8d0)
// ============================================================
void PlayerToolManager::ApplyCameraView(int index) {
    PlayerCameraView* table = cameraViews._data;
    if (!table) return; // no preset table
    const PlayerCameraView* p = &table[index];
    if (!p->used) return; // preset slot not set

    PlayerController* pc = GameUpdateLoop::_singleton->m_playerController;
    if (!pc) return;
    pc->distance = p->distance; // distance
    pc->yaw = p->yaw;      // yaw
    pc->target.x = p->position.x;  // focus x
    pc->target.y = p->position.y;  // focus y
    pc->target.z = p->position.z;  // focus z
    pc->pitch = p->pitch;    // pitch
    zoomTarget = p->distance;   // zoom target
    pitchTarget = p->pitch;   // pitch target
    // Re-run movement with dt=0 to settle smoothing onto the preset immediately.
    UpdateCamera(0, 0);
}

// ============================================================
// UpdateHotkeys — 0x1400ff6e0 (EntityUI::Update's input half)
// ============================================================
// TogglePause (0x17) unless the pause is locked (GameWorld +0xd0 bit 10); then
// the current tool's OnKey (slot 6, +0x30) with the input flag, and only when it
// returns non-zero: the five camera views (0x2d..0x31) and, with the input
// flag, the right-click cancel (action 6) while no tool is forced (+0x80 == 0):
// the tool's OnCancel (slot 9, +0x48) answering 0 drops back to the EditTool.
// No null test on the key map, the world or the tool: retail has none.
void PlayerToolManager::UpdateHotkeys(bool inputFlag) {
    const Input::KeyMap* keyMap = Input::Configuration::_singleton->_keyMap;
    if (keyMap->Pressed(0, ToUnderlying(GameKey::TogglePause))
        && ((GameUpdateLoop::_singleton->m_gameFlags >> 10) & 1) == 0)
        paused = !paused;
    // EXT SEAM (NOT RETAIL, docs/extensions/handins/REMOVETOOL.md): ext.remove_tool reads its key (it may
    // change the current tool), and one it takes moves no camera. Row off: it only lets go of a tool of its own.
    Ext::RemoveTool::ReadHotkeys(*this, inputFlag);
    if (currentTool.Get()->OnKey(inputFlag)) {
        for (int i = 0; i < 5; ++i) {
            if (keyMap->Pressed(0, i + ToUnderlying(GameKey::Camera0)) &&
                !Ext::RemoveTool::OwnsCameraKey(i))
                ApplyCameraView(i);
        }
        if (inputFlag && keyMap->Pressed(0, ToUnderlying(GameKey::MouseRight)) && !tutorialRestricted) {
            if (!currentTool.Get()->OnCancel())
                SelectTool(nullptr);
        }
    }
}
