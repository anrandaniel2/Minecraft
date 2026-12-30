#include "audio.hpp"

#include <cstring>
#if defined(OBSIDIAN_HAS_OPENAL)
#include <AL/al.h>
#include <AL/alc.h>
#endif

namespace obsidian {
namespace {

uint16_t u16le(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

#if defined(OBSIDIAN_HAS_OPENAL)
// OpenAL backend: a small pool of sources fed by decoded buffers the
// caller registers by sound id. Sounds without a registered buffer are
// silently skipped (logged by the application layer), never faked.
class OpenAlAudioEngine final : public IAudioEngine {
public:
    bool init() override {
        device_ = alcOpenDevice(nullptr);
        if (!device_) return false;
        context_ = alcCreateContext(device_, nullptr);
        if (!context_ || !alcMakeContextCurrent(context_)) { shutdown(); return false; }
        alGenSources(kSources, sources_);
        return true;
    }
    void shutdown() override {
        if (sources_[0]) alDeleteSources(kSources, sources_);
        if (context_) alcDestroyContext(context_);
        if (device_) alcCloseDevice(device_);
        context_ = nullptr;
        device_ = nullptr;
    }
    void set_listener(const Vec3& position, double yaw_degrees) override {
        alListener3f(AL_POSITION, static_cast<float>(position.x),
                     static_cast<float>(position.y), static_cast<float>(position.z));
        double yaw = yaw_degrees * 3.14159265358979323846 / 180.0;
        float fx = static_cast<float>(-std::sin(yaw));
        float fz = static_cast<float>(std::cos(yaw));
        float orientation[6] = {fx, 0.0f, fz, 0.0f, 1.0f, 0.0f};
        alListenerfv(AL_ORIENTATION, orientation);
    }
    void play(const SoundEvent& event) override {
        auto it = buffers_.find(event.id);
        if (it == buffers_.end()) return; // unregistered sound: no-op
        ALuint source = sources_[next_source_ % kSources];
        ++next_source_;
        alSourceStop(source);
        alSourcei(source, AL_BUFFER, static_cast<ALint>(it->second));
        float gain = sound_gain_at(event, listener_position(), settings_);
        alSourcef(source, AL_GAIN, gain);
        alSourcef(source, AL_PITCH, event.pitch);
        if (event.positional) {
            alSourcei(source, AL_RELATIVE, AL_FALSE);
            alSource3f(source, AL_POSITION, static_cast<float>(event.position.x),
                       static_cast<float>(event.position.y), static_cast<float>(event.position.z));
            alSourcef(source, AL_REFERENCE_DISTANCE, 1.0f);
            alSourcef(source, AL_MAX_DISTANCE,
                      std::max(1.0f, event.attenuation_distance * 4.0f));
        } else {
            alSourcei(source, AL_RELATIVE, AL_TRUE);
            alSource3f(source, AL_POSITION, 0.0f, 0.0f, 0.0f);
        }
        alSourcePlay(source);
    }
    void update(float delta_seconds) override { (void)delta_seconds; }

    // Registers a decoded WAV buffer under a sound id.
    bool register_wav(const std::string& id, const WavData& wav) {
        ALuint buffer = 0;
        alGenBuffers(1, &buffer);
        ALenum format = wav.channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16;
        if (wav.bits_per_sample != 16) return false;
        alBufferData(buffer, format, wav.pcm.data(),
                     static_cast<ALsizei>(wav.pcm.size()),
                     static_cast<ALsizei>(wav.sample_rate));
        buffers_[id] = buffer;
        return true;
    }

private:
    Vec3 listener_position() const {
        float pos[3] = {0, 0, 0};
        alGetListenerfv(AL_POSITION, pos);
        return {pos[0], pos[1], pos[2]};
    }
    static constexpr int kSources = 16;
    ALCdevice* device_ = nullptr;
    ALCcontext* context_ = nullptr;
    ALuint sources_[kSources] = {};
    size_t next_source_ = 0;
    std::unordered_map<std::string, ALuint> buffers_;
};
#endif

} // namespace

std::unique_ptr<IAudioEngine> create_audio_engine() {
#if defined(OBSIDIAN_HAS_OPENAL)
    auto engine = std::make_unique<OpenAlAudioEngine>();
    if (engine->init()) return engine;
    // fall through to the null engine rather than failing silently
#endif
    auto engine = std::make_unique<NullAudioEngine>();
    engine->init();
    return engine;
}

std::optional<WavData> parse_wav(const uint8_t* data, size_t size) {
    if (!data || size < 44) return std::nullopt;
    if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0)
        return std::nullopt;
    WavData wav;
    bool found_fmt = false, found_data = false;
    size_t pos = 12;
    while (pos + 8 <= size) {
        const char* chunk_id = reinterpret_cast<const char*>(data + pos);
        uint32_t chunk_size = u32le(data + pos + 4);
        size_t body = pos + 8;
        if (body + chunk_size > size) return std::nullopt;
        if (std::memcmp(chunk_id, "fmt ", 4) == 0 && chunk_size >= 16) {
            uint16_t audio_format = u16le(data + body);
            if (audio_format != 1) return std::nullopt; // PCM only
            wav.channels = u16le(data + body + 2);
            wav.sample_rate = u32le(data + body + 4);
            wav.bits_per_sample = u16le(data + body + 14);
            found_fmt = true;
        } else if (std::memcmp(chunk_id, "data", 4) == 0) {
            wav.pcm.assign(data + body, data + body + chunk_size);
            found_data = true;
        }
        pos = body + chunk_size + (chunk_size & 1u);
    }
    if (!found_fmt || !found_data) return std::nullopt;
    return wav;
}

} // namespace obsidian
