#include "audio/engine.h"

#include <algorithm>
#include <cmath>

namespace obsidian::audio {
namespace {
constexpr float kPi = 3.14159265358979323846f;
}

Engine::Engine() : output_(std::make_shared<NullAudioOutput>()) {}
Engine::~Engine() { shutdown(); }

bool Engine::initialize(int sample_rate, int channels) {
    sample_rate_ = std::clamp(sample_rate, 8000, 192000);
    channels_ = std::clamp(channels, 1, 2);
    if (!output_->open(sample_rate_, channels_)) return false;
    initialized_ = true;
    return true;
}

void Engine::shutdown() {
    if (initialized_ && output_) output_->close();
    initialized_ = false;
    active_.clear();
}

void Engine::set_output(std::shared_ptr<AudioOutput> output) {
    if (initialized_ && output_) output_->close();
    output_ = output ? std::move(output) : std::make_shared<NullAudioOutput>();
    if (initialized_) output_->open(sample_rate_, channels_);
}

void Engine::set_volumes(float master, float music, float sound) {
    master_ = std::clamp(master, 0.0f, 1.0f);
    music_ = std::clamp(music, 0.0f, 1.0f);
    sound_volume_ = std::clamp(sound, 0.0f, 1.0f);
}

void Engine::play(Sound sound, float volume) {
    if (!initialized_ || active_.size() >= 32) return;
    ActiveSound active;
    active.sound = sound;
    active.volume = std::clamp(volume, 0.0f, 1.0f);
    switch (sound) {
    case Sound::Click: active.frequency = 660.0f; active.duration = 0.06f; break;
    case Sound::Dig: active.frequency = 120.0f; active.duration = 0.12f; break;
    case Sound::Place: active.frequency = 180.0f; active.duration = 0.1f; break;
    case Sound::Hit: active.frequency = 90.0f; active.duration = 0.16f; break;
    case Sound::Hurt: active.frequency = 220.0f; active.duration = 0.25f; break;
    case Sound::Step: active.frequency = 75.0f; active.duration = 0.08f; break;
    case Sound::Jump: active.frequency = 330.0f; active.duration = 0.12f; break;
    }
    active_.push_back(active);
}

float Engine::sample(Sound sound, float phase) const {
    const auto noise = std::sin(phase * 12.9898f) * std::sin(phase * 78.233f);
    switch (sound) {
    case Sound::Click: return std::sin(phase * kPi * 2.0f) * (1.0f - phase);
    case Sound::Dig: case Sound::Place: case Sound::Step:
        return (std::sin(phase * kPi * 2.0f) * 0.6f + noise * 0.4f) * (1.0f - phase);
    case Sound::Hit: case Sound::Hurt:
        return (std::sin(phase * kPi * 2.0f) * 0.7f + noise * 0.3f) * (1.0f - phase * 0.7f);
    case Sound::Jump: return std::sin(phase * kPi * 2.0f) * (1.0f - phase);
    }
    return 0.0f;
}

std::size_t Engine::render(std::vector<std::int16_t>& output) {
    if (!initialized_) return 0;
    constexpr std::size_t frames = 256;
    output.assign(frames * channels_, 0);
    std::vector<float> mix(frames, 0.0f);
    for (auto it = active_.begin(); it != active_.end();) {
        const auto advance = 1.0f / (it->duration * sample_rate_);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const auto value = sample(it->sound, it->phase) * it->volume * sound_volume_ * master_;
            mix[frame] += value;
            it->phase += advance;
        }
        if (it->phase >= 1.0f) it = active_.erase(it);
        else ++it;
    }
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto value = static_cast<std::int16_t>(std::clamp(mix[frame], -1.0f, 1.0f) * 32767.0f);
        for (int channel = 0; channel < channels_; ++channel) output[frame * channels_ + channel] = value;
    }
    output_->write(output.data(), frames);
    return frames;
}

} // namespace obsidian::audio
