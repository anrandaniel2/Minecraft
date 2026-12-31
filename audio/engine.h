#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace obsidian::audio {

enum class Sound { Click, Dig, Place, Hit, Hurt, Step, Jump };

class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual bool open(int sample_rate, int channels) = 0;
    virtual void write(const std::int16_t* samples, std::size_t frames) = 0;
    virtual void close() = 0;
};

class NullAudioOutput final : public AudioOutput {
public:
    bool open(int, int) override { return true; }
    void write(const std::int16_t*, std::size_t) override {}
    void close() override {}
};

struct ActiveSound {
    Sound sound = Sound::Click;
    float phase = 0.0f;
    float frequency = 440.0f;
    float duration = 0.15f;
    float volume = 1.0f;
};

class Engine {
public:
    Engine();
    ~Engine();
    bool initialize(int sample_rate = 44100, int channels = 2);
    void shutdown();
    void set_output(std::shared_ptr<AudioOutput> output);
    void set_volumes(float master, float music, float sound);
    void play(Sound sound, float volume = 1.0f);
    std::size_t render(std::vector<std::int16_t>& output);
    std::size_t active_count() const { return active_.size(); }
    int sample_rate() const { return sample_rate_; }
    int channels() const { return channels_; }

private:
    float sample(Sound sound, float phase) const;
    int sample_rate_ = 44100;
    int channels_ = 2;
    float master_ = 0.8f;
    float music_ = 0.6f;
    float sound_volume_ = 0.8f;
    std::vector<ActiveSound> active_;
    std::shared_ptr<AudioOutput> output_;
    bool initialized_ = false;
};

} // namespace obsidian::audio
