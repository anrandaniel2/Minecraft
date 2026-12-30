#pragma once
// Audio: sound-event queue with positional attenuation, a WAV-backed
// OpenAL engine when compiled in, and a null engine for headless/demo
// runs that records what would have played. Sound assets themselves are
// user-provided (packs/installations); nothing ships with the client.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../engine/core/math.hpp"

namespace obsidian {

struct AudioSettings {
    float master_volume = 1.0f;
    float music_volume = 0.6f;
    float sound_volume = 1.0f;
    float weather_volume = 1.0f;
};

struct SoundEvent {
    std::string id; // e.g. "dig.stone", "random.click"
    Vec3 position{}; // world position; ignored when positional=false
    bool positional = true;
    float base_volume = 1.0f;
    float pitch = 1.0f;
    float attenuation_distance = 16.0f; // blocks to full falloff start
    bool is_music = false;
};

// Linear attenuation with a small floor (reference-style falloff).
inline float sound_gain_at(const SoundEvent& event, const Vec3& listener,
                           const AudioSettings& settings) {
    float mix = settings.master_volume * (event.is_music ? settings.music_volume
                                                         : settings.sound_volume);
    float gain = event.base_volume * mix;
    if (!event.positional) return gain;
    double distance = (event.position - listener).length();
    double range = std::max(1.0, static_cast<double>(event.attenuation_distance));
    double factor = 1.0 - (distance / (range * 4.0));
    if (factor < 0.0) factor = 0.0;
    if (factor > 1.0) factor = 1.0;
    return static_cast<float>(gain * (0.05 + 0.95 * factor));
}

class IAudioEngine {
public:
    virtual ~IAudioEngine() = default;
    virtual bool init() = 0;
    virtual void shutdown() = 0;
    virtual void set_listener(const Vec3& position, double yaw_degrees) = 0;
    virtual void play(const SoundEvent& event) = 0;
    virtual void update(float delta_seconds) = 0;
    virtual void set_settings(const AudioSettings& settings) { settings_ = settings; }
    const AudioSettings& settings() const { return settings_; }

protected:
    AudioSettings settings_;
};

// Headless engine: records events with computed gains (used by the demo
// and tests; also the honest output when no audio device exists).
class NullAudioEngine final : public IAudioEngine {
public:
    bool init() override { return true; }
    void shutdown() override {}
    void set_listener(const Vec3& position, double yaw_degrees) override {
        listener_ = position;
        yaw_ = yaw_degrees;
    }
    void play(const SoundEvent& event) override {
        float gain = sound_gain_at(event, listener_, settings_);
        played_.push_back({event.id, gain, event.pitch});
    }
    void update(float) override {}
    struct Played { std::string id; float gain; float pitch; };
    const std::vector<Played>& played() const { return played_; }
    void clear() { played_.clear(); }
    Vec3 listener() const { return listener_; }

private:
    Vec3 listener_{};
    double yaw_ = 0.0;
    std::vector<Played> played_;
};

// Creates the best available engine: OpenAL when compiled in, else null.
std::unique_ptr<IAudioEngine> create_audio_engine();

// WAV (PCM16) file reading for the OpenAL backend / tooling.
struct WavData {
    uint32_t sample_rate = 0;
    uint16_t channels = 0;
    uint16_t bits_per_sample = 0;
    std::vector<uint8_t> pcm; // interleaved samples as stored
};
std::optional<WavData> parse_wav(const uint8_t* data, size_t size);

} // namespace obsidian
