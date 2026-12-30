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
    for (size_t i = 0; i < kCues; ++i)
        for (int take = 0; take < synth::takes(static_cast<Cue>(i)); ++take) waves_[i][static_cast<size_t>(take)] = synth::cue(static_cast<Cue>(i), take);
    for (size_t i = 0; i < kLoops; ++i) loops_[i] = synth::loop(static_cast<synth::Loop>(i));
    std::thread other([this] { pieces_[1] = synth::music(true); });
    pieces_[0] = synth::music(false);
    other.join();
}

void Audio::upload() {
    for (size_t i = 0; i < kCues; ++i) {
        Voices& c = cues_[i];
        for (; c.takes < synth::takes(static_cast<Cue>(i)); ++c.takes) {
            synth::Wave& from = waves_[i][static_cast<size_t>(c.takes)];
            std::vector<short> pcm(from.size());
            std::transform(from.begin(), from.end(), pcm.begin(), [](float x) { return static_cast<short>(std::clamp(x, -1.0f, 1.0f) * 32767); });
            const ::Wave w{static_cast<unsigned>(pcm.size()), synth::kRate, 16, 1, pcm.data()};
            Sound* v = &c.v[static_cast<size_t>(c.takes * kVoices)];
            v[0] = LoadSoundFromWave(w);
            for (int k = 1; k < kVoices; ++k) v[k] = LoadSoundAlias(v[0]);
            from = {};
        }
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
            for (int take = 0; take < c.takes; ++take) {
                Sound* v = &c.v[static_cast<size_t>(take * kVoices)];
                for (int k = 1; k < kVoices; ++k) UnloadSoundAlias(v[k]);
                UnloadSound(v[0]);
            }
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
    crowd_ *= std::exp(-dt * 1.6f);
    duck_ = std::max(0.0f, duck_ - dt / 1.6f);
    distant_ += dt;
    // The change-over needs a real fight to start and a while of quiet to end.
    fight_ = s.battle > fight_ ? std::min(s.battle, fight_ + dt * 0.8f) : std::max(s.battle, fight_ - dt * 0.09f);
    if (!ready_) return;
    const float hush = (s.paused ? 0.35f : 1) * (1 - 0.45f * std::min(1.0f, duck_ * 2)), near = s.playing ? std::clamp(1.35f - s.distance / 120, 0.0f, 1.0f) : 0, war = s.playing ? std::clamp(fight_ * 2 - 0.3f, 0.0f, 1.0f) : 0;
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
    loop(synth::Loop::Tracks, 0.36f * std::min(1.0f, s.tracks) * near);
    set(kLoops, music * hush * std::sqrt(1 - war));
    set(kLoops + 1, music * hush * std::sqrt(war));
}

bool Audio::warns(Cue c) { return c == Cue::Alarm || c == Cue::Siren || c == Cue::Contact || c == Cue::CityLost || c == Cue::Radio; }

void Audio::play(Cue c, float volume, float pan, float pitch) {
    const size_t i = static_cast<size_t>(c);
    ++asked_[i];
    Voices& of = cues_[i];
    const float level = volume * (warns(c) ? alerts : effects);
    if (!ready_ || level < 0.01f || of.since < 0.045f) return;
    of.since = 0;
    if (warns(c)) duck_ = 1;
    // Never the same take twice running.
    const int take = of.takes > 1 ? (of.last + 1 + static_cast<int>(rng_.unit() * static_cast<float>(of.takes - 1) * 0.999f)) % of.takes : 0;
    of.last = take;
    for (int k = 0; k < kVoices; ++k) {
        Sound& v = of.v[static_cast<size_t>(take * kVoices + k)];
        if (IsSoundPlaying(v)) continue;
        SetSoundVolume(v, level * 0.8f);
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
    // In a large battle rifles and splinters make room for what matters more; an alert makes room for itself.
    const bool small = c == Cue::Rifle || c == Cue::Autocannon || c == Cue::Ricochet, heavy = c == Cue::Cannon || c == Cue::Howitzer || c == Cue::Naval || c == Cue::Blast || c == Cue::Bomb || c == Cue::Collapse;
    const float room = (small ? 1 / (1 + crowd_ * 0.12f) : heavy ? 1 / (1 + crowd_ * 0.03f) : 1 / (1 + crowd_ * 0.06f)) * (1 - 0.35f * std::min(1.0f, duck_ * 2));
    const float loud = volume * height * room / (1 + away * away * 6), pan = std::clamp(0.5f + 0.42f * side / reach, 0.08f, 0.92f);
    if (away <= 2.2f) crowd_ += small ? 0.5f : 1.0f;
    if (heavy && away > 1.3f && distant_ > 0.7f) {  // guns far from the camera are a rumble on that side
        distant_ = 0;
        play(Cue::Far, 0.5f * volume / (1 + away * 0.25f), pan, 0.9f + 0.2f * rng_.unit());
    }
    play(c, away > 2.2f ? 0 : loud, pan, 0.94f + 0.12f * rng_.unit());
}

int Audio::count(const std::string& cue) const {
    int n = 0;
    for (size_t i = 0; i < kCues; ++i) if (cue.empty() || cue == synth::kCueNames[i]) n += asked_[i];
    return n;
}
