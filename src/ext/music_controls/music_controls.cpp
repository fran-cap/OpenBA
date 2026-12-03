// ============================================================================
// src/ext/music_controls/music_controls.cpp -- NOT RETAIL. ext.music_controls (see music_controls.h)
// ============================================================================
// The game's music player picks a track when the one on its channel ends (MusicPlayer::Update in
// src/game/Game/unreg_lane5_musicplayer.cpp, retail 0x1400a40e0): it returns while IsEffectPlaying(effect),
// so ending the effect makes it pick the next track on the next frame, and a track played here by setting
// `effect` and `lastTrack` is looked after by the same code. The sound type of the music channel is 2 (the
// value the player passes, and the one the main menu pauses).

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "object/External.h"
#include "object/TypeInfo.h"
#include "system/Value.h"
#include "audio/Audio.h"
#include "audio/SoundEffect.h"
#include "audio/SoundBuffer.h"
#include "system/Timer.h"
#include "Game/GameUpdateLoop.h"
#include "Game/MusicList.h"
#include "Game/MusicPlayer.h"

#include "ext/music_controls/music_controls.h"
#include "ext/registry.h"

#include <cstdint>
#include <cstring>

namespace Ext {
namespace MusicControls {

namespace {

constexpr int32_t kMusicSoundType = 2;

// A pause made here, so that turning the row off can lift it. Cleared when the channel is seen running.
bool g_pausedHere = false;

// The game's audio scene, or null outside a game.
Audio::Scene* SceneOrNull() {
    const GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    return loop != nullptr ? loop->m_audioScene : nullptr;
}

// The music player and the tracks it plays from; null outside a game or when the track list did not load.
::MusicPlayer* PlayerOrNull() {
    const GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_musicPlayer == nullptr) return nullptr;
    ::MusicPlayer* player = loop->m_musicPlayer;
    return player->trackList != nullptr ? player : nullptr;
}

int TrackCount(const ::MusicPlayer* player) {
    return player->trackList->_entries._size;
}

// Where the track last played sits in the list, or -1.
int IndexOfLast(const ::MusicPlayer* player) {
    const MusicListTrack* tracks = player->trackList->_entries._data;
    const int count = TrackCount(player);
    if (tracks == nullptr || player->lastTrack == nullptr) return -1;
    for (int i = 0; i < count; ++i) {
        if (static_cast<Object::External*>(tracks[i].sound) == player->lastTrack) return i;
    }
    return -1;
}

// How long the track's effect has played: Scene::Update adds the frame time to its channel's startTime every
// frame the music channel is not paused (audio_scene_update.cpp), and a resumed effect starts again at that
// offset, so the field is the position in the track. 0 when the effect is not live.
float ElapsedOf(const Audio::Scene* scene, uint32_t handle) {
    if (!scene->IsEffectPlaying(handle)) return 0.0f;
    const uint32_t index = (handle >> Audio::Scene::kHandleIndexShift) & Audio::Scene::kChannelIndexMask;
    if (static_cast<int32_t>(index) >= scene->channels._size) return 0.0f;
    return scene->channels._data[index].startTime.AsSeconds();
}

// The track's length: from the xWMA seek table of its first sound (the last entry is the decoded bytes of the
// whole track) and that sound's format. 0 when any of it is missing.
float LengthOf(const Audio::SoundEffect* effect) {
    if (effect == nullptr || effect->_samples._size < 1) return 0.0f;
    const Audio::SoundEffect::Sample& sample = effect->_samples._data[0];
    if (sample.variants._size < 1) return 0.0f;
    const Audio::SoundBuffer* buffer = sample.variants._data[0].buffer.Get();
    if (buffer == nullptr) return 0.0f;
    const int32_t entries = buffer->GetWMALength() / 4;
    const uint32_t* table = static_cast<const uint32_t*>(buffer->GetWMAData());
    const unsigned char* format = static_cast<const unsigned char*>(buffer->Format());
    if (entries < 1 || table == nullptr || format == nullptr) return 0.0f;
    uint16_t channels = 0;
    uint32_t rate = 0;
    std::memcpy(&channels, format + 2, sizeof channels);   // WAVEFORMATEX nChannels
    std::memcpy(&rate, format + 4, sizeof rate);           // nSamplesPerSec
    return LengthSeconds(table[entries - 1], rate, channels);
}

}  // namespace

Now Current() {
    Now now = { 0, -1, Status::NoMusic, 0.0f, 0.0f };
    ::MusicPlayer* player = PlayerOrNull();
    Audio::Scene* scene = SceneOrNull();
    if (player == nullptr || scene == nullptr) return now;
    now.count = TrackCount(player);
    now.index = IndexOfLast(player);
    const bool paused = scene->IsPaused(kMusicSoundType);
    if (!paused) g_pausedHere = false;
    now.status = StatusOf(now.count, scene->IsEffectPlaying(player->effect), paused);
    now.elapsed = ElapsedOf(scene, player->effect);
    now.length = LengthOf(static_cast<const Audio::SoundEffect*>(player->lastTrack));
    return now;
}

bool Play(int index) {
    ::MusicPlayer* player = PlayerOrNull();
    Audio::Scene* scene = SceneOrNull();
    if (player == nullptr || scene == nullptr) return false;
    if (index < 0 || index >= TrackCount(player)) return false;
    const MusicListTrack& track = player->trackList->_entries._data[index];
    if (scene->IsPaused(kMusicSoundType)) scene->Pause(kMusicSoundType, false);
    g_pausedHere = false;
    if (scene->IsEffectPlaying(player->effect)) scene->StopEffect(player->effect);
    // The same call the game's own pick makes (MusicPlayer::Update): sound type 2 and a zero start time.
    System::Time zeroTime{0};
    player->effect = scene->PlayEffect(static_cast<Audio::SoundEffect*>(track.sound),
                                       static_cast<Audio::Scene::SoundType>(kMusicSoundType), zeroTime);
    player->lastTrack = track.sound;
    return true;
}

bool Seek(float seconds) {
    ::MusicPlayer* player = PlayerOrNull();
    Audio::Scene* scene = SceneOrNull();
    if (player == nullptr || scene == nullptr || player->lastTrack == nullptr) return false;
    const float length = LengthOf(static_cast<const Audio::SoundEffect*>(player->lastTrack));
    if (length <= 0.0f) return false;
    if (seconds < 0.0f) seconds = 0.0f;
    if (seconds > length - 1.0f) seconds = length > 1.0f ? length - 1.0f : 0.0f;
    if (scene->IsPaused(kMusicSoundType)) scene->Pause(kMusicSoundType, false);
    g_pausedHere = false;
    if (scene->IsEffectPlaying(player->effect)) scene->StopEffect(player->effect);
    // The start time is the offset the effect starts at (a resumed track starts there, and the channel counts
    // on from it, which is what Current() reads back as the elapsed time).
    System::Time at{System::Timer::SecondsToTicks(seconds)};
    player->effect = scene->PlayEffect(static_cast<Audio::SoundEffect*>(player->lastTrack),
                                       static_cast<Audio::Scene::SoundType>(kMusicSoundType), at);
    return true;
}

bool Step(int delta) {
    const ::MusicPlayer* player = PlayerOrNull();
    if (player == nullptr) return false;
    return Play(StepIndex(IndexOfLast(player), TrackCount(player), delta));
}

bool Shuffle() {
    ::MusicPlayer* player = PlayerOrNull();
    Audio::Scene* scene = SceneOrNull();
    if (player == nullptr || scene == nullptr) return false;
    if (scene->IsPaused(kMusicSoundType)) scene->Pause(kMusicSoundType, false);
    g_pausedHere = false;
    if (scene->IsEffectPlaying(player->effect)) scene->StopEffect(player->effect);
    return true;
}

void SetPaused(bool paused) {
    Audio::Scene* scene = SceneOrNull();
    if (scene == nullptr) return;
    scene->Pause(kMusicSoundType, paused);
    g_pausedHere = paused;
}

void Sync() {
    if (Ext().music_controls || !g_pausedHere) return;
    g_pausedHere = false;
    Audio::Scene* scene = SceneOrNull();
    if (scene != nullptr && scene->IsPaused(kMusicSoundType)) scene->Pause(kMusicSoundType, false);
}

}  // namespace MusicControls
}  // namespace Ext
