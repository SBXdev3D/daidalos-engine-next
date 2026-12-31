// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Systems.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using namespace daidalos;
using audio::AudioEngine;
using audio::ClipHandle;
using audio::PlayOptions;
using audio::SoundWorld;

namespace {

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kChannels = 2;
constexpr std::uint32_t kBlockFrames = 4800; // A tenth of a second.

void Append(std::vector<char>& bytes, std::uint32_t value, int size) {
    for (int index = 0; index < size; ++index) {
        bytes.push_back(static_cast<char>((value >> (index * 8)) & 0xFF));
    }
}

void AppendText(std::vector<char>& bytes, const std::string& text) {
    bytes.insert(bytes.end(), text.begin(), text.end());
}

// A 440 Hz tone, in mono.
void WriteTone(const std::filesystem::path& path, float seconds) {
    const auto frames = static_cast<std::uint32_t>(seconds * kSampleRate);
    const std::uint32_t dataSize = frames * 2;
    std::vector<char> bytes;
    AppendText(bytes, "RIFF");
    Append(bytes, 36 + dataSize, 4);
    AppendText(bytes, "WAVEfmt ");
    Append(bytes, 16, 4);
    Append(bytes, 1, 2);               // PCM.
    Append(bytes, 1, 2);               // Channels.
    Append(bytes, kSampleRate, 4);     //
    Append(bytes, kSampleRate * 2, 4); // Bytes per second.
    Append(bytes, 2, 2);               // Bytes per frame.
    Append(bytes, 16, 2);              // Bits per sample.
    AppendText(bytes, "data");
    Append(bytes, dataSize, 4);
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const double phase = 2.0 * std::numbers::pi * 440.0 * frame / kSampleRate;
        Append(bytes, static_cast<std::uint32_t>(static_cast<std::int16_t>(std::sin(phase) * 20000.0)), 2);
    }
    std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

struct Levels {
    float left = 0.0f;
    float right = 0.0f;
};

class AudioTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_root = std::filesystem::temp_directory_path() / "daidalos-audio-test";
        std::filesystem::create_directories(m_root);
        WriteTone(m_root / "short.wav", 0.2f);
        WriteTone(m_root / "long.wav", 2.0f);

        audio::AudioConfig config;
        config.useDevice = false;
        config.sampleRate = kSampleRate;
        config.channels = kChannels;
        config.musicVolume = 0.25f;
        core::Result<AudioEngine> engine = AudioEngine::Create(config);
        ASSERT_TRUE(engine.has_value()) << core::Format(engine.error());
        m_engine.emplace(std::move(*engine));
        m_sounds.emplace(&*m_engine, m_root);
        // As a scene's camera places it each frame: without one, sounds in the world wait (ADR-0192).
        m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    }

    void TearDown() override {
        m_sounds.reset();
        m_engine.reset();
        std::error_code ignored;
        std::filesystem::remove_all(m_root, ignored);
    }

    ClipHandle Clip(const std::string& path, const audio::ClipOptions& options = {}) {
        const core::Result<ClipHandle> clip = m_sounds->Load(path, options);
        EXPECT_TRUE(clip.has_value()) << core::Format(clip.error());
        return clip.value_or(ClipHandle{});
    }

    // The loudest sample of each ear over the next block.
    Levels Mix() {
        std::vector<float> samples(std::size_t{kBlockFrames} * kChannels);
        m_engine->Read(samples);
        Levels levels;
        for (std::size_t index = 0; index + 1 < samples.size(); index += kChannels) {
            levels.left = std::max(levels.left, std::abs(samples[index]));
            levels.right = std::max(levels.right, std::abs(samples[index + 1]));
        }
        return levels;
    }

    std::filesystem::path m_root;
    std::optional<AudioEngine> m_engine;
    std::optional<SoundWorld> m_sounds;
};

} // namespace

TEST_F(AudioTest, MissingFileIsNotFoundAndNamesIt) {
    const core::Result<ClipHandle> clip = m_sounds->Load("nothing.wav");
    ASSERT_FALSE(clip.has_value());
    EXPECT_EQ(clip.error().code, core::ErrorCode::NotFound);
    EXPECT_NE(clip.error().message.find("nothing.wav"), std::string::npos);
}

TEST_F(AudioTest, InvalidFileIsAnErrorThatNamesIt) {
    std::ofstream(m_root / "broken.wav") << "not a sound";
    const core::Result<ClipHandle> clip = m_sounds->Load("broken.wav");
    ASSERT_FALSE(clip.has_value());
    EXPECT_NE(clip.error().message.find("broken.wav"), std::string::npos);
}

TEST_F(AudioTest, ClipIsLoadedOnce) {
    EXPECT_EQ(Clip("short.wav"), Clip("short.wav"));
    EXPECT_EQ(m_sounds->ClipCount(), 1u);
}

TEST_F(AudioTest, PlayedClipIsHeardThenItsVoiceIsReleased) {
    const audio::VoiceHandle voice = m_sounds->Play(Clip("short.wav"));
    ASSERT_TRUE(voice);
    EXPECT_GT(Mix().left, 0.1f);

    for (int block = 0; block < 4; ++block) {
        Mix();
    }
    m_sounds->Update();
    EXPECT_FALSE(m_sounds->IsPlaying(voice));
    EXPECT_EQ(m_sounds->VoiceCount(), 0u);
    EXPECT_FLOAT_EQ(Mix().left, 0.0f);
}

TEST_F(AudioTest, OneClipCanPlayTwiceAtOnce) {
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle first = m_sounds->Play(clip);
    const audio::VoiceHandle second = m_sounds->Play(clip);
    EXPECT_NE(first, second);
    EXPECT_EQ(m_sounds->VoiceCount(), 2u);
}

TEST_F(AudioTest, LoopKeepsPlayingUntilStopped) {
    const audio::VoiceHandle voice = m_sounds->Play(Clip("short.wav"), {.loop = true});
    for (int block = 0; block < 10; ++block) {
        Mix();
    }
    m_sounds->Update();
    ASSERT_TRUE(m_sounds->IsPlaying(voice));
    EXPECT_GT(Mix().left, 0.1f);

    m_sounds->Stop(voice);
    EXPECT_FALSE(m_sounds->IsPlaying(voice));
    EXPECT_FLOAT_EQ(Mix().left, 0.0f);
}

TEST_F(AudioTest, SoundOnTheRightIsLouderInTheRightEar) {
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(5.0f, 0.0f, 0.0f)});
    Mix(); // The HRTF turns towards the sound over its first blocks.
    const Levels levels = Mix();
    // Through the HRTF (ADR-0065), a 440 Hz tone at the side is about 1.8 times louder in the near ear.
    EXPECT_GT(levels.right, levels.left * 1.5f);
}

TEST_F(AudioTest, TurningAroundSwapsTheEars) {
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, -math::kForward, math::kUp);
    m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(5.0f, 0.0f, 0.0f)});
    Mix(); // The HRTF turns towards the sound over its first blocks.
    const Levels levels = Mix();
    EXPECT_GT(levels.left, levels.right * 1.5f);
}

TEST_F(AudioTest, DistantSoundIsQuieter) {
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle voice = m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -2.0f)});
    const float nearby = Mix().left;
    m_sounds->SetPosition(voice, {0.0f, 0.0f, -20.0f});
    Mix(); // Volume changes are smoothed.
    EXPECT_LT(Mix().left, nearby * 0.5f);
}

TEST_F(AudioTest, MusicBusHasItsOwnVolume) {
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle effect = m_sounds->Play(clip);
    const float full = Mix().left;
    m_sounds->Stop(effect);
    m_sounds->Play(clip, {.bus = audio::Bus::Music});
    EXPECT_NEAR(Mix().left, full * 0.25f, full * 0.05f);
}

TEST_F(AudioTest, VolumesChangeWhilePlaying) {
    m_sounds->Play(Clip("long.wav"), {.loop = true});
    const float full = Mix().left;
    m_engine->SetVolumes(0.5f, 0.5f, 1.0f);
    Mix(); // Volume changes are smoothed.
    EXPECT_NEAR(Mix().left, full * 0.25f, full * 0.05f);
}

TEST_F(AudioTest, TheGainLiftsTheWholeMix) {
    m_sounds->Play(Clip("long.wav"), {.loop = true});
    const float full = Mix().left;
    m_engine->SetGain(1.25f);
    Mix(); // Volume changes are smoothed.
    EXPECT_NEAR(Mix().left, full * 1.25f, full * 0.05f);
}

TEST_F(AudioTest, TheLimiterHoldsTheMixUnderItsCeilingAndLetsGoAfter) {
    const audio::VoiceHandle loud = m_sounds->Play(Clip("long.wav"), {.loop = true});
    const float full = Mix().left;
    ASSERT_LT(full, audio::kLimiterCeiling);
    m_engine->SetGain(4.0f);
    Mix();
    const float limited = Mix().left;
    EXPECT_LE(limited, audio::kLimiterCeiling + 1e-4f);
    EXPECT_GT(limited, audio::kLimiterCeiling * 0.9f);

    // Back under the ceiling, the mix is as loud as it was within half a second.
    m_engine->SetGain(1.0f);
    for (int block = 0; block < 5; ++block) {
        Mix();
    }
    EXPECT_NEAR(Mix().left, full, full * 0.05f);
    m_sounds->Stop(loud);
}

TEST_F(AudioTest, PausedVoicesHoldTheirPlaceAndGoOn) {
    const audio::VoiceHandle voice = m_sounds->Play(Clip("short.wav"));
    Mix();
    m_sounds->SetPaused(true);
    EXPECT_TRUE(m_sounds->IsPaused());
    Mix(); // What was already mixed ends.
    for (int block = 0; block < 10; ++block) {
        EXPECT_FLOAT_EQ(Mix().left, 0.0f);
    }
    m_sounds->Update();
    EXPECT_TRUE(m_sounds->IsPlaying(voice));
    EXPECT_FALSE(m_sounds->Play(Clip("long.wav")));

    // The 0.2 s tone had a tenth of a second left.
    m_sounds->SetPaused(false);
    EXPECT_GT(Mix().left, 0.1f);
    Mix();
    m_sounds->Update();
    EXPECT_FALSE(m_sounds->IsPlaying(voice));
}

TEST_F(AudioTest, ALoopPlayedWhilePausedWaitsForThePauseToEnd) {
    // A level's sounds are made while it is built behind a menu (ADR-0189): none is heard until the game goes on.
    m_sounds->SetPaused(true);
    const audio::VoiceHandle loop = m_sounds->Play(Clip("long.wav"), {.loop = true});
    EXPECT_TRUE(loop);
    EXPECT_FALSE(m_sounds->Play(Clip("short.wav")));
    for (int block = 0; block < 10; ++block) {
        EXPECT_FLOAT_EQ(Mix().left, 0.0f);
    }
    m_sounds->Update();
    EXPECT_TRUE(m_sounds->IsPlaying(loop));
    m_sounds->SetPaused(false);
    EXPECT_GT(Mix().left, 0.1f);
}

TEST_F(AudioTest, ASoundInTheWorldWaitsForTheListener) {
    // ADR-0192: a level's loops, started before its camera had placed the listener, were all heard at once from the
    // world's origin, for half a second.
    m_sounds.emplace(&*m_engine, m_root);
    const audio::VoiceHandle placed =
        m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f, 0.0f, -2.0f), .loop = true});
    EXPECT_TRUE(placed);
    for (int block = 0; block < 10; ++block) {
        // Silent, but for what is left of the world it replaced.
        EXPECT_LT(Mix().left, 1e-6f);
    }
    m_sounds->Update();
    EXPECT_TRUE(m_sounds->IsPlaying(placed));
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    EXPECT_GT(Mix().left, 0.01f);

    // A sound with no place in the world, the score, plays at once.
    m_sounds.emplace(&*m_engine, m_root);
    m_sounds->Play(Clip("long.wav"), {.loop = true});
    EXPECT_GT(Mix().left, 0.1f);
}

TEST_F(AudioTest, DestroyingTheWorldSilencesIt) {
    m_sounds->Play(Clip("long.wav"), {.loop = true});
    EXPECT_GT(Mix().left, 0.1f);
    m_sounds.reset();
    EXPECT_FLOAT_EQ(Mix().left, 0.0f);
}

TEST_F(AudioTest, TooManyVoicesAreRefused) {
    const ClipHandle clip = Clip("long.wav");
    audio::VoiceHandle last;
    for (int count = 0; count < 100; ++count) {
        last = m_sounds->Play(clip);
    }
    EXPECT_FALSE(last);
    EXPECT_EQ(m_sounds->VoiceCount(), 64u);
}

TEST_F(AudioTest, NullClipPlaysNothing) {
    EXPECT_FALSE(m_sounds->Play(ClipHandle{}));
}

TEST_F(AudioTest, EmitterMovesItsVoiceToItsEntity) {
    ecs::World world;
    const ecs::Entity entity = world.Create();
    world.Add<ecs::LocalTransform>(entity).translation = glm::vec3(5.0f, 0.0f, 0.0f);
    ecs::PropagateTransforms(world);
    world.Add<scene::SoundEmitter>(entity,
                                   m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(-5.0f, 0.0f, 0.0f)}));

    scene::SyncSoundEmitters(world, *m_sounds);
    Mix(); // Panning is smoothed.
    const Levels levels = Mix();
    EXPECT_GT(levels.right, levels.left * 1.5f);
}

TEST_F(AudioTest, DemoMusicStreamsFromOgg) {
    const std::filesystem::path music = DAI_FACTORY_MUSIC;
    ASSERT_TRUE(std::filesystem::exists(music));
    std::filesystem::copy_file(music, m_root / "music.ogg");
    m_sounds->Play(Clip("music.ogg", {.stream = true}), {.loop = true});
    float loudest = 0.0f;
    // miniaudio decodes streams on its own thread, and the piece starts softly.
    for (int block = 0; block < 400 && loudest <= 0.0f; ++block) {
        loudest = std::max(loudest, Mix().left);
    }
    EXPECT_GT(loudest, 0.0f);
}

TEST_F(AudioTest, StreamedInvalidFileIsAnErrorToo) {
    std::ofstream(m_root / "broken.ogg") << "not a sound";
    EXPECT_FALSE(m_sounds->Load("broken.ogg", {.stream = true}).has_value());
}

TEST(SilentSoundWorld, StillReportsMissingFilesAndPlaysNothing) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-silent-audio-test";
    std::filesystem::create_directories(root);
    WriteTone(root / "tone.wav", 0.1f);
    {
        SoundWorld sounds(nullptr, root);
        EXPECT_FALSE(sounds.Load("nothing.wav").has_value());
        const core::Result<ClipHandle> clip = sounds.Load("tone.wav");
        ASSERT_TRUE(clip.has_value());
        const audio::VoiceHandle voice = sounds.Play(*clip);
        EXPECT_FALSE(voice);
        sounds.Stop(voice);
        sounds.SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
        sounds.Update();
        EXPECT_EQ(sounds.VoiceCount(), 0u);
    }
    std::filesystem::remove_all(root);
}

namespace {

// A square of wall across the z axis at z, two triangles, 4 meters wide and high.
void AddWall(std::vector<glm::vec3>& positions, std::vector<std::uint32_t>& indices, float z) {
    const auto first = static_cast<std::uint32_t>(positions.size());
    positions.insert(positions.end(), {{-2.0f, -2.0f, z}, {2.0f, -2.0f, z}, {2.0f, 2.0f, z}, {-2.0f, 2.0f, z}});
    indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
}

} // namespace

TEST_F(AudioTest, AWallMuffles) {
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle voice = m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -4.0f)});
    m_sounds->Update();
    Mix();
    const float open = Mix().left;
    m_sounds->Stop(voice);

    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddWall(positions, indices, -2.0f);
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -4.0f)});
    m_sounds->Update();
    Mix();
    const float walled = Mix().left;
    RecordProperty("open", std::to_string(open));
    RecordProperty("walled", std::to_string(walled));
    EXPECT_LT(walled, open * 0.2f);
}

TEST_F(AudioTest, AWallAddedLaterJoinsTheOthers) {
    // The static meshes are traced as one mesh (ADR-0168), made again when another comes: a wall out of the way
    // hides nothing, and a wall added after it, of another material, muffles as it would alone.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    const ClipHandle clip = Clip("long.wav");
    std::vector<glm::vec3> aside;
    std::vector<std::uint32_t> asideIndices;
    AddWall(aside, asideIndices, 30.0f);
    m_sounds->AddAcousticMesh(aside, asideIndices, audio::AcousticMaterialOf("wood"));
    const audio::VoiceHandle voice = m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -4.0f)});
    m_sounds->Update();
    Mix();
    const float open = Mix().left;
    m_sounds->Stop(voice);

    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddWall(positions, indices, -2.0f);
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -4.0f)});
    m_sounds->Update();
    Mix();
    const float walled = Mix().left;
    RecordProperty("open", std::to_string(open));
    RecordProperty("walled", std::to_string(walled));
    EXPECT_GT(open, 0.01f);
    EXPECT_LT(walled, open * 0.2f);
}

TEST_F(AudioTest, ASoundOutOfHearingIsTracedAgainOnceItComesBack) {
    // Nothing is traced for a sound faded out by its distance (ADR-0168). Brought back behind a wall, it is
    // muffled at once: what hides it is found again.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    const ClipHandle clip = Clip("long.wav");
    const glm::vec3 behindTheWall(0.0f, 0.0f, -4.0f);
    const audio::PlayOptions inReach{.position = behindTheWall, .loop = true, .maxDistance = 10.0f};
    const audio::VoiceHandle reference = m_sounds->Play(clip, inReach);
    m_sounds->Update();
    Mix();
    const float open = Mix().left;
    m_sounds->Stop(reference);

    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddWall(positions, indices, -2.0f);
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    audio::PlayOptions outOfReach = inReach;
    outOfReach.position = glm::vec3(0.0f, 0.0f, -60.0f);
    const audio::VoiceHandle voice = m_sounds->Play(clip, outOfReach);
    m_sounds->Update();
    Mix();
    EXPECT_FLOAT_EQ(Mix().left, 0.0f);

    m_sounds->SetPosition(voice, behindTheWall);
    m_sounds->Update();
    Mix();
    const float walled = Mix().left;
    RecordProperty("open", std::to_string(open));
    RecordProperty("walled", std::to_string(walled));
    EXPECT_GT(open, 0.01f);
    EXPECT_LT(walled, open * 0.2f);
}

TEST_F(AudioTest, ASoundBehindADoorIsMuffledUntilItOpens) {
    // The completion criterion of Phase 12 (ADR-0065): a closed metal door lets little through; swung out of
    // the way, the sound comes through.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddWall(positions, indices, 0.0f);
    const std::size_t door = m_sounds->AddMovableAcousticMesh(positions, indices, audio::AcousticMaterialOf("metal"),
                                                              glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -2.0f}));
    m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f, 0.0f, -4.0f), .loop = true});
    m_sounds->Update();
    Mix();
    const float closed = Mix().left;
    m_sounds->MoveAcousticMesh(door, glm::translate(glm::mat4(1.0f), {10.0f, 0.0f, -2.0f}));
    m_sounds->Update();
    Mix();
    const float opened = Mix().left;
    RecordProperty("closed", std::to_string(closed));
    RecordProperty("opened", std::to_string(opened));
    EXPECT_LT(closed, opened * 0.3f);
    EXPECT_GT(closed, 0.0f);
}

namespace {

// A quad of four corners, two triangles, facing both ways.
void AddQuad(std::vector<glm::vec3>& positions, std::vector<std::uint32_t>& indices, glm::vec3 a, glm::vec3 b,
             glm::vec3 c, glm::vec3 d) {
    const auto first = static_cast<std::uint32_t>(positions.size());
    positions.insert(positions.end(), {a, b, c, d});
    indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
}

// Six faces of a box.
void AddRoom(std::vector<glm::vec3>& positions, std::vector<std::uint32_t>& indices, glm::vec3 low, glm::vec3 high) {
    const auto at = [&](int x, int y, int z) {
        return glm::vec3(x != 0 ? high.x : low.x, y != 0 ? high.y : low.y, z != 0 ? high.z : low.z);
    };
    AddQuad(positions, indices, at(0, 0, 0), at(1, 0, 0), at(1, 0, 1), at(0, 0, 1));
    AddQuad(positions, indices, at(0, 1, 0), at(0, 1, 1), at(1, 1, 1), at(1, 1, 0));
    AddQuad(positions, indices, at(0, 0, 0), at(0, 1, 0), at(1, 1, 0), at(1, 0, 0));
    AddQuad(positions, indices, at(0, 0, 1), at(1, 0, 1), at(1, 1, 1), at(0, 1, 1));
    AddQuad(positions, indices, at(0, 0, 0), at(0, 0, 1), at(0, 1, 1), at(0, 1, 0));
    AddQuad(positions, indices, at(1, 0, 0), at(1, 1, 0), at(1, 1, 1), at(1, 0, 1));
}

} // namespace

TEST_F(AudioTest, ARoomRingsAfterTheSoundStops) {
    // In a closed concrete room, reflections traced around the listener give a reverb (ADR-0066): after the
    // sound stops, its tail goes on.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddRoom(positions, indices, {-6.0f, -2.0f, -8.0f}, {6.0f, 4.0f, 4.0f});
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    const audio::VoiceHandle voice =
        m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f, 0.0f, -4.0f), .loop = true});
    // The worker traces the room in its own time.
    for (int round = 0; round < 20; ++round) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    for (int block = 0; block < 5; ++block) {
        Mix();
    }
    m_sounds->Stop(voice);
    Mix(); // The voices' last block.
    const float tail = Mix().left;
    RecordProperty("tail", std::to_string(tail));
    EXPECT_GT(tail, 0.001f);
}

TEST_F(AudioTest, ASoundFadesOutPastTwiceItsMaximumDistance) {
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle voice = m_sounds->Play(
        clip, {.position = glm::vec3(0.0f, 0.0f, -30.0f), .loop = true, .minDistance = 2.0f, .maxDistance = 20.0f});
    m_sounds->Update();
    Mix();
    const float far = Mix().left;
    m_sounds->SetPosition(voice, {0.0f, 0.0f, -45.0f});
    m_sounds->Update();
    for (int block = 0; block < 3; ++block) {
        Mix(); // The node's block of latency, and the change smoothed.
    }
    const float gone = Mix().left;
    RecordProperty("far", std::to_string(far));
    RecordProperty("gone", std::to_string(gone));
    EXPECT_GT(far, 0.001f) << "past the maximum, still heard";
    EXPECT_LT(gone, 1.0e-4f) << "past twice the maximum, silent";
    // Nothing is worked out for it out there; back in reach, it is as loud as it was.
    for (int block = 0; block < 10; ++block) {
        Mix();
    }
    m_sounds->SetPosition(voice, {0.0f, 0.0f, -30.0f});
    m_sounds->Update();
    for (int block = 0; block < 4; ++block) {
        Mix();
    }
    EXPECT_NEAR(Mix().left, far, far * 0.1f);
}

TEST_F(AudioTest, ASoundThatFillsAnAreaIsEvenInsideIt) {
    // ADR-0234: rain on a garden is around her, not in its middle.
    const audio::SoundBox garden{.size = {40.0f, 10.0f, 20.0f}};
    const std::vector<audio::SoundBox> area{garden};
    const auto levels = [&](const std::optional<glm::vec3>& position, const std::vector<audio::SoundBox>& fills) {
        const audio::VoiceHandle voice =
            m_sounds->Play(Clip("long.wav"),
                           {.position = position, .volume = 0.3f, .loop = true, .minDistance = 12.0f, .area = fills});
        for (int block = 0; block < 4; ++block) {
            m_sounds->Update();
            Mix();
        }
        const Levels heard = Mix();
        m_sounds->Stop(voice);
        for (int block = 0; block < 20; ++block) {
            Mix();
        }
        return heard;
    };
    const Levels everywhere = levels(std::nullopt, {});
    // Its middle to her left, to her right, and behind her.
    for (const glm::vec3& middle : {glm::vec3(-8.0f, 3.0f, 0.0f), glm::vec3(8.0f, 3.0f, 0.0f), glm::vec3(4, 0, 9)}) {
        const Levels point = levels(middle, {});
        const Levels filled = levels(middle, area);
        EXPECT_NEAR(filled.left, filled.right, filled.left * 0.01f);
        EXPECT_NEAR(filled.left, everywhere.left, everywhere.left * 0.1f) << "as loud as it is";
        EXPECT_GT(std::abs(point.left - point.right), point.left * 0.1f) << "a point is on one side";
    }
    // Outside, far to the left of it, it is on her right.
    const Levels outside = levels(glm::vec3(60.0f, 0.0f, 0.0f), area);
    EXPECT_GT(outside.right, outside.left * 1.1f);
}

TEST_F(AudioTest, TheMixFavorsNeitherEar) {
    // ADR-0234: every way a sound takes to the ears is as loud in both for what is in the middle, and mirrored for
    // what is on one side: the HRTF, the panner, the world's muffling, the reverb, and the buses without a place.
    // Noise, since one tone meets one notch of an ear.
    {
        std::vector<char> bytes;
        const std::uint32_t frames = kSampleRate * 2;
        AppendText(bytes, "RIFF");
        Append(bytes, 36 + (frames * 2), 4);
        AppendText(bytes, "WAVEfmt ");
        Append(bytes, 16, 4);
        Append(bytes, 1, 2);
        Append(bytes, 1, 2);
        Append(bytes, kSampleRate, 4);
        Append(bytes, kSampleRate * 2, 4);
        Append(bytes, 2, 2);
        Append(bytes, 16, 2);
        AppendText(bytes, "data");
        Append(bytes, frames * 2, 4);
        std::uint32_t state = 1;
        for (std::uint32_t frame = 0; frame < frames; ++frame) {
            state = (state * 1664525U) + 1013904223U;
            Append(bytes, state >> 18U, 2); // From 0 to a quarter of full scale: its middle is taken out by the mix.
        }
        std::ofstream(m_root / "noise.wav", std::ios::binary)
            .write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    // How much louder the left ear is, in decibels.
    const auto balance = [this](const audio::PlayOptions& options) {
        const audio::VoiceHandle voice = m_sounds->Play(Clip("noise.wav"), options);
        for (int block = 0; block < 6; ++block) {
            m_sounds->Update();
            Mix();
        }
        std::vector<float> samples(std::size_t{kBlockFrames} * kChannels * 16);
        m_engine->Read(samples);
        std::array<double, 2> mean{};
        std::array<double, 2> power{};
        const double frames = static_cast<double>(samples.size()) / 2.0;
        for (std::size_t index = 0; index < samples.size(); ++index) {
            mean[index % 2] += samples[index] / frames;
        }
        for (std::size_t index = 0; index < samples.size(); ++index) {
            const double value = samples[index] - mean[index % 2];
            power[index % 2] += value * value;
        }
        m_sounds->Stop(voice);
        for (int block = 0; block < 10; ++block) {
            Mix();
        }
        EXPECT_GT(power[0], 0.0);
        return 10.0 * std::log10(power[0] / power[1]);
    };
    for (const bool steam : {true, false}) {
        if (!steam) {
            m_sounds.reset();
            m_engine.reset();
            core::Result<AudioEngine> engine = AudioEngine::Create(
                {.useDevice = false, .steamAudio = false, .sampleRate = kSampleRate, .channels = kChannels});
            ASSERT_TRUE(engine.has_value()) << core::Format(engine.error());
            m_engine.emplace(std::move(*engine));
            m_sounds.emplace(&*m_engine, m_root);
            m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
        }
        for (const glm::vec3& place : {glm::vec3(0, 0, -4), glm::vec3(0, 0, 4), glm::vec3(0, 4, 0.01f),
                                       glm::vec3(0, -1.6f, 0.01f), glm::vec3(0, 2, -3), glm::vec3(0, -2, 3)}) {
            const double level = balance({.position = place, .volume = 0.5f, .loop = true});
            RecordProperty(std::format("steam{}_{}_{}_{}", steam, place.x, place.y, place.z), std::to_string(level));
            EXPECT_NEAR(level, 0.0, 0.1) << steam << " (" << place.x << ", " << place.y << ", " << place.z << ")";
        }
        for (const glm::vec3& place : {glm::vec3(-4, 0, 0), glm::vec3(-3, 0, -3), glm::vec3(-3, 2, 3)}) {
            const double left = balance({.position = place, .volume = 0.5f, .loop = true});
            const double right = balance({.position = place * glm::vec3(-1, 1, 1), .volume = 0.5f, .loop = true});
            EXPECT_GT(left, 1.0);
            EXPECT_NEAR(left, -right, 0.1) << steam << " (" << place.x << ", " << place.y << ", " << place.z << ")";
        }
        for (const audio::Bus bus :
             {audio::Bus::Effects, audio::Bus::Music, audio::Bus::Ambience, audio::Bus::Interface}) {
            EXPECT_NEAR(balance({.volume = 0.5f, .loop = true, .bus = bus}), 0.0, 0.01);
        }
        m_sounds->SetSnapshot({.lowpass = 900.0f}, 0.0f);
        EXPECT_NEAR(balance({.volume = 0.5f, .loop = true}), 0.0, 0.01);
        m_sounds->SetSnapshot({}, 0.0f);
    }
}

TEST_F(AudioTest, WithoutSteamAudioAnAreaIsEvenInsideItToo) {
    m_sounds.reset();
    m_engine.reset();
    core::Result<AudioEngine> engine = AudioEngine::Create(
        {.useDevice = false, .steamAudio = false, .sampleRate = kSampleRate, .channels = kChannels});
    ASSERT_TRUE(engine.has_value()) << core::Format(engine.error());
    m_engine.emplace(std::move(*engine));
    m_sounds.emplace(&*m_engine, m_root);
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(-8.0f, 0.0f, 0.0f),
                                      .volume = 0.3f,
                                      .loop = true,
                                      .area = {{.size = {40.0f, 10.0f, 20.0f}}}});
    Mix();
    const Levels inside = Mix();
    EXPECT_GT(inside.left, 0.05f);
    EXPECT_NEAR(inside.left, inside.right, inside.left * 0.01f);
    // She walks out of it, far to its right: it is on her left.
    m_sounds->SetListener({60.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    for (int block = 0; block < 4; ++block) {
        Mix();
    }
    const Levels outside = Mix();
    EXPECT_GT(outside.left, outside.right * 1.1f);
}

TEST_F(AudioTest, AWallAtHerBackDoesNotMuffleWhatIsAroundHer) {
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddQuad(positions, indices, {-10.0f, -2.0f, 0.1f}, {10.0f, -2.0f, 0.1f}, {10.0f, 4.0f, 0.1f}, {-10.0f, 4.0f, 0.1f});
    const auto level = [&] {
        const audio::VoiceHandle voice = m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f, 0.0f, 5.0f),
                                                                           .volume = 0.3f,
                                                                           .loop = true,
                                                                           .area = {{.size = glm::vec3(12.0f)}}});
        for (int block = 0; block < 4; ++block) {
            m_sounds->Update();
            Mix();
        }
        const float heard = Mix().left;
        m_sounds->Stop(voice);
        for (int block = 0; block < 20; ++block) {
            Mix();
        }
        return heard;
    };
    const float open = level();
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    EXPECT_NEAR(level(), open, open * 0.05f);
}

TEST(ArrivalTest, AnAreaIsHeardFromItsNearestPointAndNarrowsWithDistance) {
    const std::vector<audio::SoundBox> area{{.size = {40.0f, 10.0f, 20.0f}},
                                            {.center = {15.0f, 0.0f, 20.0f}, .size = {10.0f, 10.0f, 20.0f}}};
    const glm::vec3 place(100.0f, 0.0f, 0.0f);
    const auto at = [&](const glm::vec3& listener) { return audio::ArrivalOf(place, area, listener); };
    // In either box.
    for (const glm::vec3& inside : {glm::vec3(85.0f, 1.0f, 5.0f), glm::vec3(115.0f, 1.0f, 25.0f)}) {
        EXPECT_EQ(at(inside).from, inside);
        EXPECT_FLOAT_EQ(at(inside).directness, 0.0f);
    }
    EXPECT_EQ(at({70.0f, 1.0f, 5.0f}).from, glm::vec3(80.0f, 1.0f, 5.0f));
    // It grows into a direction as she walks away, without a jump at the edge.
    float last = 0.0f;
    for (const float away : {0.01f, 1.0f, 5.0f, 20.0f, 200.0f}) {
        const float directness = at({80.0f - away, 0.0f, 0.0f}).directness;
        EXPECT_GT(directness, last);
        last = directness;
    }
    EXPECT_LT(at({79.99f, 0.0f, 0.0f}).directness, 0.01f);
    EXPECT_GT(last, 0.9f);
    // A point is one, but for the last half a meter.
    EXPECT_FLOAT_EQ(audio::ArrivalOf(place, {}, {99.0f, 0.0f, 0.0f}).directness, 1.0f);
    EXPECT_FLOAT_EQ(audio::ArrivalOf(place, {}, {99.75f, 0.0f, 0.0f}).directness, 0.5f);
    EXPECT_FLOAT_EQ(audio::ArrivalOf(place, {}, place).directness, 0.0f);
}

TEST_F(AudioTest, ASoundOutsideAClosedRoomDoesNotRingInIt) {
    // The listener's room rings with what is played in it (ARoomRingsAfterTheSoundStops), not with what is played
    // beyond its walls.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddRoom(positions, indices, {-6.0f, -2.0f, -8.0f}, {6.0f, 4.0f, 4.0f});
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    const auto level = [this](const glm::vec3& position) {
        const audio::VoiceHandle voice = m_sounds->Play(
            Clip("long.wav"), {.position = position, .loop = true, .minDistance = 1.0f, .maxDistance = 40.0f});
        for (int round = 0; round < 20; ++round) {
            m_sounds->Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        float loudest = 0.0f;
        for (int block = 0; block < 5; ++block) {
            loudest = std::max(loudest, Mix().left);
        }
        m_sounds->Stop(voice);
        for (int block = 0; block < 40; ++block) {
            Mix(); // Until its tail has died.
        }
        return loudest;
    };
    const float inside = level({0.0f, 0.0f, -4.0f});
    const float outside = level({0.0f, 0.0f, -14.0f});
    RecordProperty("inside", std::to_string(inside));
    RecordProperty("outside", std::to_string(outside));
    EXPECT_LT(outside, inside * 0.05f);
}

TEST_F(AudioTest, SoundFindsTheWayAroundAWall) {
    // A wall between the sound and the listener, with an opening to the side: muffled through the wall, the sound
    // also comes around once the paths are baked (ADR-0066).
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    // A floor for the probes, 1.5 m below the ears; a wall across it from x = -10 to 2, leaving 2 to 10 open.
    AddQuad(positions, indices, {-10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, 10.0f},
            {-10.0f, -1.5f, 10.0f});
    AddQuad(positions, indices, {-10.0f, -1.5f, -3.0f}, {2.0f, -1.5f, -3.0f}, {2.0f, 3.0f, -3.0f},
            {-10.0f, 3.0f, -3.0f});
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    const ClipHandle clip = Clip("long.wav");
    const auto level = [&] {
        const audio::VoiceHandle voice = m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -6.0f), .loop = true});
        for (int round = 0; round < 8; ++round) {
            m_sounds->Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        Mix();
        const float heard = Mix().left;
        m_sounds->Stop(voice);
        return heard;
    };
    const float muffled = level();
    m_sounds->StartPathing(1.0f);
    for (int wait = 0; wait < 600 && m_sounds->Pathing() == audio::PathingState::Baking; ++wait) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    ASSERT_EQ(m_sounds->Pathing(), audio::PathingState::Ready);
    const float around = level();
    RecordProperty("muffled", std::to_string(muffled));
    RecordProperty("around", std::to_string(around));
    EXPECT_GT(around, muffled * 2.0f);
}

TEST_F(AudioTest, AWayAroundOnOneSideMirrorsTheOther) {
    // A thick wall before her, open on the right in one world and on the left in the other: the sound comes from the
    // open side, and as much from one as from the other (ADR-0234).
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::array<Levels, 2> heard{};
    for (std::size_t world = 0; world < heard.size(); ++world) {
        const float side = world == 0 ? 1.0f : -1.0f;
        m_sounds.emplace(&*m_engine, m_root);
        std::vector<glm::vec3> positions;
        std::vector<std::uint32_t> indices;
        AddQuad(positions, indices, {-10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, 10.0f},
                {-10.0f, -1.5f, 10.0f});
        for (const float z : {-3.0f, -3.2f, -3.4f}) {
            AddQuad(positions, indices, {-10.0f * side, -1.5f, z}, {2.0f * side, -1.5f, z}, {2.0f * side, 3.0f, z},
                    {-10.0f * side, 3.0f, z});
        }
        m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
        m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
        m_sounds->StartPathing(1.0f);
        for (int wait = 0; wait < 600 && m_sounds->Pathing() == audio::PathingState::Baking; ++wait) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        ASSERT_EQ(m_sounds->Pathing(), audio::PathingState::Ready);
        m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f, 0.0f, -6.0f), .loop = true});
        for (int round = 0; round < 8; ++round) {
            m_sounds->Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        for (int block = 0; block < 4; ++block) {
            Mix();
        }
        heard[world] = Mix();
        RecordProperty(std::format("left{}", world), std::to_string(heard[world].left));
        RecordProperty(std::format("right{}", world), std::to_string(heard[world].right));
    }
    EXPECT_GT(heard[0].right, heard[0].left * 1.02f) << "from the opening on the right";
    EXPECT_GT(heard[1].left, heard[1].right * 1.02f) << "from the opening on the left";
    EXPECT_NEAR(heard[0].right, heard[1].left, heard[0].right * 0.1f);
    EXPECT_NEAR(heard[0].left, heard[1].right, heard[0].left * 0.1f);
}

TEST_F(AudioTest, AKeptBakeIsReadBackForTheSameGeometryAndRemadeForOther) {
    // ADR-0141: the paths baked once are kept in a file, read back by a world of the same geometry, and baked again
    // when the geometry changed. Read back, they still bring the sound around the wall.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    const std::filesystem::path cache = m_root / "room.paths";
    const auto build = [&](audio::SoundWorld& sounds, float wallEnd) {
        std::vector<glm::vec3> positions;
        std::vector<std::uint32_t> indices;
        AddQuad(positions, indices, {-10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, -10.0f}, {10.0f, -1.5f, 10.0f},
                {-10.0f, -1.5f, 10.0f});
        AddQuad(positions, indices, {-10.0f, -1.5f, -3.0f}, {wallEnd, -1.5f, -3.0f}, {wallEnd, 3.0f, -3.0f},
                {-10.0f, 3.0f, -3.0f});
        sounds.AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
        sounds.SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
        sounds.StartPathing(1.0f, cache);
        for (int wait = 0; wait < 600 && sounds.Pathing() == audio::PathingState::Baking; ++wait) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return sounds.Pathing();
    };
    const auto kept = [&] {
        std::ifstream file(cache, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    };

    ASSERT_EQ(build(*m_sounds, 2.0f), audio::PathingState::Ready);
    const std::string first = kept();
    ASSERT_FALSE(first.empty());
    const auto written = std::filesystem::last_write_time(cache);

    // The same room again, in a new world: read back, the file untouched, and the sound comes around the wall.
    m_sounds.emplace(&*m_engine, m_root);
    ASSERT_EQ(build(*m_sounds, 2.0f), audio::PathingState::Ready);
    EXPECT_EQ(std::filesystem::last_write_time(cache), written);
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle voice = m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -6.0f), .loop = true});
    for (int round = 0; round < 8; ++round) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    Mix();
    const float around = Mix().left;
    m_sounds->Stop(voice);
    RecordProperty("around", std::to_string(around));
    EXPECT_GT(around, 0.0f);

    // A longer wall is other geometry: baked again, and kept anew.
    m_sounds.emplace(&*m_engine, m_root);
    ASSERT_EQ(build(*m_sounds, 4.0f), audio::PathingState::Ready);
    EXPECT_NE(kept().substr(0, 16), first.substr(0, 16));
}

TEST_F(AudioTest, ASnapshotMufflesTheWorldButNotTheMusic) {
    // A snapshot with a low cutoff (ADR-0067): the world's sounds lose their 440 Hz tone; music keeps it.
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle effect = m_sounds->Play(clip, {.loop = true});
    m_sounds->Update();
    Mix();
    const float clear = Mix().left;
    m_sounds->SetSnapshot({.lowpass = 100.0f}, 0.0f);
    m_sounds->Update();
    Mix();
    const float muffled = Mix().left;
    m_sounds->Stop(effect);
    m_sounds->Play(clip, {.loop = true, .bus = audio::Bus::Music});
    m_sounds->Update();
    Mix();
    const float music = Mix().left;
    RecordProperty("clear", std::to_string(clear));
    RecordProperty("muffled", std::to_string(muffled));
    EXPECT_LT(muffled, clear * 0.3f);
    EXPECT_GT(music, 0.05f);
}

TEST_F(AudioTest, AStingerDucksTheMusic) {
    const ClipHandle clip = Clip("long.wav");
    m_sounds->Play(clip, {.loop = true, .bus = audio::Bus::Music});
    m_sounds->Update();
    Mix();
    const float alone = Mix().left;
    const audio::VoiceHandle stinger = m_sounds->Play(Clip("long.wav"), {.volume = 0.0f, .ducking = 0.8f});
    for (int frame = 0; frame < 30; ++frame) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Mix();
    const float ducked = Mix().left;
    EXPECT_GT(m_sounds->Ducking(), 0.5f);
    EXPECT_LT(ducked, alone * 0.5f);
    m_sounds->Stop(stinger);
}

TEST_F(AudioTest, LayersComeInAsTensionRises) {
    // A score of three layers (ADR-0068): calm, only the first; at full tension, all three.
    const ClipHandle clip = Clip("long.wav");
    const std::array<ClipHandle, 3> layers{clip, clip, clip};
    m_sounds->PlayLayers(layers);
    m_sounds->Update();
    EXPECT_EQ(m_sounds->LayerLevels(), (std::vector<float>{1.0f, 0.0f, 0.0f}));
    m_sounds->SetTension(1.0f);
    for (int frame = 0; frame < 25; ++frame) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    for (const float level : m_sounds->LayerLevels()) {
        EXPECT_FLOAT_EQ(level, 1.0f);
    }
    m_sounds->SetTension(0.4f);
    for (int frame = 0; frame < 40; ++frame) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    const std::vector<float> levels = m_sounds->LayerLevels();
    EXPECT_FLOAT_EQ(levels[1], 0.7f);
    EXPECT_FLOAT_EQ(levels[2], 0.0f);
}

TEST_F(AudioTest, AHumDiesWithItsLight) {
    // An emitter that follows its entity's light (ADR-0068) sounds as bright as it shines.
    ecs::World world;
    const ecs::Entity entity = world.Create();
    world.Add<ecs::LocalTransform>(entity);
    ecs::PropagateTransforms(world);
    const audio::VoiceHandle voice = m_sounds->Play(Clip("long.wav"), {.position = glm::vec3(0.0f), .volume = 0.5f});
    world.Add<scene::SoundEmitter>(entity, voice, 0.5f, true);
    world.Add<scene::LightState>(entity).factor = 0.2f;
    scene::SyncSoundEmitters(world, *m_sounds);
    EXPECT_FLOAT_EQ(m_sounds->Volume(voice), 0.1f);
    world.Get<scene::LightState>(entity).factor = 0.0f;
    scene::SyncSoundEmitters(world, *m_sounds);
    EXPECT_FLOAT_EQ(m_sounds->Volume(voice), 0.0f);
}

TEST_F(AudioTest, ASoundInAnotherRoomRingsInThatRoom) {
    // ADR-0154: a sound behind walls takes the reverb of the room it is in, not the listener's. The listener is in
    // a small concrete room; a sound in a big hall beyond rings longer than a sound beside the listener.
    if (!m_sounds->HearsGeometry()) {
        GTEST_SKIP() << "Steam Audio did not start";
    }
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddRoom(positions, indices, {-1.5f, -1.5f, -1.5f}, {1.5f, 1.5f, 1.5f});
    AddRoom(positions, indices, {-12.0f, -5.0f, -42.0f}, {12.0f, 5.0f, -18.0f});
    m_sounds->AddAcousticMesh(positions, indices, audio::AcousticMaterialOf("concrete"));
    m_sounds->SetListener({0.0f, 0.0f, 0.0f}, math::kForward, math::kUp);
    const ClipHandle clip = Clip("long.wav");
    const audio::VoiceHandle beside =
        m_sounds->Play(clip, {.position = glm::vec3(0.5f, 0.0f, -0.5f), .loop = true, .maxDistance = 100.0f});
    const audio::VoiceHandle hall =
        m_sounds->Play(clip, {.position = glm::vec3(0.0f, 0.0f, -30.0f), .loop = true, .maxDistance = 100.0f});
    float besideTime = 0.0f;
    float hallTime = 0.0f;
    for (int round = 0; round < 80 && (besideTime <= 0.0f || hallTime <= besideTime * 1.5f); ++round) {
        m_sounds->Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        besideTime = m_sounds->ReverbTime(beside);
        hallTime = m_sounds->ReverbTime(hall);
    }
    RecordProperty("beside", std::to_string(besideTime));
    RecordProperty("hall", std::to_string(hallTime));
    EXPECT_GT(besideTime, 0.0f);
    EXPECT_GT(hallTime, besideTime * 1.5f);
}
