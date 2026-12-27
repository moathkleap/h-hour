#include "Audio.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using synth::Cue;
Audio* Audio::self_ = nullptr;

void Audio::open() {
    if (device_ || worker_.joinable()) return;
    InitAudioDevice();
    device_ = IsAudioDeviceReady();
    if (!device_) return;  // no speakers: the game runs without sound
    self_ = this;
    worker_ = std::thread([this] { prepare(); computed_ = true; });
}

void Audio::prepare() {
    for (size_t i = 0; i < kCues; ++i) waves_[i] = synth::cue(static_cast<Cue>(i));
    for (size_t i = 0; i < kLoops; ++i) loops_[i] = synth::loop(static_cast<synth::Loop>(i));
    std::thread other([this] { pieces_[1] = synth::music(true); });
    pieces_[0] = synth::music(false);
    other.join();
}

void Audio::upload() {
    for (size_t i = 0; i < kCues; ++i) {
        std::vector<short> pcm(waves_[i].size());
        std::transform(waves_[i].begin(), waves_[i].end(), pcm.begin(), [](float x) { return static_cast<short>(std::clamp(x, -1.0f, 1.0f) * 32767); });
        const ::Wave w{static_cast<unsigned>(pcm.size()), synth::kRate, 16, 1, pcm.data()};
        cues_[i].v[0] = LoadSoundFromWave(w);
        for (int k = 1; k < kVoices; ++k) cues_[i].v[static_cast<size_t>(k)] = LoadSoundAlias(cues_[i].v[0]);
        cues_[i].loaded = true;
        waves_[i] = {};
    }
    AttachAudioMixedProcessor(limit);
    if (!tape_.empty()) { SetMasterVolume(0); taped_.reserve(static_cast<size_t>(synth::kRate) * 2 * 240); AttachAudioMixedProcessor(listen); }
    stream_ = LoadAudioStream(synth::kRate, 32, 2);
    SetAudioStreamCallback(stream_, fill);
    PlayAudioStream(stream_);
    ready_ = true;
}

void Audio::close() {
    if (worker_.joinable()) worker_.join();
    if (ready_) {
        StopAudioStream(stream_);
        UnloadAudioStream(stream_);
        DetachAudioMixedProcessor(limit);
        if (!tape_.empty()) DetachAudioMixedProcessor(listen);
        for (Voices& c : cues_) {
            if (!c.loaded) continue;
            for (size_t k = 1; k < kVoices; ++k) UnloadSoundAlias(c.v[k]);
            UnloadSound(c.v[0]);
        }
    }
    if (device_) CloseAudioDevice();
    if (ready_ && !tape_.empty()) {
        const ::Wave w{static_cast<unsigned>(taped_.size() / 2), synth::kRate, 32, 2, taped_.data()};
        ExportWave(w, tape_.c_str());
    }
    device_ = ready_ = false;
}

// Audio thread: loops and both pieces, mixed with loudness that glides to what the game asked for.
void Audio::fill(void* out, unsigned frames) {
    Audio& a = *self_;
    float* o = static_cast<float*>(out);
    std::memset(o, 0, frames * 2 * sizeof(float));
    for (size_t k = 0; k < a.level_.size(); ++k) {
        const float goal = a.level_[k].load(std::memory_order_relaxed);
        float& g = a.now_[k];
        if (g < 1e-4f && goal < 1e-4f) continue;
        const bool piece = k >= kLoops;
        const synth::Wave& w = piece ? a.pieces_[k - kLoops] : a.loops_[k];
        const size_t n = piece ? w.size() / 2 : w.size();
        const float glide = piece ? 1.0f / (1.6f * synth::kRate) : 1.0f / (0.35f * synth::kRate);
        size_t at = a.clock_ % n;
        for (unsigned i = 0; i < frames; ++i) {
            g += (goal - g) * glide;
            if (piece) { o[2 * i] += w[2 * at] * g; o[2 * i + 1] += w[2 * at + 1] * g; }
            else { o[2 * i] += w[at] * g * 0.7f; o[2 * i + 1] += w[at] * g * 0.7f; }
            if (++at == n) at = 0;
        }
    }
    a.clock_ += frames;
}

void Audio::limit(void* out, unsigned frames) {
    constexpr float kKnee = 0.75f;
    float* o = static_cast<float*>(out);
    for (unsigned i = 0; i < frames * 2; ++i)
        if (const float a = std::fabs(o[i]); a > kKnee) o[i] = std::copysign(kKnee + (1 - kKnee) * std::tanh((a - kKnee) / (1 - kKnee)), o[i]);
}

void Audio::listen(void* out, unsigned frames) {
    const float* o = static_cast<const float*>(out);
    if (self_->taped_.size() + frames * 2 <= self_->taped_.capacity()) self_->taped_.insert(self_->taped_.end(), o, o + frames * 2);
}

void Audio::update(const Scene& s, float dt) {
    if (!ready_ && computed_) { worker_.join(); computed_ = false; upload(); }
    scene_ = s;
    for (Voices& c : cues_) c.since += dt;
    // The change-over needs a real fight to start and a while of quiet to end.
    fight_ = s.battle > fight_ ? std::min(s.battle, fight_ + dt * 0.8f) : std::max(s.battle, fight_ - dt * 0.09f);
    if (!ready_) return;
    const float hush = s.paused ? 0.35f : 1, near = s.playing ? std::clamp(1.35f - s.distance / 120, 0.0f, 1.0f) : 0, war = s.playing ? std::clamp(fight_ * 2 - 0.3f, 0.0f, 1.0f) : 0;
    const auto set = [&](size_t k, float v) { level_[k].store(v, std::memory_order_relaxed); };
    const auto loop = [&](synth::Loop l, float v) { set(static_cast<size_t>(l), v * effects * hush); };
    loop(synth::Loop::Wind, 0.10f + (s.playing ? std::clamp(s.distance / 400, 0.0f, 0.1f) : 0.05f));
    loop(synth::Loop::Engines, 0.34f * std::min(1.0f, s.engines) * near);
    loop(synth::Loop::Plant, 0.12f * std::min(1.0f, s.plant) * near);
    loop(synth::Loop::Pump, 0.3f * std::min(1.0f, s.pump) * near);
    loop(synth::Loop::Rotor, 0.36f * std::min(1.0f, s.rotor) * near);
    loop(synth::Loop::Jets, 0.4f * std::min(1.0f, s.jets) * near);
    loop(synth::Loop::Waves, 0.26f * std::min(1.0f, s.waves) * near);
    loop(synth::Loop::Ships, 0.32f * std::min(1.0f, s.ships) * near);
    set(kLoops, music * hush * std::sqrt(1 - war));
    set(kLoops + 1, music * hush * std::sqrt(war));
}

void Audio::play(Cue c, float volume, float pan, float pitch) {
    const size_t i = static_cast<size_t>(c);
    ++asked_[i];
    if (!ready_ || volume * effects < 0.01f || cues_[i].since < 0.045f) return;
    cues_[i].since = 0;
    for (Sound& v : cues_[i].v) {
        if (IsSoundPlaying(v)) continue;
        SetSoundVolume(v, volume * effects * 0.8f);
        SetSoundPan(v, 1 - pan);  // raylib 5.5 counts its pan from the right speaker (measured)
        SetSoundPitch(v, pitch);
        PlaySound(v);
        return;
    }
}

void Audio::at(Cue c, gc::Vec2 where, float volume) {
    const gc::Vec2 d = where - scene_.at;
    const float side = d.x * std::cos(scene_.yaw) - d.y * std::sin(scene_.yaw), reach = 14 + scene_.distance * 0.9f, away = gc::length(d) / reach;
    const float height = std::clamp(46 / (scene_.distance + 12), 0.12f, 1.0f);  // from far above the battle is faint
    const float loud = volume * height / (1 + away * away * 6);
    play(c, away > 2.2f ? 0 : loud, std::clamp(0.5f + 0.42f * side / reach, 0.08f, 0.92f), 0.94f + 0.12f * rng_.unit());
}

int Audio::count(const std::string& cue) const {
    int n = 0;
    for (size_t i = 0; i < kCues; ++i) if (cue.empty() || cue == synth::kCueNames[i]) n += asked_[i];
    return n;
}
