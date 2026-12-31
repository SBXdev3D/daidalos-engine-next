// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/audio/Audio.hpp>
#include <daidalos/core/Assert.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/core/SlotPool.hpp>
#include <daidalos/logging/Log.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "SteamAudio.hpp"

namespace daidalos::audio {

namespace {

constexpr std::string_view kModule = "audio";
constexpr std::size_t kMaxVoices = 64;

core::Error AudioError(core::ErrorCode code, const std::string& message, ma_result result) {
    return core::Error{code, kModule, std::format("{}: {}", message, ma_result_description(result))};
}

/// A miniaudio sound, which must not move once it is initialized.
class Sound {
public:
    Sound() = default;
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;
    ~Sound() {
        if (m_initialized) {
            ma_sound_uninit(&m_sound);
        }
    }

    [[nodiscard]] ma_sound* Get() { return &m_sound; }
    void MarkInitialized() { m_initialized = true; }

private:
    ma_sound m_sound{};
    bool m_initialized = false;
};

ma_result InitFromFile(ma_engine* engine, const std::filesystem::path& path, ma_uint32 flags, ma_sound_group* group,
                       ma_sound* sound) {
#ifdef _WIN32
    return ma_sound_init_from_file_w(engine, path.c_str(), flags, group, nullptr, sound);
#else
    return ma_sound_init_from_file(engine, path.c_str(), flags, group, nullptr, sound);
#endif
}

/// Whether the file can be decoded. miniaudio 0.11.25 reads freed memory when its resource manager
/// fails to decode a file, so nothing unreadable may get that far.
ma_result ProbeFile(const std::filesystem::path& path) {
    ma_decoder decoder;
#ifdef _WIN32
    const ma_result result = ma_decoder_init_file_w(path.c_str(), nullptr, &decoder);
#else
    const ma_result result = ma_decoder_init_file(path.c_str(), nullptr, &decoder);
#endif
    if (result == MA_SUCCESS) {
        ma_decoder_uninit(&decoder);
    }
    return result;
}

/// The mix's last stage (ADR-0190): every sample held under kLimiterCeiling, at once, and the gain back to 1 over
/// about a tenth of a second once the peaks are gone. Without looking ahead, a peak far over the ceiling is shaped
/// a little; the levels are set so that it seldom has to.
struct Limiter {
    static constexpr double kReleaseSeconds = 0.1;

    ma_uint32 channels = 2;
    /// What the gain gets back of what it lacks, each frame.
    float release = 0.0f;
    float reduction = 1.0f;

    Limiter() = default;
    Limiter(ma_uint32 channelCount, ma_uint32 sampleRate)
        : channels(channelCount),
          release(static_cast<float>(1.0 - std::exp(-1.0 / (kReleaseSeconds * static_cast<double>(sampleRate))))) {}

    // Called by miniaudio on the audio thread, after the mix, on its samples interleaved by channel.
    static void Process(void* user, float* frames, ma_uint64 count) {
        Limiter& limiter = *static_cast<Limiter*>(user);
        for (ma_uint64 frame = 0; frame < count; ++frame) {
            float* const samples = frames + (frame * limiter.channels);
            float peak = 0.0f;
            for (ma_uint32 channel = 0; channel < limiter.channels; ++channel) {
                peak = std::max(peak, std::abs(samples[channel]));
            }
            const float needed = peak > kLimiterCeiling ? kLimiterCeiling / peak : 1.0f;
            limiter.reduction = std::min(needed, limiter.reduction + ((1.0f - limiter.reduction) * limiter.release));
            for (ma_uint32 channel = 0; channel < limiter.channels; ++channel) {
                samples[channel] *= limiter.reduction;
            }
        }
    }
};

} // namespace

struct AudioEngine::Impl {
    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        for (std::size_t bus = 0; bus < kBusCount; ++bus) {
            if (busReady[bus]) {
                ma_sound_group_uninit(&groups[bus]);
            }
        }
        if (filterReady) {
            ma_lpf_node_uninit(&worldFilter, nullptr);
        }
        if (engineReady) {
            ma_engine_uninit(&engine);
        }
    }

    [[nodiscard]] ma_sound_group* Group(Bus bus) { return &groups[static_cast<std::size_t>(bus)]; }

    /// Sets each bus's volume: the player's, times the mix's, times the ducking for music and ambience.
    void ApplyVolumes() {
        for (std::size_t bus = 0; bus < kBusCount; ++bus) {
            const auto which = static_cast<Bus>(bus);
            const float user = which == Bus::Music ? musicVolume : effectsVolume;
            const bool ducked = which == Bus::Music || which == Bus::Ambience;
            ma_sound_group_set_volume(&groups[bus], user * mix.buses[bus] * (ducked ? 1.0f - ducking : 1.0f));
        }
    }

    /// The world filter's cutoff, from the mix. Above 18 kHz, the world's buses bypass it.
    void ApplyFilter() {
        if (!filterReady) {
            return;
        }
        const float cutoff = std::clamp(mix.lowpass, 40.0f, 20000.0f);
        const bool filtering = cutoff < 18000.0f;
        if (filtering != filtered) {
            filtered = filtering;
            for (const Bus bus : {Bus::Effects, Bus::Ambience}) {
                ma_node_attach_output_bus(Group(bus), 0,
                                          filtering ? static_cast<ma_node*>(&worldFilter)
                                                    : static_cast<ma_node*>(ma_engine_get_endpoint(&engine)),
                                          0);
            }
        }
        if (!filtering || std::abs(cutoff - filterCutoff) < 1.0f) {
            return;
        }
        filterCutoff = cutoff;
        const ma_uint32 channels = ma_engine_get_channels(&engine);
        const ma_uint32 rate = ma_engine_get_sample_rate(&engine);
        const ma_lpf_config config =
            ma_lpf_config_init(ma_format_f32, channels, rate, std::min<double>(cutoff, 0.45 * rate), 2);
        ma_lpf_node_reinit(&config, &worldFilter);
    }

    ma_engine engine{};
    std::array<ma_sound_group, kBusCount> groups{};
    std::array<bool, kBusCount> busReady{};
    /// The world's sounds, effects and ambience, through a low-pass filter that snapshots set (ADR-0067).
    ma_lpf_node worldFilter{};
    bool filterReady = false;
    bool filtered = false;
    float filterCutoff = 20000.0f;
    float volume = 1.0f;
    float gain = 1.0f;
    float effectsVolume = 1.0f;
    float musicVolume = 1.0f;
    bool logging = false;
    /// Fed by the engine on the audio thread, through its process callback.
    Limiter limiter;
    MixSnapshot mix;
    float ducking = 0.0f;
    /// Steam Audio's context, or null when sounds are panned by miniaudio (ADR-0065).
    std::unique_ptr<steam::Context> steam;
    bool engineReady = false;
    bool hasDevice = false;
};

core::Result<AudioEngine> AudioEngine::Create(const AudioConfig& config) {
    DAI_ASSERT(config.channels > 0 && config.sampleRate > 0, "The output needs a format");

    auto impl = std::make_unique<Impl>();
    ma_engine_config engineConfig = ma_engine_config_init();
    engineConfig.channels = config.channels;
    engineConfig.sampleRate = config.sampleRate;
    engineConfig.noDevice = config.useDevice ? MA_FALSE : MA_TRUE;
    // The limiter lives in the Impl, which does not move: miniaudio keeps its address.
    impl->limiter = Limiter(config.channels, config.sampleRate);
    engineConfig.onProcess = &Limiter::Process;
    engineConfig.pProcessUserData = &impl->limiter;
    if (const ma_result result = ma_engine_init(&engineConfig, &impl->engine); result != MA_SUCCESS) {
        return tl::unexpected(AudioError(core::ErrorCode::DeviceError, "No audio output", result));
    }
    impl->engineReady = true;
    impl->hasDevice = config.useDevice;

    const ma_uint32 channels = ma_engine_get_channels(&impl->engine);
    const ma_lpf_node_config filter = ma_lpf_node_config_init(channels, ma_engine_get_sample_rate(&impl->engine),
                                                              0.45 * ma_engine_get_sample_rate(&impl->engine), 2);
    if (ma_lpf_node_init(ma_engine_get_node_graph(&impl->engine), &filter, nullptr, &impl->worldFilter) == MA_SUCCESS) {
        impl->filterReady = true;
        ma_node_attach_output_bus(&impl->worldFilter, 0, ma_engine_get_endpoint(&impl->engine), 0);
    }
    for (std::size_t bus = 0; bus < kBusCount; ++bus) {
        if (const ma_result result = ma_sound_group_init(&impl->engine, 0, nullptr, &impl->groups[bus]);
            result != MA_SUCCESS) {
            return tl::unexpected(AudioError(core::ErrorCode::DeviceError, "Cannot create a bus", result));
        }
        impl->busReady[bus] = true;
    }
    if (config.steamAudio) {
        impl->steam = steam::Context::Create(config.sampleRate);
    }

    impl->volume = std::clamp(config.volume, 0.0f, 1.0f);
    impl->gain = std::max(config.gain, 0.0f);
    ma_engine_set_volume(&impl->engine, impl->volume * impl->gain);
    impl->effectsVolume = config.effectsVolume;
    impl->musicVolume = config.musicVolume;
    impl->ApplyVolumes();
    return AudioEngine(std::move(impl));
}

AudioEngine::AudioEngine(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
AudioEngine::AudioEngine(AudioEngine&& other) noexcept = default;
AudioEngine& AudioEngine::operator=(AudioEngine&& other) noexcept = default;
AudioEngine::~AudioEngine() = default;

void AudioEngine::Read(std::span<float> samples) {
    DAI_ASSERT(!m_impl->hasDevice, "The device reads the mixer by itself");
    const ma_uint32 channels = ma_engine_get_channels(&m_impl->engine);
    ma_engine_read_pcm_frames(&m_impl->engine, samples.data(), samples.size() / channels, nullptr);
}

void AudioEngine::SetVolumes(float volume, float effectsVolume, float musicVolume) {
    m_impl->volume = std::clamp(volume, 0.0f, 1.0f);
    ma_engine_set_volume(&m_impl->engine, m_impl->volume * m_impl->gain);
    m_impl->effectsVolume = std::clamp(effectsVolume, 0.0f, 1.0f);
    m_impl->musicVolume = std::clamp(musicVolume, 0.0f, 1.0f);
    m_impl->ApplyVolumes();
}

void AudioEngine::SetGain(float gain) {
    m_impl->gain = std::max(gain, 0.0f);
    ma_engine_set_volume(&m_impl->engine, m_impl->volume * m_impl->gain);
}

void AudioEngine::SetLogging(bool logging) {
    m_impl->logging = logging;
}

struct SoundWorld::State {
    struct Clip {
        std::filesystem::path file;
        bool stream = false;
        /// Keeps a decoded clip in memory, and is copied by its voices. Never played; null when silent
        /// or when streaming, where each voice opens the file.
        std::unique_ptr<Sound> source;
    };
    /// A voice's source in the acoustic simulation, removed with it.
    struct Source {
        steam::Scene* scene = nullptr;
        IPLSource source = nullptr;
        Source() = default;
        Source(steam::Scene* owner, IPLSource added) : scene(owner), source(added) {}
        Source(Source&& other) noexcept
            : scene(std::exchange(other.scene, nullptr)), source(std::exchange(other.source, nullptr)) {}
        Source& operator=(Source&& other) noexcept {
            std::swap(scene, other.scene);
            std::swap(source, other.source);
            return *this;
        }
        Source(const Source&) = delete;
        Source& operator=(const Source&) = delete;
        ~Source() {
            if (scene != nullptr) {
                scene->RemoveSource(source);
            }
        }
    };
    struct Voice {
        // Destroyed last to first: the sound stops before the node it plays into goes.
        Source source;
        std::shared_ptr<steam::SpatialNode> node;
        std::unique_ptr<Sound> sound;
        glm::vec3 position{0.0f};
        std::vector<SoundBox> area;
        float minDistance = 1.0f;
        float maxDistance = 35.0f;
        float ducking = 0.0f;
        float volume = 1.0f;
        /// Played with a position, not everywhere.
        bool inWorld = false;
        /// A sound in the world played before the world had a listener: it starts when it has one (ADR-0192).
        bool waits = false;
    };

    State(AudioEngine* owner, std::filesystem::path assetRoot) : engine(owner), root(std::move(assetRoot)) {}

    [[nodiscard]] ma_engine* Engine() const { return engine != nullptr ? &engine->Internals().engine : nullptr; }

    [[nodiscard]] steam::Context* Steam() const {
        return engine != nullptr ? engine->Internals().steam.get() : nullptr;
    }
    /// The acoustic scene, made when the first geometry or spatial voice needs it.
    steam::Scene* AcousticScene() {
        if (scene == nullptr && Steam() != nullptr) {
            // Its reverb plays on the effects bus.
            scene = steam::Scene::Create(*Steam(), Engine(),
                                         reinterpret_cast<ma_node*>(engine->Internals().Group(Bus::Effects)));
        }
        return scene.get();
    }
    /// The voice as the acoustic scene takes it: from where it reaches the listener now.
    [[nodiscard]] steam::Scene::Voice Heard(const Voice& voice) const {
        const Arrival arrival = ArrivalOf(voice.position, voice.area, listener.position);
        return {.source = voice.source.source,
                .position = arrival.from,
                .minDistance = voice.minDistance,
                .maxDistance = voice.maxDistance,
                .node = voice.node,
                .directness = arrival.directness,
                .around = !voice.area.empty() && arrival.from == listener.position};
    }
    /// The same for a voice that miniaudio pans.
    void Pan(const Voice& voice) const {
        const Arrival arrival = ArrivalOf(voice.position, voice.area, listener.position);
        ma_sound* sound = voice.sound->Get();
        ma_sound_set_position(sound, arrival.from.x, arrival.from.y, arrival.from.z);
        ma_sound_set_directional_attenuation_factor(sound, arrival.directness);
    }
    void Simulate(std::span<const VoiceHandle> handles) {
        if (scene == nullptr) {
            return;
        }
        std::vector<steam::Scene::Voice> simulated;
        for (const VoiceHandle handle : handles) {
            Voice& voice = voices.Get(handle);
            if (voice.node != nullptr && voice.source.source != nullptr) {
                simulated.push_back(Heard(voice));
            }
        }
        scene->Simulate(listener, simulated);
    }

    AudioEngine* engine;
    std::filesystem::path root;
    steam::Scene::Listener listener;
    // The mix (ADR-0067): where it is, where it goes, and how fast; and the ducking.
    MixSnapshot mix;
    MixSnapshot mixFrom;
    MixSnapshot mixTo;
    float mixFade = 0.0f;
    float mixElapsed = 0.0f;
    float ducking = 0.0f;
    std::chrono::steady_clock::time_point lastUpdate = std::chrono::steady_clock::now();
    std::optional<float> fixedStep;
    // The score's layers (ADR-0068), their levels now and the tension they follow.
    std::vector<VoiceHandle> layers;
    std::vector<float> layerLevels;
    float layerVolume = 1.0f;
    float tension = 0.0f;
    // The acoustic scene outlives the voices, whose sources it holds.
    std::unique_ptr<steam::Scene> scene;
    double simulationMilliseconds = 0.0;
    // Voices go first: they use the data of their clips.
    core::SlotPool<Clip, ClipTag> clips;
    std::map<std::string, ClipHandle, std::less<>> clipsByPath;
    core::SlotPool<Voice, VoiceTag> voices;
    std::vector<VoiceHandle> playing;
    bool paused = false;
    /// Whether SetListener placed the listener yet: until then it stands at the world's origin, and a sound in the
    /// world would be heard from there (ADR-0192).
    bool listenerPlaced = false;
};

Arrival ArrivalOf(const glm::vec3& position, std::span<const SoundBox> area, const glm::vec3& listener) {
    if (area.empty()) {
        constexpr float kHead = 0.5f;
        return {.from = position, .directness = std::min(glm::distance(position, listener) / kHead, 1.0f)};
    }
    Arrival nearest;
    float least = std::numeric_limits<float>::max();
    for (const SoundBox& box : area) {
        const glm::vec3 half = 0.5f * glm::abs(box.size);
        const glm::vec3 center = position + box.center;
        const glm::vec3 from = glm::clamp(listener, center - half, center + half);
        const glm::vec3 offset = from - listener;
        const float distance = glm::length(offset);
        if (distance >= least) {
            continue;
        }
        least = distance;
        if (distance <= 0.0f) {
            return {.from = listener, .directness = 0.0f};
        }
        // Half its size across the way to it, on average: seen wide it surrounds, seen small it is a point.
        const glm::vec3 way = offset / distance;
        const float across = glm::length(half - glm::abs(way) * glm::dot(half, glm::abs(way))) / std::sqrt(2.0f);
        nearest = {.from = from, .directness = distance / (distance + across)};
    }
    return nearest;
}

SoundWorld::SoundWorld(AudioEngine* engine, std::filesystem::path root)
    : m_state(std::make_unique<State>(engine, std::move(root))) {}
SoundWorld::SoundWorld(SoundWorld&&) noexcept = default;
SoundWorld& SoundWorld::operator=(SoundWorld&&) noexcept = default;
SoundWorld::~SoundWorld() = default;

core::Result<ClipHandle> SoundWorld::Load(std::string_view path, const ClipOptions& options) {
    DAI_PROFILE_SCOPE("audio::LoadSound");
    State& state = *m_state;
    if (const auto found = state.clipsByPath.find(path); found != state.clipsByPath.end()) {
        return found->second;
    }

    const std::filesystem::path file = state.root / path;
    if (std::error_code error; !std::filesystem::is_regular_file(file, error)) {
        return tl::unexpected(
            core::Error{core::ErrorCode::NotFound, kModule, std::format("Missing sound '{}'", file.generic_string())});
    }

    if (const ma_result result = ProbeFile(file); result != MA_SUCCESS) {
        return tl::unexpected(
            AudioError(core::ErrorCode::ParseError, std::format("Cannot read '{}'", file.generic_string()), result));
    }

    State::Clip clip{file, options.stream, nullptr};
    if (ma_engine* engine = state.Engine(); engine != nullptr && !options.stream) {
        auto source = std::make_unique<Sound>();
        const ma_result result = InitFromFile(engine, file, MA_SOUND_FLAG_DECODE, nullptr, source->Get());
        if (result != MA_SUCCESS) {
            return tl::unexpected(AudioError(core::ErrorCode::ParseError,
                                             std::format("Cannot read '{}'", file.generic_string()), result));
        }
        source->MarkInitialized();
        clip.source = std::move(source);
    }
    const ClipHandle handle = state.clips.Insert(std::move(clip));
    state.clipsByPath.emplace(std::string(path), handle);
    return handle;
}

std::size_t SoundWorld::ClipCount() const {
    return m_state->clips.Size();
}

VoiceHandle SoundWorld::Play(ClipHandle clip, const PlayOptions& options) {
    State& state = *m_state;
    ma_engine* engine = state.Engine();
    State::Clip* found = state.clips.TryGet(clip);
    // Paused, a loop waits for the pause to end (a level's sounds, made while it is built behind a menu); a sound
    // played once is not heard.
    if (engine == nullptr || found == nullptr || (state.paused && !options.loop) || state.voices.Size() >= kMaxVoices) {
        return {};
    }

    ma_sound_group* group = state.engine->Internals().Group(options.bus);
    // With Steam Audio, a sound in the world plays into its own node, which hears it through the geometry
    // and the HRTF (ADR-0065); miniaudio pans it otherwise.
    State::Voice playing;
    if (options.position.has_value() && state.AcousticScene() != nullptr) {
        playing.node = steam::SpatialNode::Create(*state.Steam(), engine, reinterpret_cast<ma_node*>(group),
                                                  state.scene->Reverb());
    }
    auto voice = std::make_unique<Sound>();
    const bool steamed = playing.node != nullptr;
    const ma_uint32 spatial = options.position.has_value() && !steamed ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;
    ma_sound_group* into = steamed ? nullptr : group;
    const ma_result result = found->stream
                                 ? InitFromFile(engine, found->file, MA_SOUND_FLAG_STREAM | spatial, into, voice->Get())
                                 : ma_sound_init_copy(engine, found->source->Get(), spatial, into, voice->Get());
    if (result != MA_SUCCESS) {
        return {};
    }
    voice->MarkInitialized();
    if (steamed) {
        ma_node_attach_output_bus(voice->Get(), 0, playing.node->Node(), 0);
        playing.source = State::Source(state.scene.get(), state.scene->AddSource());
        playing.minDistance = std::max(options.minDistance, 0.01f);
        playing.maxDistance = options.maxDistance;
    }

    if (options.position.has_value()) {
        playing.position = *options.position;
        playing.area = options.area;
        playing.inWorld = true;
    }

    ma_sound* sound = voice->Get();
    ma_sound_set_volume(sound, options.volume);
    if (options.pitch != 1.0f) {
        ma_sound_set_pitch(sound, std::max(options.pitch, 0.05f));
    }
    ma_sound_set_looping(sound, options.loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_doppler_factor(sound, 0.0f);
    if (options.position.has_value() && !steamed) {
        ma_sound_set_attenuation_model(sound, ma_attenuation_model_inverse);
        ma_sound_set_min_distance(sound, options.minDistance);
        ma_sound_set_max_distance(sound, options.maxDistance);
    }
    playing.ducking = std::clamp(options.ducking, 0.0f, 1.0f);
    playing.volume = options.volume;
    playing.waits = options.position.has_value() && !state.listenerPlaced;
    if (options.delay > 0.0f) {
        // On the mixer's clock, so that voices played together start together.
        const ma_uint64 now = ma_engine_get_time_in_pcm_frames(engine);
        ma_sound_set_start_time_in_pcm_frames(
            voice->Get(),
            now + static_cast<ma_uint64>(options.delay * static_cast<float>(ma_engine_get_sample_rate(engine))));
    }
    playing.sound = std::move(voice);
    if (playing.inWorld && !steamed) {
        state.Pan(playing);
    }
    const VoiceHandle handle = state.voices.Insert(std::move(playing));
    if (steamed) {
        // Heard through the walls from its first sample.
        const std::array<VoiceHandle, 1> just{handle};
        state.Simulate(just);
    }
    if (!state.paused && !state.voices.Get(handle).waits &&
        ma_sound_start(state.voices.Get(handle).sound->Get()) != MA_SUCCESS) {
        state.voices.Remove(handle);
        return {};
    }
    state.playing.push_back(handle);
    if (state.engine->Internals().logging) {
        if (options.position.has_value()) {
            DAI_LOG_INFO(kModule, "Plays '{}' at {:.2f}{}, {:.1f} m away at ({:.1f}, {:.1f}, {:.1f})",
                         found->file.filename().generic_string(), options.volume, options.loop ? ", looped" : "",
                         glm::distance(*options.position, state.listener.position), options.position->x,
                         options.position->y, options.position->z);
        } else {
            DAI_LOG_INFO(kModule, "Plays '{}' at {:.2f}{}, everywhere", found->file.filename().generic_string(),
                         options.volume, options.loop ? ", looped" : "");
        }
    }
    return handle;
}

void SoundWorld::Stop(VoiceHandle voice) {
    State& state = *m_state;
    if (state.voices.Remove(voice).has_value()) {
        std::erase(state.playing, voice);
    }
}

void SoundWorld::SetPosition(VoiceHandle voice, const glm::vec3& position) {
    State& state = *m_state;
    if (State::Voice* found = state.voices.TryGet(voice)) {
        found->position = position;
        if (found->node == nullptr) {
            if (found->inWorld) {
                state.Pan(*found);
            }
        } else if (state.scene != nullptr) {
            state.scene->Place(state.listener, state.Heard(*found));
        }
    }
}

void SoundWorld::SetVolume(VoiceHandle voice, float volume) {
    if (State::Voice* found = m_state->voices.TryGet(voice)) {
        found->volume = volume;
        ma_sound_set_volume(found->sound->Get(), volume);
    }
}

float SoundWorld::Volume(VoiceHandle voice) const {
    const State::Voice* found = m_state->voices.TryGet(voice);
    return found != nullptr ? found->volume : 0.0f;
}

void SoundWorld::PlayLayers(std::span<const ClipHandle> layers, float volume) {
    StopLayers();
    State& state = *m_state;
    state.layerVolume = volume;
    for (std::size_t index = 0; index < layers.size(); ++index) {
        // The first is heard at once; the others wait for tension.
        const float level = index == 0 ? 1.0f : 0.0f;
        state.layers.push_back(
            Play(layers[index], {.volume = volume * level, .loop = true, .bus = Bus::Music, .delay = 0.05f}));
        state.layerLevels.push_back(level);
    }
}

void SoundWorld::StopLayers() {
    State& state = *m_state;
    for (const VoiceHandle voice : state.layers) {
        Stop(voice);
    }
    state.layers.clear();
    state.layerLevels.clear();
}

void SoundWorld::SetTension(float tension) {
    m_state->tension = std::clamp(tension, 0.0f, 1.0f);
}

float SoundWorld::Tension() const {
    return m_state->tension;
}

std::vector<float> SoundWorld::LayerLevels() const {
    return m_state->layerLevels;
}

bool SoundWorld::IsPlaying(VoiceHandle voice) const {
    return m_state->voices.TryGet(voice) != nullptr;
}

std::size_t SoundWorld::VoiceCount() const {
    return m_state->voices.Size();
}

void SoundWorld::SetPaused(bool paused) {
    State& state = *m_state;
    if (state.paused == paused) {
        return;
    }
    state.paused = paused;
    // Stopping keeps a sound's place: starting it again goes on from there. A sound in the world that waits for
    // the listener waits on.
    for (const VoiceHandle handle : state.playing) {
        const State::Voice& voice = state.voices.Get(handle);
        if (paused) {
            ma_sound_stop(voice.sound->Get());
        } else if (!voice.waits) {
            ma_sound_start(voice.sound->Get());
        }
    }
}

bool SoundWorld::IsPaused() const {
    return m_state->paused;
}

void SoundWorld::SetListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up) {
    State& state = *m_state;
    state.listener = {position, forward, up};
    if (ma_engine* engine = state.Engine()) {
        ma_engine_listener_set_position(engine, 0, position.x, position.y, position.z);
        ma_engine_listener_set_direction(engine, 0, forward.x, forward.y, forward.z);
        ma_engine_listener_set_world_up(engine, 0, up.x, up.y, up.z);
        for (const VoiceHandle handle : state.playing) {
            // Where a sound that fills an area comes from follows the listener.
            if (const State::Voice& voice = state.voices.Get(handle); voice.inWorld && voice.node == nullptr) {
                state.Pan(voice);
            }
        }
    }
    if (state.listenerPlaced) {
        return;
    }
    // The first time: the sounds in the world played before are heard from here, through what stands between, from
    // their first sample (ADR-0192). Started at the world's origin, a level's loops were all heard at once from
    // there for the frames before its camera placed the listener.
    state.listenerPlaced = true;
    std::vector<VoiceHandle> waiting;
    for (const VoiceHandle handle : state.playing) {
        State::Voice& voice = state.voices.Get(handle);
        if (voice.waits) {
            voice.waits = false;
            waiting.push_back(handle);
        }
    }
    state.Simulate(waiting);
    if (!state.paused) {
        for (const VoiceHandle handle : waiting) {
            ma_sound_start(state.voices.Get(handle).sound->Get());
        }
    }
}

void SoundWorld::SetFixedStep(std::optional<float> seconds) {
    m_state->fixedStep = seconds;
}

void SoundWorld::Update() {
    State& state = *m_state;
    std::erase_if(state.playing, [&state](VoiceHandle handle) {
        State::Voice& voice = state.voices.Get(handle);
        if (ma_sound_at_end(voice.sound->Get()) == MA_FALSE) {
            return false;
        }
        state.voices.Remove(handle);
        return true;
    });
    // The mix moves towards its snapshot, and the ducking towards what the loudest ducking voice asks: fast
    // down, slower back up.
    const auto now = std::chrono::steady_clock::now();
    const float seconds =
        state.fixedStep.value_or(std::min(std::chrono::duration<float>(now - state.lastUpdate).count(), 0.25f));
    state.lastUpdate = now;
    if (!state.paused) {
        state.mixElapsed = std::min(state.mixElapsed + seconds, state.mixFade);
        const float t = state.mixFade > 0.0f ? state.mixElapsed / state.mixFade : 1.0f;
        for (std::size_t bus = 0; bus < kBusCount; ++bus) {
            state.mix.buses[bus] = state.mixFrom.buses[bus] + (state.mixTo.buses[bus] - state.mixFrom.buses[bus]) * t;
        }
        // The cutoff moves in octaves, as the ear hears it.
        state.mix.lowpass = std::exp2(std::lerp(std::log2(std::max(state.mixFrom.lowpass, 1.0f)),
                                                std::log2(std::max(state.mixTo.lowpass, 1.0f)), t));
        float ducked = 0.0f;
        for (const VoiceHandle handle : state.playing) {
            ducked = std::max(ducked, state.voices.Get(handle).ducking);
        }
        const float rate = ducked > state.ducking ? 8.0f : 1.5f;
        state.ducking += (ducked - state.ducking) * std::min(seconds * rate, 1.0f);
        // Each layer past the first comes in over its share of the tension: in faster than out.
        const auto count = static_cast<float>(state.layers.size());
        for (std::size_t index = 1; index < state.layers.size(); ++index) {
            const float wanted = std::clamp(state.tension * count - static_cast<float>(index) + 0.5f, 0.0f, 1.0f);
            float& level = state.layerLevels[index];
            const float step = seconds * (wanted > level ? 0.7f : 0.3f);
            level = wanted > level ? std::min(level + step, wanted) : std::max(level - step, wanted);
            if (State::Voice* voice = state.voices.TryGet(state.layers[index])) {
                voice->volume = state.layerVolume * level;
                ma_sound_set_volume(voice->sound->Get(), voice->volume);
            }
        }
    }
    if (state.engine != nullptr) {
        AudioEngine::Impl& impl = state.engine->Internals();
        impl.mix = state.mix;
        impl.ducking = state.ducking;
        impl.ApplyVolumes();
        impl.ApplyFilter();
    }
    const auto start = std::chrono::steady_clock::now();
    state.Simulate(state.playing);
    state.simulationMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void SoundWorld::SetSnapshot(const MixSnapshot& snapshot, float fadeSeconds) {
    State& state = *m_state;
    state.mixFrom = state.mix;
    state.mixTo = snapshot;
    state.mixFade = std::max(fadeSeconds, 0.0f);
    state.mixElapsed = 0.0f;
    if (state.mixFade == 0.0f) {
        state.mix = snapshot;
    }
}

const MixSnapshot& SoundWorld::Mix() const {
    return m_state->mix;
}

float SoundWorld::Ducking() const {
    return m_state->ducking;
}

double SoundWorld::LastSimulationMilliseconds() const {
    return m_state->simulationMilliseconds;
}

double SoundWorld::WorkerMilliseconds() const {
    return m_state->scene != nullptr ? m_state->scene->RoundMilliseconds() : 0.0;
}

float SoundWorld::ReverbTime(VoiceHandle voice) const {
    const State::Voice* found = m_state->voices.TryGet(voice);
    steam::ReverbNode* reverb = found != nullptr && found->node != nullptr ? found->node->Sending() : nullptr;
    if (reverb == nullptr) {
        return 0.0f;
    }
    const steam::ReverbParams params = reverb->Params();
    return params.valid ? params.reverbTimes[1] : 0.0f;
}

bool SoundWorld::HearsGeometry() const {
    return m_state->Steam() != nullptr;
}

void SoundWorld::AddAcousticMesh(std::span<const glm::vec3> positions, std::span<const std::uint32_t> indices,
                                 const AcousticMaterial& material) {
    if (steam::Scene* scene = m_state->AcousticScene()) {
        scene->AddStatic(positions, indices, material);
    }
}

std::size_t SoundWorld::AddMovableAcousticMesh(std::span<const glm::vec3> positions,
                                               std::span<const std::uint32_t> indices, const AcousticMaterial& material,
                                               const glm::mat4& transform) {
    if (steam::Scene* scene = m_state->AcousticScene()) {
        return scene->AddMovable(positions, indices, material, transform);
    }
    return 0;
}

void SoundWorld::StartPathing(float spacing, std::filesystem::path cache) {
    if (steam::Scene* scene = m_state->AcousticScene()) {
        scene->StartPathing(spacing, std::move(cache));
    }
}

PathingState SoundWorld::Pathing() const {
    return m_state->scene != nullptr ? m_state->scene->Pathing() : PathingState::None;
}

void SoundWorld::MoveAcousticMesh(std::size_t mesh, const glm::mat4& transform) {
    if (m_state->scene != nullptr) {
        m_state->scene->Move(mesh, transform);
    }
}

AcousticMaterial AcousticMaterialOf(std::string_view surface) {
    // Steam Audio's presets (phonon's material table), by band: low, middle, high.
    if (surface == "concrete") {
        return {{0.05f, 0.07f, 0.08f}, 0.05f, {0.015f, 0.002f, 0.001f}};
    }
    if (surface == "metal") {
        return {{0.20f, 0.07f, 0.06f}, 0.05f, {0.200f, 0.025f, 0.010f}};
    }
    if (surface == "wood") {
        return {{0.11f, 0.07f, 0.06f}, 0.05f, {0.070f, 0.014f, 0.005f}};
    }
    if (surface == "glass") {
        return {{0.06f, 0.03f, 0.02f}, 0.05f, {0.060f, 0.044f, 0.011f}};
    }
    if (surface == "tile" || surface == "ceramic") {
        return {{0.01f, 0.02f, 0.02f}, 0.05f, {0.060f, 0.044f, 0.011f}};
    }
    if (surface == "cloth" || surface == "carpet" || surface == "flesh") {
        return {{0.24f, 0.69f, 0.73f}, 0.05f, {0.020f, 0.005f, 0.003f}};
    }
    if (surface == "stone" || surface == "rock") {
        return {{0.13f, 0.20f, 0.24f}, 0.05f, {0.015f, 0.002f, 0.001f}};
    }
    if (surface == "plaster") {
        return {{0.12f, 0.06f, 0.04f}, 0.05f, {0.056f, 0.056f, 0.004f}};
    }
    if (surface == "brick") {
        return {{0.03f, 0.04f, 0.07f}, 0.05f, {0.015f, 0.015f, 0.015f}};
    }
    if (surface == "gravel") {
        return {{0.60f, 0.70f, 0.80f}, 0.05f, {0.031f, 0.012f, 0.008f}};
    }
    return {};
}

} // namespace daidalos::audio
