// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <string_view>

/// Parsers given files that are nearly right (ADR-0205): the class of bug that AddressSanitizer found in ADR-0091. The
/// files are the project's own, damaged by chance from a fixed seed, so that a failure comes back. A parser may refuse
/// what it is given: it must not crash, assert, or read out of bounds, which the ASan jobs see.
namespace daidalos::testing_support {

inline std::string TextOf(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

class Mutator {
public:
    explicit Mutator(std::uint32_t seed) : m_random(seed) {}

    /// One to four damages: a word or a number that is another, a piece gone, moved or doubled, bytes that are wrong,
    /// an end that is missing.
    std::string Damage(std::string text) {
        for (std::size_t left = 1 + Below(4); left > 0; --left) {
            One(text);
        }
        return text;
    }

private:
    std::size_t Below(std::size_t count) { return count == 0 ? 0 : m_random() % count; }

    static bool InWord(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' ||
               c == '+' || c == '_' || c == '"';
    }

    void One(std::string& text) {
        static constexpr std::array<std::string_view, 24> kWords{
            "0",     "-1",        "1e308",     "-1e308", "1e39",    "1e999", "4294967296", "18446744073709551616",
            "null",  "true",      "\"\"",      "[]",     "{}",      "[[[[",  "nan",        "-9223372036854775809",
            "\"a\"", "[1,2,3,4]", "{\"a\":1}", "0.5",    "\\u0000", "",      "2147483648", "1e-45"};
        if (text.empty()) {
            return;
        }
        const std::size_t at = Below(text.size());
        switch (Below(6)) {
        case 0:
        case 1:
        case 2: {
            // Half of the damage is to whole words: bytes alone are refused at the first bracket.
            std::size_t begin = at;
            while (begin < text.size() && !InWord(text[begin])) {
                ++begin;
            }
            std::size_t end = begin;
            while (end < text.size() && InWord(text[end])) {
                ++end;
            }
            text.replace(begin, end - begin, kWords[Below(kWords.size())]);
            break;
        }
        case 3:
            text.erase(at, 1 + Below(40));
            break;
        case 4: {
            const std::string piece = text.substr(at, 1 + Below(80));
            text.insert(Below(text.size()), piece);
            break;
        }
        default:
            if (Below(4) == 0) {
                text.resize(at);
            } else {
                text[at] = static_cast<char>(Below(256));
            }
            break;
        }
    }

    // Which bytes to damage: not a secret, and the same each time so that a failure can be made again.
    std::mt19937 m_random; // NOSONAR
};

/// Gives a parser damaged copies of a text, fewer of a long one. DAI_FUZZ_ROUNDS multiplies them, for a longer look.
inline void GiveDamaged(const std::string& text, const std::function<void(std::string_view)>& parse) {
    constexpr std::size_t kBytes = 32 * 1024 * 1024;
    std::size_t rounds = std::clamp<std::size_t>(kBytes / std::max<std::size_t>(text.size(), 1), 8, 10000);
    if (const char* more = std::getenv("DAI_FUZZ_ROUNDS"); more != nullptr) {
        rounds *= static_cast<std::size_t>(std::max(std::atoi(more), 1));
    }
    Mutator mutator(static_cast<std::uint32_t>(text.size()));
    for (std::size_t round = 0; round < rounds; ++round) {
        // A copy of exactly its size: a read one past the end is out of the allocation.
        const std::string damaged = mutator.Damage(text);
        const std::unique_ptr<char[]> exact(new char[damaged.size()]);
        std::ranges::copy(damaged, exact.get());
        parse(std::string_view(exact.get(), damaged.size()));
    }
}

} // namespace daidalos::testing_support
