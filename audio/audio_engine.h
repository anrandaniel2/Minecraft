// =============================================================================
// OBSIDIAN - Audio engine
// -----------------------------------------------------------------------------
// Procedural sound synthesis with real DSP: oscillators (sine/square/
// triangle/saw), per-sound envelopes, and noise generation. All sound
// effects (block place/break, footsteps, UI clicks, ambient tones, note
// playback) are synthesized on the fly from sound definitions — no audio
// assets required. Output goes to a sink interface: a null sink keeps the
// engine fully functional headless (and testable), while platform backends
// (OpenAL/SDL) can attach later without touching the synthesis code.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian::audio {

// One synthesized sound: an envelope applied to an oscillator or noise.
struct SoundDefinition {
    std::string name;
    enum class Source : uint8_t { Oscillator, Noise } source = Source::Oscillator;
    enum class Wave : uint8_t { Sine, Square, Triangle, Saw } wave = Wave::Sine;
    double frequency = 440.0;       // base frequency (Hz)
    double frequencyEnd = 0.0;      // sweep to (0 = hold)
    double duration = 0.2;          // seconds
    double volume = 0.5;            // 0..1 peak
    double attack = 0.001, decay = 0.05, sustain = 0.5, release = 0.05;
    bool loop = false;
};

// The sink receives interleaved float samples at the engine's sample rate.
class IAudioSink {
public:
    virtual ~IAudioSink() = default;
    // Append `count` interleaved stereo samples to the output.
    virtual void write(const float* samples, size_t count) = 0;
    virtual size_t sampleRate() const = 0;
};

// Null sink: accumulates samples for verification/testing.
class NullSink : public IAudioSink {
public:
    void write(const float* samples, size_t count) override;
    size_t sampleRate() const override { return 48000; }
    const std::vector<float>& samples() const { return buffer_; }
    size_t samplesWritten() const { return buffer_.size(); }
    void reset() { buffer_.clear(); }

private:
    std::vector<float> buffer_;
};

// Procedural sound bank + mixer.
class AudioEngine {
public:
    static constexpr size_t kSampleRate = 48000;

    AudioEngine();

    void set_sink(IAudioSink* sink);
    IAudioSink* sink() const { return sink_; }

    // Register a sound definition (ownership stays with the caller).
    void register_sound(SoundDefinition def);
    const SoundDefinition* find_sound(const std::string& name) const;

    // Built-in vanilla sound bank (place/break/step/click/note/ambient).
    void register_vanilla_sounds();

    // Play a named sound. Returns false if unknown.
    bool play(const std::string& name, double volumeScale = 1.0);
    // Play a musical note (semitone offset from A4=440Hz).
    void play_note(int semitones, double duration = 0.4,
                   SoundDefinition::Wave wave = SoundDefinition::Wave::Sine);

    // Render one audio tick (advance the synthesizer by `seconds`).
    void tick(double seconds);

    // Remaining queued sound time (seconds).
    double pending_seconds() const { return pending_; }

private:
    void render(double seconds);

    IAudioSink* sink_ = nullptr;
    std::unordered_map<std::string, SoundDefinition> sounds_;

    struct ActiveVoice {
        SoundDefinition def;
        double phase = 0;     // oscillator phase
        double t = 0;         // elapsed time
        double noiseState = 0;
    };
    std::vector<ActiveVoice> voices_;
    double pending_ = 0;
};

// Convert a note name ("C4", "F#5") to semitones from A4 (0 = A4 = 440Hz).
int note_semitones(const std::string& noteName);

} // namespace obsidian::audio
