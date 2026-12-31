// ============================================================================
// src/ext/render_pipe/render_pipe.cpp -- ext.render_pipe: the split frame, its
// packet emitted on a render thread (RENDERPIPE-1) or, on fewer than three
// physical cores, on the main thread in the pipelined order (RENDERPIPE-0)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/RENDERPIPE0.md, RENDERPIPE1.md;
// THREADRESEARCH.md sections 1.4, 1.5 and 5.1.
//
// THE SEAM. Engine::MainLoop::_extFrame (MainLoop.h), null by default. While
// the extension is installed, MainLoop::Frame calls `Hook`:
//   kExtBeforeSteps  before the first fixed step of a Frame that steps: THE
//                    FENCE -- the pending packet is joined (sequential: emitted;
//                    threaded: the render thread waited idle), so the sim never
//                    runs with render work in flight;
//   kExtFrameTail    in place of the tail's `_time` store and `Draw(alpha)`.
//
// THE TAIL (pipe_driver.h's Driver over pipe_state.h's PipeState): either the
// faithful tail (the two statements, copied below) after joining anything
// pending, or the pipelined frame:
//   1. the main half of frame N+1 into the free Renderer slot (MainHalf: a copy
//      of GameUpdateLoop::Draw steps 1-6 and Renderer::Draw's pass 1, the
//      context writes recorded into the packet as values) -- on the render
//      thread's machine, CONCURRENT with the emit of frame N;
//   2. the join of frame N: the render thread waited idle (THE HAND-OFF), or,
//      sequential, N emitted here (EngineOps through packet.h's Emit:
//      MainLoop::Frame's `_time` store, MainLoop::Draw's BeginCommands /
//      ClearResources / viewport, the recorded context writes, pass 2, the
//      post-scene draws, the post-draw callbacks, EndCommands, the frame
//      index, Finish);
//   3. N+1 held -- threaded: published to the render thread.
//
// THE RENDER THREAD (RENDERPIPE-1): one persistent System::Thread at NORMAL
// priority, created at install when Cpu::RenderThread(physical cores), parked
// on handoff.h's condition variable between packets, stopped and joined at
// uninstall. The device lock moves with the emit: BeginCommands takes it and
// FinishPresent drops it, both on the render thread; the main half takes none.
// A failed Present is only REPORTED by the render thread; the recovery
// (finish_split.h) runs on the main thread at the next join.
//
// THE RELEASE (RENDERPIPE_FENCE.md): after the post-draw callbacks the emit
// releases the fence (EngineOps::Released -> Handoff::Release), so the steps
// overlap EndCommands, the frame index and Present. The command stream is the
// same: only the main thread's wait moves.
//
// THE OVERLAP (docs/android/P13_OVERLAP.md): with the render thread up and the
// fence wait worth it (overlap_governor.h), the main half ends by pointing the
// packet's items at frozen copies of their geometry (snapshot.h); such a packet
// is not waited for at THE FENCE: its pass 2 runs beside the next Frame's steps,
// and its Gate (EngineOps::Gate, between pass 2 and the post-scene draws, the
// device lock dropped while it waits) holds the UI, tool and save-load draws
// until the main thread reaches the Frame tail, which opens it and waits for the
// release there (the fence, moved after the steps).
// Before MainLoop::Update ends the loop (kExtBeforeTransition) the thread is joined.
//
// THE SIX FIXES (THREADRESEARCH section 1.5):
//   1 two Renderer instances, ping-pong: slot 0 = GameUpdateLoop::m_renderer,
//     slot 1 = g_second (allocated at install, freed at uninstall);
//   2 pass 1 latches the index the context will hold at this packet's pass 2
//     (pipe_driver.h: the pending packet's + 1, or the context's when nothing
//     is pending -- the context is never read while the render thread runs);
//   3 the context writes made before pass 2 are packet values replayed by the
//     emit in retail's order;
//   4 SunLight::Set (Weather::DrawUpdate's sun half) and
//   5 PlayerController::UpdateCamera run only when nothing is pending (the
//     render thread idle and joined); otherwise skipped -- the RenderPipeIdem
//     shadow proves the skipped call would have written the same bytes (the
//     camera half runs after the join, render thread idle, on the real camera
//     with its bytes restored);
//   6 the SkinMemo scope around pass 2 only (passes.cpp).
// ============================================================================
#include "ext/render_pipe/render_pipe.h"
#include "ext/better_trees/better_trees.h"   // NATURAL_GROWTH.md: SeasonStamp
#include "ext/better_trees/falling_leaves.h"   // NATURAL_GROWTH.md section 7: LeavesFrame
#include "ext/leaf_lod/leaf_lod.h"   // LEAF_LOD.md: Frame
#include "Game/Calendar.h"                     // NATURAL_GROWTH.md: GameUpdateLoop::m_dayCounter's year time
#include "ext/render_pipe/render_pipe_internal.h"
#include "ext/render_pipe/packet.h"
#include "ext/render_pipe/pipe_state.h"
#include "ext/render_pipe/pipe_driver.h"
#include "ext/render_pipe/handoff.h"
#include "ext/render_pipe/finish_split.h"
#include "ext/render_pipe/snapshot.h"
#include "ext/render_pipe/resource_pin.h"   // P13_OVERLAP 2.8: the EdgeMeshes a snapshot shares
#include "ext/render_pipe/display_clock.h"  // SMOOTHREPLAY: the alpha a frame is drawn at
#include "ext/render_pipe/ui_layer.h"       // SMOOTHREPLAY: the recorded interface
#include "ext/render_pipe/replay_params.h"  // SMOOTHREPLAY: the display delay (ReplayLook)
#include "ext/render_pipe/gpu_plan.h"       // SMOOTHREPLAY: when the GPU is done with what was presented
#include "ext/tweak/ext_tweaks.h"           // the debug tweak overlay's copy of it (empty without the overlay)

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "engine/MainLoop.h"
#include "engine/UpdateLoop.h"
#include "graphics/Camera.h"
#include "graphics/Mesh.h"        // MeshInstance::_extInstancedState (P13_OVERLAP)
#include "graphics/SunLight.h"
#include "math/Math.h"
#include "object/External.h"
#include "system/Thread.h"
#include "system/Timer.h"
#include "system/Value.h"
#include "video/CompanionData.h"   // Video::ContextData: BeginCommands / EndCommands / Finish
#include "video/Context.h"
#include "video/Device.h"
#include "ui/UserInterface.h"
#include "save/SaveLoad.h"
#include "Game/GameUpdateLoop.h"
#include "frame_limiter.h"     // src/app: FrameLimiter::TickInGame (the in-game frame cap), LastWaitUs
#include "platform_time.h"        // Platform::WaitTimerSleep (the early wait's lead)
#include "platform_perf_hint.h"   // Platform::PerfHint: the render thread's performance hint session (Android P12)
#include "Game/Minimap.h"
#include "Game/PlayerController.h"
#include "Entity/ComponentEntity.h"   // PlayerToolManager.h instantiates InternalPtr<ComponentEntity>::Get
#include "Game/PlayerToolManager.h"
#include "Game/WeatherSimulation.h"
#include "Game/exe_constants.h"   // kRdata_*
#include "Component/EnvironmentDescription.h"
#include "Player/Tool.h"
#include "ext/registry.h"
#include "platform/common/cpu/roster.h"      // Cpu::RenderThread (block CPULIMIT)
#include "platform/common/cpu/topology.h"    // Cpu::Get().physical
#include "ext/eye_camera/eye_camera.h"
#include "ext/better_camera/better_camera.h"   // FrameFarPlane: the camera step's far plane
#include "ext/touch_pointer/touch_pointer.h"   // ToolAimHeld: the tool flag (P11b)
#include "ext/ground_draw.h"   // the ground draw (ext.map_overlays, ext.show_grid), carried to pass 2 in the packet
#include "ext/scene_draw.h"    // the scene draw (ext.depth_of_field), carried to pass 2 in the packet
#include "ext/sharp_ui/sharp_ui.h"
#include "ext/site_highlight/site_highlight.h"
#include "ext/ambient_occlusion/ambient_occlusion.h"   // AOCORE: the AO arm, recorded into the packet
#include "options.h"
#include "clamped_atoi.h"     // review F-087: atoi on BANISHED_* text
#include "renderdoc_integration.h"
#include "scene_watch.h"
#include "stress_harness.h"   // g_verifyOn / StressHarness_Verify, the pipe draw brackets

namespace Ext {
namespace RenderPipe {
namespace {

Graphics::Renderer* g_second    = nullptr;  // fix 1: slot 1
bool                g_installed = false;

Graphics::Renderer* SlotRenderer(GameUpdateLoop& g, int32_t slot) {
    return slot == 0 ? g.m_renderer : g_second;
}

inline uint32_t Bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

// ===========================================================================
// SMOOTHREPLAY (docs/extensions/handins/SMOOTHREPLAY.md): the replayed frames.
// While the claimed steps run, the emit parked at its gate presents the frame it
// has drawn (pass 2, with the last real frame's interface over it: ui_layer.h)
// and draws pass 2 again at the display clock's alpha (display_clock.h), for as
// long as one more is predicted to fit before the steps end. The last pass 2 is
// the one the real interface is drawn over once the gate opens.
// ===========================================================================
struct ReplayCounters {
    std::atomic<uint64_t> claims{0};    // emits that found their gate claimed, the replay asked for
    std::atomic<uint64_t> frames{0};    // replayed frames presented
    std::atomic<uint64_t> noLayer{0};   // claims with no usable interface record (a tool or the save-load screen drew)
    std::atomic<uint64_t> stopped{0};   // claims whose replays ended on a lost device or a refused begin
    std::atomic<uint64_t> yielded{0};   // claims whose replays ended because a step waited for the device lock
    std::atomic<uint64_t> tool{0};      // real frames whose record carries the tool's or ext.site_highlight's overlay
};
ReplayCounters g_replay;
std::atomic<int32_t> g_lockWaiters{0};   // Video::Device::_extLockWaiters while the render thread is up
int64_t g_replayEstimateUs = 2500;   // the render thread only: one replayed frame's span, smoothed
bool    g_replaySaid = false;        // the render thread only: the first replayed frame was logged
GpuPlan g_gpuPlan;                   // the render thread only: when the GPU is done with what was presented
std::atomic<int64_t> g_gpuMaxUs{-1}; // the largest GPU frame time a replay was planned with (the stress window's)
// OVERLAP: the GPU's frame time read once per threaded emit (the [Stress::overlap] line).
std::atomic<uint64_t> g_tlGpuUs{0};
std::atomic<uint64_t> g_tlGpuN{0};

// A threaded emit presented a frame (a real one or a replayed one): the GPU has it to do.
void NotePresented() {
    int64_t gpuUs = 0;
    if (GpuFrameUs(&gpuUs)) g_gpuPlan.Presented(NowUs(), gpuUs);
}

// What ReplayFits is asked with: the replayed frame's submission (`estimateUs`), or, where the
// backend measures the GPU's time for a frame, the time until the GPU would be done with it.
int64_t ReplayNeedUs(int64_t estimateUs) {
    int64_t gpuUs = 0;
    if (!GpuFrameUs(&gpuUs)) return estimateUs;
    if (gpuUs > g_gpuMaxUs.load(std::memory_order_relaxed)) g_gpuMaxUs.store(gpuUs, std::memory_order_relaxed);
    const int64_t doneUs = g_gpuPlan.CompleteIn(NowUs(), gpuUs);
    return doneUs > estimateUs ? doneUs : estimateUs;
}

// The replayed frames' tunables: the defaults, or the debug tweak overlay's copy.
ReplayLook CurrentReplayLook() {
#if BANISHED_TWEAK_OVERLAY
    return Ext::Tweak::ReplayValues();
#else
    return ReplayLook{};
#endif
}

// The display delay in System::Timer ticks.
int64_t DelayTicks() {
    const double spt = System::Timer::_secondsPerTick;
    if (spt <= 0.0) return 0;
    return static_cast<int64_t>(static_cast<double>(CurrentReplayLook().delayUs) * 1e-6 / spt + 0.5);
}

// weather_sun.cpp's UnpackColor (anonymous there), copied: one packed colour to
// {r, g, b, alpha} with each channel / 255.
inline float BitsF(uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }
inline Math::Vector4 UnpackColor(uint32_t c, float alpha) {
    const float k255 = BitsF(kRdata_14017222c);
    return Math::Vector4(static_cast<float>((c >> 16) & 0xFF) / k255,
                         static_cast<float>((c >> 8) & 0xFF) / k255,
                         static_cast<float>(c & 0xFF) / k255,
                         alpha);
}

// The BANISHED_FORCE_SNOW diagnostic, parsed once (GameUpdateLoop::Draw keeps
// its own copy of the same two statics).
bool ForceSnow(float* value) {
    static int   s_forceSnow = -1;
    static float s_snowVal   = 0.0f;
    if (s_forceSnow < 0) {
        const char* e = Opt().forceSnow;
        s_forceSnow = (e && e[0]) ? 1 : 0;
        if (s_forceSnow) s_snowVal = ClampedAtof(e);   // F-087: a double beyond float range
    }
    *value = s_snowVal;
    return s_forceSnow != 0;
}

// ===========================================================================
// The faithful tail: MainLoop::Frame's two statements, as the seam replaced them.
// ===========================================================================
void FaithfulTail(::Engine::MainLoop& loop, float alpha, float time) {
    Video::Context* context = loop._context;
    context->_time.x = time;
    context->_time.y = 0.0f;
    context->_time.z = 0.0f;
    context->_time.w = 0.0f;
    context->_dirty |= RtVideo::kDirtyGlobalConstants;   // the bit beside `_time`
    loop.Draw(alpha);
}

// ===========================================================================
// Fixes 4 and 5: the RenderPipeIdem shadow on a frame that skips the writes.
// ===========================================================================

// UpdateCamera writes the camera's frustum (+0x00..+0x60, SetFrustum's 0x60 + 1
// bytes) and its projection (+0x94..+0xd3). Run the real call, compare, put
// the bytes back: a COMPPROF=4 run draws exactly what a COMPPROF=0 run draws.
// RENDERPIPE-1: called by the Driver AFTER the join (Host::AfterJoin), so the
// render thread -- whose tools read the live camera -- is idle while the real
// camera's bytes are written and restored. Nothing between the main half and
// the join writes UpdateCamera's inputs (the camera transform and the back
// buffer are written in steps and at resize frames, neither of which pipelines).
void IdemCamera(PlayerController& pc) {
    Graphics::Camera& cam = pc.camera;
    Graphics::Camera saved(cam);   // retail's partial copy ctor (Camera.h) ...
    saved = cam;                   // ... then the trivial assignment copies every byte
    pc.UpdateCamera(kRdata_1401721dc, kRdata_140172174, BetterCamera::FrameFarPlane(kRdata_140172240));
    bool same = cam._frustum.isOrthographic == saved._frustum.isOrthographic;
    for (int i = 0; i < 6 && same; ++i) {
        const Math::Vector4& a = cam._frustum.planes[i];
        const Math::Vector4& b = saved._frustum.planes[i];
        same = Bits(a.x) == Bits(b.x) && Bits(a.y) == Bits(b.y) &&
               Bits(a.z) == Bits(b.z) && Bits(a.w) == Bits(b.w);
    }
    for (int i = 0; i < 16 && same; ++i) same = Bits(cam._projection.m[i]) == Bits(saved._projection.m[i]);
    cam = saved;
    StressHarness_Verify("RenderPipeIdem", same, 2);   // detail 2 = the camera
}

// ===========================================================================
// The main half of frame N+1: GameUpdateLoop::Draw steps 1-6 and pass 1, with
// steps 2 / 5's context writes and steps 8-12's inputs recorded into `p`.
// A COPY of gameupdateloop.cpp's Draw (the faithful body is untouched).
// ===========================================================================
void MainHalf(::Engine::MainLoop& loop, GameUpdateLoop& g, Graphics::Renderer& r, float alpha,
              bool renderIdle, bool verify, Packet& p) {
    // The in-game frame cap (GameUpdateLoop::Draw's first statement) is the caller's: EngineHost::FrameCap.
    StressHarness_DrawBegin();   // [STRESS] render-frame period + the Draw bracket

    // Step 1: pause -> alpha 1.0 (no interpolation).
    const bool paused = g.m_userInterface->PausesGame();
    const bool entityUIPaused = g.m_toolManager->paused;
    if (paused || entityUIPaused) alpha = kRdata_14017214c;
    p.alpha = alpha;
    p.alphaFixed = paused || entityUIPaused;   // SMOOTHREPLAY: a paused frame keeps its alpha (display_clock.h)

    // Step 2: SetTime's game time. The emit adds the frame time (it reads
    // MainLoop::_frameUpdateTime, which the previous emit wrote, as retail's
    // SetTime reads the previous Draw's).
    p.gameTimeTicks = g.m_gameTime;
    p.seasonStamp = 0.0f;   // NATURAL_GROWTH.md: ext.better_trees' day of the year (Draw step 2's seam)
    if (Ext::BetterTrees::NaturalGrowthOn() && g.m_dayCounter != nullptr)
        p.seasonStamp = Ext::BetterTrees::SeasonStamp(g.m_dayCounter->yearTime.AsSeconds());
    Ext::BetterTrees::LeavesFrame(g);   // NATURAL_GROWTH.md §7: the falling leaves (Draw step 2's seam)
    Ext::LeafLod::Frame(g);             // LEAF_LOD.md: the level for this frame's zoom (Draw step 2's seam)

    // Step 3 (PaintTerrain) never reaches here: PlanTail runs that frame unpipelined.

    // Step 4: the camera. Fix 5: only while nothing is pending (the render
    // thread joined). A skipping frame's RenderPipeIdem camera check runs after
    // the join (Host::AfterJoin -> IdemCamera).
    if (renderIdle) {
        // ext.better_camera's far plane, as GameUpdateLoop::Draw step 4 passes it.
        g.m_playerController->UpdateCamera(kRdata_1401721dc, kRdata_140172174,
                                           BetterCamera::FrameFarPlane(kRdata_140172240));
    }

    // Step 5: Weather::DrawUpdate (weather_sun.cpp), split. The context half
    // (the four floats, the fog) is recorded (fix 3); the sun half runs only
    // while nothing is held (fix 4).
    {
        WeatherSimulation* const w = g.m_weather;
        EnvironmentDescription::WeatherEntry setting;
        w->BlendLighting(&setting);
        p.weather[0] = w->terrainWeatherParams.x;
        p.weather[1] = w->terrainWeatherParams.y;
        p.weather[2] = w->terrainWeatherParams.z;
        p.weather[3] = w->terrainWeatherParams.w;
        p.fogNear = setting.fogNear;
        p.fogFar  = setting.fogFar;
        const Math::Vector4 fog = UnpackColor(setting.fogColor, setting.fogMax);
        p.fogColor[0] = fog.x; p.fogColor[1] = fog.y; p.fogColor[2] = fog.z; p.fogColor[3] = fog.w;

        const Math::Vector4 ambient = UnpackColor(setting.ambientColor, 1.0f);
        const Math::Vector4 light   = UnpackColor(setting.lightColor, 1.0f);
        const Math::Scalar heading(setting.sunHeading);
        const Math::Scalar pitch(-setting.sunPitch);
        const Math::Vector3 dir = Math::Vector3::FromYawPitch(heading, pitch);
        Graphics::SunLight* const sun = GameUpdateLoop::_singleton->m_sunLight;
        if (renderIdle) {
            sun->Set(dir, light, ambient);
        } else if (verify) {
            const bool same =
                Bits(sun->_direction.x) == Bits(dir.x) && Bits(sun->_direction.y) == Bits(dir.y) &&
                Bits(sun->_direction.z) == Bits(dir.z) &&
                Bits(sun->_sun.x) == Bits(light.x) && Bits(sun->_sun.y) == Bits(light.y) &&
                Bits(sun->_sun.z) == Bits(light.z) && Bits(sun->_sun.w) == Bits(light.w) &&
                Bits(sun->_ambient.x) == Bits(ambient.x) && Bits(sun->_ambient.y) == Bits(ambient.y) &&
                Bits(sun->_ambient.z) == Bits(ambient.z) && Bits(sun->_ambient.w) == Bits(ambient.w);
            StressHarness_Verify("RenderPipeIdem", same, 1);   // detail 1 = the sun
        }
        p.forceSnow = ForceSnow(&p.snow);
    }

    // Step 6: the shader detail, on the instance about to run pass 1 (fix 1).
    {
        uint32_t shadowMode = 0;
        if (::Video::Configuration::_singleton)
            shadowMode = ::Video::Configuration::_singleton->shaderDetail;   // +0x30
        r._shaderDetail = static_cast<int32_t>(shadowMode);
        p.shaderDetail  = static_cast<int32_t>(shadowMode);
    }
    SceneWatch_LodCensus(g.m_graphicsScene, &g.m_playerController->camera, 0);   // [diag]

    // Step 7, pass 1 (passes.cpp), with the main-owned frame index (fix 2).
    Pass1(r, loop._context->_defaultRenderBuffer, alpha, p.frameIndex, *g.m_graphicsScene,
          g.m_playerController->camera);
    p.shadowHeld = Graphics::SunLight::ExtTakeShadowHeld();   // ext.staggered_passes (packet.h)
    SceneWatch_DrawItemCensus(&r);   // [diag]

    // Step 8: SaveLoad::Draw's receiver and material.
    p.saveLoad   = g.m_saveLoad;
    p.uiMaterial = g.m_uiMaterial;
    // Step 10: the UI camera matrices, as values.
    {
        const Graphics::Camera* camera = &g.m_playerController->camera;
        const Math::Transform3 transform3 = camera->_cameraToWorld;
        const Math::Matrix viewMatrix = transform3.AsMatrix();
        const Math::Matrix projMatrix = camera->_projection;
        for (int i = 0; i < 16; ++i) {
            p.view[i] = viewMatrix.m[i];
            p.proj[i] = projMatrix.m[i];
        }
    }
    // Step 11 (the tool and its flag) is read by the emit, live: EngineOps::ToolDraw.
    // Step 12: which UI draw.
    p.sharpUi = Ext::Ext().sharp_ui;
    // Step 7's ext.ambient_occlusion arm (GameUpdateLoop::Draw), as a value for pass 2.
    p.aoOn = Ext::AmbientOcclusion::Enabled() && Ext::AmbientOcclusion::BuildFrame(*g.m_playerController, p.ao);
    // Step 7's ground draw arm (GameUpdateLoop::Draw, MAPOVERLAYS), as a value for pass 2.
    p.groundDraw = Ext::GroundDraw();
    // Step 7's scene draw arm (GameUpdateLoop::Draw, DOF.md), as a value for pass 2.
    p.sceneDraw = Ext::SceneDraw();

    StressHarness_PipeMainEnd();   // [STRESS] draw main ms
}

// ===========================================================================
// The emit: packet.h's Emit over the engine.
// ===========================================================================
struct EngineOps {
    ::Engine::MainLoop& loop;
    Video::Context*     ctx;
    Handoff*            handoff;           // non-null: the render thread (Finish split, the fence released)
    int64_t             frameStartTicks;   // MainLoop::_frameStartTicks for FrameUpdateTime
    bool                check  = false;    // COMPPROF=4: hash the frame at the release
    bool                failed = false;
    int32_t             hr     = 0;        // threaded: FinishPresent's result (0 = presented)
    uint64_t            post   = 0;        // the RenderPipe shadow's hash at the release
    // SMOOTHREPLAY
    bool                clocked    = false;   // this packet is drawn at the display clock's alpha
    float               shownAlpha = 0.0f;    // the alpha of the pass 2 drawn last
    int32_t             replayHr   = 0;       // a replayed frame's failed Present (the device is lost)
    bool                saveLoadDrew = false; // this frame's save-load screen drew (the record is not replayable)
    bool                toolDrew     = false; // this frame's tool or ext.site_highlight drew
    bool                layerRecorded = false; // this frame's interface draw was recorded to its end

    void FrameTailTime(const Packet& p) {
        ctx->_time.x = p.frameTime;
        ctx->_time.y = 0.0f;
        ctx->_time.z = 0.0f;
        ctx->_time.w = 0.0f;
        ctx->_dirty |= RtVideo::kDirtyGlobalConstants;   // the bit beside `_time`
    }
    bool BeginCommands() {
        const bool begun = ctx->_contextData->BeginCommands();
        if (handoff != nullptr) handoff->NoteBegun();   // the governor: its waits before here are the GPU's / display's
        return begun;
    }
    void BeginFailed() {
        failed = true;
        // STEP_SNAPSHOT: the steps may have claimed this emit while its begin still waited (Device.h
        // _extBeginWaits): DrawFailed and the context's reset wait until they are over.
        if (handoff != nullptr && !handoff->PassGate()) {
            PinReadsOver();   // nothing is drawn: a step's free need not wait
            handoff->WaitGate();
        }
        loop._currentLoop->DrawFailed();
        Video::Context* c = loop._context;
        loop._contextDirty = 0;
        c->Reset();
    }
    void ClearResourcesIfDirty() {
        if (loop._contextDirty) {
            Video::Context* c = loop._context;
            loop._contextDirty = 0;
            c->ClearResources();
        }
    }
    void ViewportReconcile() {
        Video::Context* c = loop._context;
        const Video::RenderBuffer* rb = c->_defaultRenderBuffer;
        const int32_t w = rb->width;
        const int32_t h = rb->height;
        if (c->_viewport.x != 0 || c->_viewport.y != 0 ||
            c->_viewport.width != w || c->_viewport.height != h) {
            c->_dirty |= RtVideo::kDirtyViewport;
            c->_viewport.x = 0;
            c->_viewport.y = 0;
            c->_viewport.width  = w;
            c->_viewport.height = h;
        }
    }
    void PacketBegin() { StressHarness_PipePacketBegin(); }
    void RenderDocFrame() { RenderDocIntegration::OnFrame(); }
    // SMOOTHREPLAY: the display clock applies to a packet with frozen copies on the render thread,
    // not paused, while the replay is asked for. Every such packet is drawn at the clock's alpha,
    // replayed or not, so the motion keeps one pace. Read here, after BeginCommands (the display's
    // pace is behind it), and used by SetTime and pass 2 alike. COMPPROF=4 checks the packet's own
    // alpha (RenderPipeFrame, the frame hashes): the clock is off under it.
    void SetTime(const Packet& p) {
        clocked = handoff != nullptr && p.replay && p.overlap && !p.alphaFixed && p.stepTicks > 0 &&
                  g_verifyOn == 0;
        shownAlpha = clocked ? ClockAlpha(p) : p.alpha;
        SetTimeAt(p, shownAlpha);
    }
    float ClockAlpha(const Packet& p) {
        return DisplayAlpha(p.alpha, p.frameStartTicks, p.stepTicks, DelayTicks(),
                            System::Timer::CurrentTimeTicks());
    }
    void SetTimeAt(const Packet& p, float alpha) {
        ::Engine::MainLoop* engine = ::Engine::MainLoop::_singleton;
        System::Time gameTime;        gameTime._ticks = p.gameTimeTicks;
        System::Time engineFrameTime; engineFrameTime._ticks = engine->_frameUpdateTime;
        const float gameSeconds  = gameTime.AsSeconds();
        const float frameSeconds = engineFrameTime.AsSeconds();
        ctx->SetTime(gameSeconds + frameSeconds * alpha);
        if (p.seasonStamp > 0.0f) ctx->_time.y = p.seasonStamp;   // NATURAL_GROWTH.md (GameUpdateLoop::Draw step 2)
    }
    void WeatherContext(const Packet& p) {
        ctx->_userPosition.x = p.weather[0];
        ctx->_userPosition.y = p.weather[1];
        ctx->_userPosition.z = p.weather[2];
        ctx->_userPosition.w = p.weather[3];
        ctx->_pixelConstantStaging.pixel[4].x = p.weather[0];
        ctx->_pixelConstantStaging.pixel[4].y = p.weather[1];
        ctx->_pixelConstantStaging.pixel[4].z = p.weather[2];
        ctx->_pixelConstantStaging.pixel[4].w = p.weather[3];
        ctx->_dirty |= RtVideo::kDirtyGlobalConstants | RtVideo::kDirtyPixelConstants;   // as Weather's
        ctx->SetFog(p.fogNear, p.fogFar,
                    Math::Vector4(p.fogColor[0], p.fogColor[1], p.fogColor[2], p.fogColor[3]));
    }
    void ForceSnow(const Packet& p) {
        if (p.forceSnow) {
            ctx->_userPosition.x = p.snow;
            ctx->_pixelConstantStaging.pixel[4].x = p.snow;
        }
    }
    void Pass2(const Packet& p) {
        if (g_verifyOn) {
            // RenderPipeFrame: what pass 2 sees equals the sequential order's.
            const Graphics::Renderer& r = *p.renderer;
            const bool same = r._frameIndex == ctx->_frameIndex && r._frameIndex == p.modelIndex &&
                              Bits(r._alphaT) == Bits(p.alpha) &&
                              r._sceneGroups._size > 0 &&
                              r._sceneGroups._data[0]._shaderDetail == p.shaderDetail;
            StressHarness_Verify("RenderPipeFrame", same,
                                 (static_cast<long long>(r._frameIndex) << 32) |
                                     static_cast<long long>(static_cast<uint32_t>(ctx->_frameIndex)));
        }
        if (clocked) p.renderer->_alphaT = shownAlpha;   // SMOOTHREPLAY: the display clock (the packet's own slot)
        Ext::RenderPipe::Pass2(*p.renderer, *ctx, p.aoOn ? &p.ao : nullptr, p.groundDraw, p.shadowHeld,
                               p.sceneDraw);
    }
    // P13_OVERLAP: when the next Frame's steps claimed the gate, wait until they are over, the
    // device lock dropped meanwhile (a step that uploads takes it: P13_OVERLAP 2.5).
    // SMOOTHREPLAY: before it parks, the replayed frames. False: one of them lost the device
    // (reported as Finish's would be, `hr`) or could not begin the next frame (retail's failed
    // BeginCommands, run once the steps are over); nothing is begun and the device lock is not held.
    // Not analysed (clang -Wthread-safety): it drops and re-takes the device lock BeginCommands took
    // for this job, a hold that spans calls (and threads) the analysis cannot follow.
    bool Gate(const Packet& p) NO_THREAD_SAFETY_ANALYSIS {
        if (handoff == nullptr || !p.overlap || handoff->PassGate()) {
            PinReadsOver();   // P13_OVERLAP 2.8: pass 2 drew the pinned EdgeMeshes; a step may free them now
            return true;
        }
        Video::Device* const device = ctx->_device;
        bool begun = true;
        if (clocked) {
            g_replay.claims.fetch_add(1, std::memory_order_relaxed);
            if (UiLayerReady(p.game))
                begun = Replays(p);
            else
                g_replay.noLayer.fetch_add(1, std::memory_order_relaxed);
        }
        PinReadsOver();   // the last pass 2 is drawn
        if (begun) device->Unlock();
        handoff->WaitGate();
        if (replayHr != 0) {
            hr = replayHr;
            return false;
        }
        if (!begun) {
            BeginFailed();
            return false;
        }
        device->Lock();
        return true;
    }
    // The replayed frames (the banner above ReplayCounters). In with a frame begun, pass 2 drawn and
    // the device lock held; true: out the same way. False: no frame is begun and the lock is not held.
    // The frame index is not advanced (fix 2 counts packets) and _frameUpdateTime is the real frame's.
    bool Replays(const Packet& p) NO_THREAD_SAFETY_ANALYSIS {
        Video::Device* const device = ctx->_device;
        int64_t estimateUs = g_replayEstimateUs;
        // A step's free of a pinned EdgeMesh waits for pass 2's reads (resource_pin.h): no more of them.
        while (handoff->ReplayFits(ReplayNeedUs(estimateUs)) && !PinFreeWaiting()) {
            // A step asked for a resize: the next begin would refuse (Device::_extReplayBegin).
            if (device->settingsChanged != 0) return true;
            // A step waits for the device lock this loop holds almost without a gap (an unfair
            // critical section, Device::_extLockWaiters): the gate's wait drops it, as before the
            // replayed frames. No more of them for these steps: a step that locked once locks again.
            if (g_lockWaiters.load(std::memory_order_relaxed) != 0) {
                g_replay.yielded.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
            const int64_t t0 = NowUs();
            // The last real frame's interface over the world. False: a step freed a material the
            // record names (ui_layer.cpp); this frame stays as it is for the real interface draw.
            if (!UiLayerDraw(*ctx)) return true;
            ctx->_contextData->EndCommands();
            const int32_t r = FinishPresent(*ctx);   // Present + Unlock
            if (r != 0) {
                replayHr = r;
                g_replay.stopped.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            NotePresented();
            if (g_replay.frames.fetch_add(1, std::memory_order_relaxed) == 0 && !g_replaySaid) {
                g_replaySaid = true;   // once a run: the row's replay is doing something
                std::fprintf(stderr, "[RenderPipe] replayed frames on (display delay %d us)\n",
                             CurrentReplayLook().delayUs);
                std::fflush(stderr);
            }
            Video::Device::_extReplayBegin = true;
            const bool begun = ctx->_contextData->BeginCommands();
            Video::Device::_extReplayBegin = false;
            if (!begun) {
                g_replay.stopped.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            shownAlpha = ClockAlpha(p);
            p.renderer->_alphaT = shownAlpha;
            ViewportReconcile();
            FrameTailTime(p);
            SetTimeAt(p, shownAlpha);
            WeatherContext(p);
            ForceSnow(p);
            Ext::RenderPipe::Pass2(*p.renderer, *ctx, p.aoOn ? &p.ao : nullptr, p.groundDraw, p.shadowHeld,
                                   p.sceneDraw);
            estimateUs = (estimateUs * 3 + (NowUs() - t0)) / 4;
            g_replayEstimateUs = estimateUs;
        }
        return true;
    }
    // SMOOTHREPLAY: the save-load and interface draws are recorded on the render thread (ui_layer.h);
    // so are the overlay streams of the tool and of ext.site_highlight (ToolDraw). A frame whose save-load screen drew leaves no usable record.
    void SaveLoadDraw(const Packet& p) {
        if (handoff != nullptr && p.replay) UiLayerBegin();
        if (p.saveLoad != nullptr)
            p.saveLoad->Draw(*ctx, Object::ExternalPtr<Graphics::Material>(p.uiMaterial));
        if (handoff != nullptr && p.replay) saveLoadDrew = UiLayerTakeSaveLoad();
    }
    void SetCamera(const Packet& p) {
        Math::Matrix viewMatrix;
        Math::Matrix projMatrix;
        for (int i = 0; i < 16; ++i) {
            viewMatrix.m[i] = p.view[i];
            projMatrix.m[i] = p.proj[i];
        }
        ctx->SetCamera(viewMatrix, projMatrix);
    }
    // Step 11, read live as P13_OVERLAP.md 2.1 has E2 do: after claimed steps this runs after the next Frame's
    // steps, whose UI update may switch the tool and delete the one current at record time. A pointer carried
    // in the packet was then a dangling tool (a jump through a freed vtable on Android when the menu button
    // switched tools). Sequential, or with the fence, the steps have not run yet and live = record time.
    void ToolDraw(const Packet& p) {
        GameUpdateLoop& g     = *p.game;
        bool hasInput         = (g.m_userInterface->_mouseCaptured != 0);
        const bool pauseCheck = g.m_userInterface->PausesGame();
        Tool* tool            = g.m_toolManager->currentTool.Get();
        // ext.touch_pointer (P11B_POINTER.md §5): GameUpdateLoop::Draw's same seam, a pressed dialog keeps the ghost.
        if (hasInput && Ext::Ext().touch_pointer && Ext::TouchPointer::ToolAimHeld(tool))
            hasInput = false;
        const char toolFlag = (hasInput || pauseCheck) ? 1 : 0;
        // SMOOTHREPLAY: the overlay streams (ext.site_highlight's, the tool's) are recorded between the save-load
        // screen's batches and the interface's (ui_layer.h). A draw submitted here that was not such a stream leaves the
        // frame's record unusable, as before the overlay was recorded.
        const bool record = handoff != nullptr && p.replay;
        const int32_t drawsBefore = ctx->_drawsSubmitted;
        if (record) UiLayerToolBegin(p.view, p.proj);
        // SITEHIGHLIGHT.md: as GameUpdateLoop::Draw step 11, but seen through the camera pass 1 gathered this packet
        // with (its first scene entry, the main view): after claimed steps the live one is a Frame ahead.
        const Graphics::Camera& camera = p.renderer->_sceneGroups._data[0]._camera;
        Ext::SiteHighlight::Draw(*ctx, camera);
        if (tool != nullptr) tool->Draw(ctx, toolFlag);
        const int32_t recorded = record ? UiLayerToolEnd() : 0;
        toolDrew = ctx->_drawsSubmitted - drawsBefore != recorded;
        if (recorded > 0 && !toolDrew) g_replay.tool.fetch_add(1, std::memory_order_relaxed);
    }
    void UIDraw(const Packet& p) {
        if (p.sharpUi)
            Ext::SharpUI::Draw(*p.game->m_userInterface, *ctx);
        else
            p.game->m_userInterface->Draw(*ctx);
        if (handoff != nullptr && p.replay) {
            UiLayerEnd(*ctx, p.game, !saveLoadDrew && !toolDrew);
            layerRecorded = true;
        }
    }
    void PacketEnd() { StressHarness_PipePacketEnd(); }
    void PostDraw() {
        for (int32_t i = 0; i < loop._postDraw._size; ++i) {
            ::Engine::MainLoop::PostDrawCallback e = loop._postDraw._data[i];
            e._func(*loop._context, e._context);
        }
    }
    // RENDERPIPE_FENCE: the last read of the packet's Renderer and sun (the
    // RenderPipe shadow's post hash), then the fence lets the steps run. Nothing
    // below reads sim, scene, UI or Renderer state.
    void Released(const Packet& p) {
        if (check) post = HashFrame(*p.renderer, p.game->m_sunLight);
        if (handoff != nullptr) handoff->Release();
    }
    void EndCommands() { loop._context->_contextData->EndCommands(); }
    void FrameUpdateTime() {
        // Retail: Now - MainLoop::_frameStartTicks. The start is handed in by
        // Host::Emit: the main thread rewrites the live field at every Frame
        // start, which the render thread must not read.
        if (::Engine::MainLoop* gm = ::Engine::MainLoop::_singleton)
            gm->_frameUpdateTime = System::Timer::CurrentTimeTicks() - frameStartTicks;
    }
    void IncFrameIndex() { ++ctx->_frameIndex; }
    void Finish() {
        if (handoff != nullptr) {
            hr = FinishPresent(*ctx);          // Present + Unlock; a loss is only reported
            NotePresented();                   // SMOOTHREPLAY: the replayed frames' GPU plan
        } else {
            ctx->_contextData->Finish();       // the faithful slot: Present + the inline recovery
        }
    }
};

// ===========================================================================
// The Driver's Host (pipe_driver.h) over the engine.
// ===========================================================================
// P13_OVERLAP: the snapshot's share of the [Stress::pipe] window (main thread).
struct SnapshotCounters {
    uint64_t built   = 0;
    uint64_t refused = 0;
    uint64_t us      = 0;
    uint64_t bytes   = 0;
    uint64_t copies  = 0;   // issue #253: geometries copied
    uint64_t items   = 0;   //   draw items walked
    uint64_t reused  = 0;   //   of which at a geometry already copied
    uint64_t kept    = 0;   //   of which at the live object (WorldGeometry modes)
};
SnapshotCounters g_snapshot;
Handoff*         g_handoff = nullptr;   // non-null: the render thread is up

// Video::Device::_extBeginWaits while the render thread is up: the emit's BeginCommands only waits
// for the GPU or the display from here. A main-thread begin (a faithful frame) runs with no job.
void NoteBeginWaits() {
    if (g_handoff != nullptr && g_handoff->Busy()) g_handoff->NoteBeginWaits();
}

// Video::Device::_extFrameNeeded while the render thread is up: the main thread, inside a step, is about
// to wait until the open frame is presented. The step is stopped there, so the parked emit may go on.
void FrameNeeded() {
    if (g_handoff != nullptr) g_handoff->OpenGate();
}

// The first refusals, by reason, once each (a type name or a rule).
void NoteRefusal(const char* why) {
    static const char* s_said[8] = {};
    for (const char*& said : s_said) {
        if (said == why) return;
        if (said == nullptr) {
            said = why;
            std::fprintf(stderr, "[RenderPipe] snapshot refused (%s): the packet keeps the fence\n",
                         why != nullptr ? why : "?");
            std::fflush(stderr);
            return;
        }
    }
}

struct EngineHost {
    // Written only while nothing is in flight (the first Hook call after install).
    ::Engine::MainLoop* loop = nullptr;
    // The main-thread side of one tail (never read by the render thread).
    GameUpdateLoop* game   = nullptr;
    float           alpha  = 0.0f;
    float           time   = 0.0f;
    bool            verify = false;

    int32_t ContextFrameIndex() { return loop->_context->_frameIndex; }

    // STEP_SNAPSHOT: how long until MainLoop::Frame's accumulator reaches one fixed step, from now
    // (us; <= 0: overdue). Frame adds the time since its start (_startTicks) to the accumulator at
    // the next Frame's top; both are in System::Timer ticks (one epoch, mainloop_run.cpp).
    int64_t StepDueUs() {
        const int64_t sinceTicks = System::Timer::CurrentTimeTicks() - loop->_startTicks;
        const int64_t dueTicks = loop->_deltaTime._ticks - (loop->_accumulator + sinceTicks);
        return static_cast<int64_t>(static_cast<double>(dueTicks) * System::Timer::_secondsPerTick * 1e6);
    }

    void MainHalf(Packet& next, const TailPlan& plan) {
        GameUpdateLoop& g = *game;
        Graphics::Renderer* const r = SlotRenderer(g, next.slot);
        next.game            = &g;
        next.renderer        = r;
        next.frameTime       = time;
        next.frameStartTicks = loop->_frameStartTicks;   // this Frame's start (threaded FrameUpdateTime)
        next.stepTicks       = loop->_deltaTime._ticks;  // SMOOTHREPLAY: the display clock's unit
        // The sequential split emits this packet in the next Frame: the cap sleeps before the main
        // half, as retail's Draw order has it. Threaded: FrameCap and FrameRest.
        if (g_handoff == nullptr) FrameLimiter::TickInGame();
        Ext::RenderPipe::MainHalf(*loop, g, *r, alpha, plan.renderIdle, verify, next);
        if (verify) {
            next.hash   = HashFrame(*r, g.m_sunLight);
            next.hashed = true;
        }
        if (g_handoff != nullptr && next.snapshot) Freeze(next, *r, g);   // the governor asked (pipe_driver.h)
    }

    // P13_OVERLAP: the packet's items at frozen copies (snapshot.h), when every one is covered.
    void Freeze(Packet& next, Graphics::Renderer& r, GameUpdateLoop& g) {
        const uint64_t live = verify ? HashFrame(r, g.m_sunLight, false) : 0;
        const int64_t t0 = NowUs();
        const SnapshotResult s = BuildSnapshot(next.slot, r, Ext::Ext().terrain_edit, verify);
        const int64_t us = NowUs() - t0;
        g_snapshot.us += static_cast<uint64_t>(us);
        // Issue #253: the lean builder against the reference one, on the same items.
        if (s.checked) StressHarness_Verify("RenderPipeSnapshotLean", s.mismatch == 0, static_cast<long long>(s.mismatch));
        if (!s.ok) {
            ++g_snapshot.refused;
            NoteRefusal(s.refused);
            next.copyUs = us;   // STEP_SNAPSHOT: a refused copy cost the main thread too (overlap stays false)
            return;
        }
        ++g_snapshot.built;
        g_snapshot.bytes += s.bytes;
        g_snapshot.copies += s.geometries;
        g_snapshot.items  += s.items;
        g_snapshot.reused += s.reused;
        g_snapshot.kept   += s.kept;
        next.overlap = true;
        next.copyUs  = us;
        if (verify) {
            // RenderPipeCopy: the copies hold what the live objects held; the shadow's later
            // hashes (the emit's pre / post) are of the copies.
            const uint64_t copied = HashFrame(r, g.m_sunLight, false);
            StressHarness_Verify("RenderPipeCopy", copied == live, static_cast<long long>(s.geometries));
            next.hash = HashFrame(r, g.m_sunLight);
        }
    }

    // The EMITTING thread: the render thread (handoff non-null) or the main thread.
    EmitResult Emit(const Packet& p, Handoff* handoff) {
        const bool threaded = handoff != nullptr;
        EmitResult res;
        Video::Context* const ctx = loop->_context;   // only the main thread's recovery replaces it, at a join
        const bool check = g_verifyOn != 0 && p.hashed;
        const uint64_t pre = check ? HashFrame(*p.renderer, p.game->m_sunLight) : 0;

        // Sequential: RENDERPIPE-0's FrameUpdateTime, the live start of the Frame
        // whose tail emits (no other thread writes it).
        const int64_t start = threaded ? p.frameStartTicks : loop->_frameStartTicks;

        StressHarness_PipeEmitBegin();
        EngineOps ops{ *loop, ctx, handoff, start };
        ops.check = check;
        // The render thread's frame work for its performance hint session (a no-op off Android).
        if (threaded) Platform::PerfHint::WorkBegin(Platform::PerfHint::Role::Render);
        Ext::RenderPipe::Emit(ops, p);
        PinReadsOver();   // P13_OVERLAP 2.8: an emit that never reached its gate (a failed BeginCommands)
        // SMOOTHREPLAY: only the frame drawn last may be replayed; an emit that recorded none drops it.
        if (!ops.layerRecorded) UiLayerDrop();
        if (threaded) Platform::PerfHint::WorkEnd(Platform::PerfHint::Role::Render);
        StressHarness_PipeEmitEnd();
        int64_t gpuUs = 0;
        if (threaded && GpuFrameUs(&gpuUs) && gpuUs > 0) {   // OVERLAP: the last completed frame's
            g_tlGpuUs.fetch_add(static_cast<uint64_t>(gpuUs), std::memory_order_relaxed);
            g_tlGpuN.fetch_add(1, std::memory_order_relaxed);
        }

        res.failed = ops.failed;
        if (threaded) {
            res.lost    = !ops.failed && ops.hr != 0;
            res.recover = res.lost;
            res.hr      = ops.hr;
        } else {
            res.lost = loop->_context != ctx;   // the faithful Finish recovered inline
        }
        if (check) {
            const bool kept = !res.failed && !res.lost;
            const uint64_t post = kept ? ops.post : p.hash;   // hashed at the release (EngineOps::Released)
            const bool same = pre == p.hash && post == p.hash;
            StressHarness_Verify("RenderPipe", same, (pre != p.hash ? 1 : 0) | (post != p.hash ? 2 : 0));
        }
        return res;
    }

    // Main thread, render thread idle: Finish's recovery half, where retail runs it.
    void Recover(const EmitResult& r) {
        Video::Device& device = *loop->_context->_device;
        std::fprintf(stderr, "[RenderPipe] device lost in the render thread's Present (hr=0x%08x): "
                             "recovery on the main thread, the gathered packet discarded\n",
                     static_cast<unsigned>(r.hr));
        std::fflush(stderr);
        FinishRecover(device, r.hr);
    }

    void AfterJoin(const Packet& next) {
        if (verify) IdemCamera(*next.game->m_playerController);
    }

    // P13_OVERLAP: the pose seam answers for frozen copies only while a packet that has them
    // is in flight; null otherwise, so the sim's pose lookups run retail's code alone. Written
    // here with the render thread idle; the publish orders it before the emit's reads.
    void BeforePublish(const Packet& next) {
        Graphics::MeshInstance::_extInstancedState = next.overlap ? &FrozenInstancedState : nullptr;
        PublishPins(next.overlap, next.slot);   // P13_OVERLAP 2.8: its snapshot's EdgeMeshes go in flight
    }

    // Threaded: the in-game frame cap (src/app/frame_limiter.h), once per Frame as
    // GameUpdateLoop::Draw's, but after the main half; and at the end of the Frame the part of the
    // next one's wait that the next one does not need for its work: it reads the clock after that.
    int64_t FrameCap() {
        FrameLimiter::TickInGame();
        return FrameLimiter::LastWaitUs();
    }
    int64_t FrameRest(int64_t leadUs) { return FrameLimiter::RestBeforeTick(leadUs); }

    // Threaded, main thread: a sleep finer than the scheduler's tick (early_wait.h). The timer lives
    // for the process, as the frame limiter's. A message the render thread sends meanwhile (handoff.h,
    // SENT MESSAGES) waits for the end of the sleep, less than a period.
    int64_t Rest(int64_t us) {
        static const Platform::WaitTimerHandle timer = Platform::WaitTimerCreate();
        const int64_t t0 = NowUs();
        if (timer == nullptr || !Platform::WaitTimerSleep(timer, us * 10)) return 0;
        return NowUs() - t0;
    }

    void OverlapSwitch(const OverlapGovernor& gov) {
        std::fprintf(stderr, "[RenderPipe] overlap %s: removable fence wait %lld us a frame, idle %lld us "
                             "(%lld without the copies), copy %lld us\n",
                     gov.On() ? "on" : "off", static_cast<long long>(gov.RemovableUs()),
                     static_cast<long long>(gov.IdleUs()), static_cast<long long>(gov.IdleWithout()),
                     static_cast<long long>(gov.CopyUs()));
        std::fflush(stderr);
    }

    void FaithfulTail() {
        UiLayerDrop();   // SMOOTHREPLAY: the render thread is idle; this frame's interface is not recorded
        Ext::RenderPipe::FaithfulTail(*loop, alpha, time);
    }
};

EngineHost          g_host;
Driver<EngineHost>  g_driver;

// The render thread: System::Thread's Start / park protocol (as path_workers'
// PoolThread); Run is the Driver's worker loop, which parks on the Handoff
// between packets and returns at Stop. The base destructor then signals its
// stop event and joins. NORMAL priority (System::Thread's ctor sets it).
class RenderThread final : public System::Thread {
public:
    // The emit runs UI / tool / save-load draws that ran on the main thread's
    // stack; give it a main-thread-sized stack, not the pool's 64 KB.
    RenderThread() : System::Thread(0x100000) {}
    ~RenderThread() = default;
    // P12: the thread's performance hint session lives as long as the thread (platform_perf_hint.h).
    void Run() override {
        Platform::PerfHint::AttachThread(Platform::PerfHint::Role::Render);
        g_driver.WorkerLoop(g_host);
        Platform::PerfHint::DetachThread(Platform::PerfHint::Role::Render);
    }
};
RenderThread* g_thread = nullptr;

TailInputs Inputs(::Engine::MainLoop& loop, GameUpdateLoop* g) {
    TailInputs in;
    in.want     = Ext::Ext().render_pipe;
    in.gameLoop = g != nullptr && loop._currentLoop == g && g->m_game != nullptr;
    in.quitting = loop._quit != 0;
    in.settingsChanged = loop._context->_device->settingsChanged != 0;
    if (in.gameLoop) {
        in.paintTerrain = g->m_imageCapture->terrainImage == nullptr;
        in.screenshot   = g->m_quickSavePressed != 0 || g->m_quickLoadPressed != 0;
    }
    // Ext::EyeCamera::Active() reads the game loop's tool manager and UI: only inside the built
    // game (2026-10-14: called from the menu loop at boot, it crashed every
    // eye_camera + render_pipe run; the menu loop is never pipelined anyway).
    in.eyeCamera = in.gameLoop && Ext::Ext().eye_camera && Ext::EyeCamera::Active();
    const char* cap = Opt().captureIngame;   // BANISHED_CAPTURE_INGAME counts sequential frames
    in.diagnostic = cap != nullptr && cap[0] != '\0';
    in.replay = Ext::Ext().render_pipe_replay;   // SMOOTHREPLAY: the row's replayed frames
    return in;
}

// The render thread is idle and joined (every caller drained first).
void StopThread() {
    if (g_thread == nullptr) return;
    g_handoff->Stop();
    delete g_thread;            // the base destructor joins it
    g_thread = nullptr;
    g_driver.Attach(nullptr);
    delete g_handoff;
    g_handoff = nullptr;
    std::fprintf(stderr, "[RenderPipe] render thread joined\n");
    std::fflush(stderr);
}

void Uninstall() {
    ::Engine::MainLoop::_extFrame = nullptr;
    StopThread();
    RemovePin();   // P13_OVERLAP 2.8: ~EdgeMesh runs retail's body alone again
    UiLayerRemove(); // SMOOTHREPLAY: the render thread is joined; the record and its two seams are gone
    Video::Device::_extLockWaiters = nullptr;   // SMOOTHREPLAY: Device::Lock is retail's alone again
    Video::Device::_extBeginWaits = nullptr;    // STEP_SNAPSHOT
    Video::Device::_extFrameNeeded = nullptr;   // P13_OVERLAP: no gate any more
    Graphics::MeshInstance::_extInstancedState = nullptr;
    FreeSnapshots();
    delete g_second;
    g_second    = nullptr;
    g_installed = false;
    g_driver.Reset();
}

// The one function behind MainLoop::_extFrame.
void Hook(::Engine::MainLoop& loop, int32_t point, float alpha, float time) {
    if (g_host.loop != &loop) g_host.loop = &loop;   // once (nothing is in flight before the first tail)
    if (point == ::Engine::MainLoop::kExtBeforeSteps) {
        StressHarness_PipeSegBegin(0);   // HITCH_TAIL: the hitch rows' fence_ms
        g_driver.BeforeSteps(g_host);   // THE FENCE
        StressHarness_PipeSegEnd(0);
        return;
    }
    if (point == ::Engine::MainLoop::kExtBeforeTransition) {
        g_driver.BeforeTransition(g_host);   // P13_OVERLAP: nothing in flight while the loop ends
        UiLayerDrop();   // SMOOTHREPLAY: the loop the recorded interface was drawn for ends (render thread idle)
        return;
    }
    if (point == ::Engine::MainLoop::kExtBeforeActivate) {
        g_driver.BeforeActivate(g_host);   // review S-002 / S-010: nothing in flight while focus changes
        return;
    }
    GameUpdateLoop* const g = GameUpdateLoop::_singleton;
    g_host.game   = g;
    g_host.alpha  = alpha;
    g_host.time   = time;
    g_host.verify = g_verifyOn != 0;
    StressHarness_PipeSegBegin(1);   // HITCH_TAIL: the hitch rows' pipe_tail_ms
    const bool uninstall = g_driver.Tail(g_host, Inputs(loop, g));
    StressHarness_PipeSegEnd(1);
    if (uninstall) Uninstall();
}

}  // namespace

void Sync() {
    if (Ext::Ext().render_pipe && !g_installed) {
        if (g_second == nullptr) g_second = new Graphics::Renderer();
        g_driver.Reset();
        const int physical = Cpu::Get().physical;
        if (Cpu::RenderThread(physical)) {
            g_handoff = new Handoff();
            g_driver.Attach(g_handoff);
            g_thread = new RenderThread();
            g_thread->Start();
            InstallPin();   // P13_OVERLAP 2.8: only the render thread's emit overlaps a step
            UiLayerInstall();   // SMOOTHREPLAY: a material's free drops the recorded interface that names it
            Video::Device::_extLockWaiters = &g_lockWaiters;   // SMOOTHREPLAY: the replayed frames yield the device lock
            Video::Device::_extBeginWaits = &NoteBeginWaits;   // STEP_SNAPSHOT: the claimed steps start at the begin's wait
            Video::Device::_extFrameNeeded = &FrameNeeded;     // P13_OVERLAP: the trip to the background opens the gate
            std::fprintf(stderr, "[RenderPipe] render thread up (%d physical cores)\n", physical);
            std::fflush(stderr);
        } else {
            g_driver.Attach(nullptr);
            static bool s_said = false;
            if (!s_said) {
                s_said = true;
                std::fprintf(stderr, "[RenderPipe] %d physical cores: sequential split\n", physical);
                std::fflush(stderr);
            }
        }
        g_installed = true;
        ::Engine::MainLoop::_extFrame = &Hook;
    }
    // Off: Hook drains, stops the render thread and uninstalls at the next Frame
    // tail (PlanTail: want = false).
}

bool Installed() { return g_installed; }
bool Threaded() { return g_handoff != nullptr; }

void SettleBeforeStepWrite() {
    if (!g_installed || g_handoff == nullptr) return;
    g_driver.SettleOverlap(g_host);   // set only between BeforeSteps and the tail: g_host.loop is set
}

Counters TakeWindow() {
    Counters c = g_driver.TakeWindow();
    c.snapshots  = g_snapshot.built;
    c.refused    = g_snapshot.refused;
    c.snapshotUs = g_snapshot.us;
    c.snapshotKB = g_snapshot.bytes / 1024;
    c.snapshotCopies = g_snapshot.copies;
    c.snapshotItems  = g_snapshot.items;
    c.snapshotReused = g_snapshot.reused;
    c.snapshotKept   = g_snapshot.kept;
    {   // P13_OVERLAP 2.8: the resource pin's window
        const PinStats pin = TakePinStats();
        c.pinChecks   = pin.checks;
        c.pinWaits    = pin.waits;
        c.pinWaitUs   = pin.waitUs;
        c.pinMaxUs    = pin.maxUs;
        c.pinTimeouts = pin.timeouts;
    }
    g_snapshot = SnapshotCounters{};
    c.replayClaims  = g_replay.claims.exchange(0, std::memory_order_relaxed);
    c.replayFrames  = g_replay.frames.exchange(0, std::memory_order_relaxed);
    c.replayNoLayer = g_replay.noLayer.exchange(0, std::memory_order_relaxed);
    c.replayStopped = g_replay.stopped.exchange(0, std::memory_order_relaxed);
    c.replayYielded = g_replay.yielded.exchange(0, std::memory_order_relaxed);
    c.replayTool    = g_replay.tool.exchange(0, std::memory_order_relaxed);
    if (g_handoff == nullptr || !GpuFrameUs(&c.gpuFrameUs)) c.gpuFrameUs = -1;
    c.gpuFrameMaxUs = g_gpuMaxUs.exchange(-1, std::memory_order_relaxed);
    c.tlGpuUs = g_tlGpuUs.exchange(0, std::memory_order_relaxed);   // OVERLAP
    c.tlGpuN  = g_tlGpuN.exchange(0, std::memory_order_relaxed);
    return c;
}

}  // namespace RenderPipe
}  // namespace Ext
