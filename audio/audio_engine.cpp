// OBSIDIAN - Audio engine implementation (real DSP synthesis).
#include "audio/audio_engine.h"

#include <algorithm>
#include <cmath>

namespace obsidian::audio {

// ---------------------------------------------------------------------------
// NullSink
// ---------------------------------------------------------------------------
void NullSink::write(const float* samples, size_t count) {
    buffer_.insert(buffer_.end(), samples, samples + count);
}

// ---------------------------------------------------------------------------
// Note names
// ---------------------------------------------------------------------------
int note_semitones(const std::string& noteName) {
    static const std::unordered_map<std::string, int> kSemitone = {
        {"C", -9}, {"C#", -8}, {"Db", -8}, {"D", -7}, {"D#", -6}, {"Eb", -6},
        {"E", -5}, {"F", -4}, {"F#", -3}, {"Gb", -3}, {"G", -2}, {"G#", -1},
        {"Ab", -1}, {"A", 0}, {"A#", 1}, {"Bb", 1}, {"B", 2}};
    if (noteName.size() < 2) return 0;
    std::string note = noteName.substr(0, noteName.size() - 1);
    int octave = noteName.back() - '0';
    auto it = kSemitone.find(note);
    if (it == kSemitone.end()) return 0;
    return it->second + (octave - 4) * 12; // octave 4 = A4 reference
}

// ---------------------------------------------------------------------------
// AudioEngine
// ---------------------------------------------------------------------------
AudioEngine::AudioEngine() { register_vanilla_sounds(); }

void AudioEngine::set_sink(IAudioSink* sink) { sink_ = sink; }

void AudioEngine::register_sound(SoundDefinition def) {
    sounds_[def.name] = std::move(def);
}

const SoundDefinition* AudioEngine::find_sound(const std::string& name) const {
    auto it = sounds_.find(name);
    return it == sounds_.end() ? nullptr : &it->second;
}

void AudioEngine::register_vanilla_sounds() {
    // Block placement: short thump, saw sweep down.
    register_sound({"block.place", SoundDefinition::Source::Oscillator,
                    SoundDefinition::Wave::Saw, 220.0, 90.0, 0.08, 0.6,
                    0.001, 0.01, 0.2, 0.04, false});
    // Block break: crack + noise burst.
    register_sound({"block.break", SoundDefinition::Source::Noise,
                    SoundDefinition::Wave::Sine, 0, 0, 0.25, 0.8,
                    0.001, 0.02, 0.1, 0.15, false});
    // Footstep: filtered low thud.
    register_sound({"player.step", SoundDefinition::Source::Oscillator,
                    SoundDefinition::Wave::Triangle, 120.0, 80.0, 0.06, 0.4,
                    0.001, 0.01, 0.05, 0.03, false});
    // UI click.
    register_sound({"ui.click", SoundDefinition::Source::Oscillator,
                    SoundDefinition::Wave::Sine, 880.0, 660.0, 0.05, 0.5,
                    0.001, 0.005, 0.3, 0.02, false});
    // UI hover.
    register_sound({"ui.hover", SoundDefinition::Source::Oscillator,
                    SoundDefinition::Wave::Sine, 1200.0, 1200.0, 0.03, 0.25,
                    0.001, 0.003, 0.2, 0.01, false});
    // Note block tone (A4).
    register_sound({"note.a4", SoundDefinition::Source::Oscillator,
                    SoundDefinition::Wave::Sine, 440.0, 440.0, 0.5, 0.6,
                    0.005, 0.05, 0.7, 0.3, false});
    // Ambient wind: noise with long envelope.
    register_sound({"ambient.wind", SoundDefinition::Source::Noise,
                    SoundDefinition::Wave::Sine, 0, 0, 1.5, 0.15,
                    0.3, 0.3, 0.4, 0.5, true});
}

bool AudioEngine::play(const std::string& name, double volumeScale) {
    const SoundDefinition* def = find_sound(name);
    if (!def) return false;
    ActiveVoice v;
    v.def = *def;
    v.def.volume *= (float)std::clamp(volumeScale, 0.0, 2.0);
    v.phase = 0;
    v.t = 0;
    v.noiseState = 12345.0; // deterministic PRNG seed per voice
    voices_.push_back(std::move(v));
    pending_ += v.def.duration;
    return true;
}

void AudioEngine::play_note(int semitones, double duration, SoundDefinition::Wave wave) {
    SoundDefinition def;
    def.name = "note.dynamic";
    def.source = SoundDefinition::Source::Oscillator;
    def.wave = wave;
    def.frequency = 440.0 * std::pow(2.0, semitones / 12.0);
    def.frequencyEnd = def.frequency;
    def.duration = duration;
    def.volume = 0.6;
    def.attack = 0.005;
    def.decay = 0.05;
    def.sustain = 0.7;
    def.release = 0.2;
    ActiveVoice v;
    v.def = def;
    v.phase = 0;
    v.t = 0;
    v.noiseState = 999.0;
    voices_.push_back(std::move(v));
    pending_ += def.duration;
}

void AudioEngine::tick(double seconds) { render(seconds); }

void AudioEngine::render(double seconds) {
    if (!sink_ || voices_.empty()) return;
    const double sr = (double)kSampleRate;
    size_t frames = (size_t)(seconds * sr);
    if (frames == 0) return;

    std::vector<float> out(frames * 2, 0.f); // stereo (mono source -> both)

    auto remove_done = [&]() {
        voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
            [](const ActiveVoice& v) { return v.t >= v.def.duration; }),
            voices_.end());
    };

    for (size_t i = 0; i < frames; ++i) {
        double t = (double)i / sr;
        float sample = 0.f;
        for (auto& v : voices_) {
            double local = v.t;
            // ADSR envelope.
            double env;
            const double& A = v.def.attack, D = v.def.decay;
            const double& S = v.def.sustain, R = v.def.release;
            const double dur = v.def.duration;
            if (local < A) env = local / A;
            else if (local < A + D) env = 1.0 - (1.0 - S) * (local - A) / D;
            else if (local < dur - R) env = S;
            else env = S * (1.0 - (local - (dur - R)) / R);
            if (env <= 0) { v.t += 1.0 / sr; continue; }

            // Frequency sweep.
            double freq = v.def.frequency;
            if (v.def.frequencyEnd > 0 && v.def.frequencyEnd != v.def.frequency) {
                freq = v.def.frequency +
                       (v.def.frequencyEnd - v.def.frequency) * (local / dur);
            }

            double s = 0;
            if (v.def.source == SoundDefinition::Source::Oscillator) {
                // Advance phase in cycles per sample; waveforms are periodic
                // in [0,1).
                double phase = v.phase + freq / sr;
                v.phase = phase;
                phase -= std::floor(phase);
                switch (v.def.wave) {
                    case SoundDefinition::Wave::Sine:
                        s = std::sin(2.0 * 3.14159265358979 * phase);
                        break;
                    case SoundDefinition::Wave::Square:
                        s = (phase < 0.5) ? 1.0 : -1.0;
                        break;
                    case SoundDefinition::Wave::Triangle:
                        s = 4.0 * std::abs(phase - 0.5) - 1.0;
                        break;
                    case SoundDefinition::Wave::Saw:
                        s = 2.0 * phase - 1.0;
                        break;
                }
            } else {
                // Noise: deterministic LCG, then high-pass-ish by differencing.
                uint64_t state = (uint64_t)std::floor(v.noiseState);
                state = state * 6364136223846793005ULL + 1442695040888963407ULL;
                v.noiseState = (double)(state >> 33);
                double white = (double)((state >> 40) & 0xFFFF) / 32768.0 - 1.0;
                s = white * 0.7;
            }
            sample += (float)(s * env * v.def.volume);
            v.t += 1.0 / sr; // advance in seconds
        }
        out[i * 2] = sample;
        out[i * 2 + 1] = sample;
        remove_done();
    }

    sink_->write(out.data(), out.size());
    // Recompute pending time from the remaining voices.
    pending_ = 0;
    for (const auto& v : voices_)
        pending_ = std::max(pending_, v.def.duration - v.t);
}

} // namespace obsidian::audio
