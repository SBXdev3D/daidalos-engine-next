// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Interface.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Carrier.hpp"
#include "Saves.hpp"

namespace game {

/// The typewriter's screen (ADR-0152): the save slots, each with the room and time of its save, and the player picks
/// one to save into. A save there is also the checkpoint the game continues from. On the hard difficulty, each save
/// takes an ink ribbon from the inventory, and without one the typewriter only says so.
class TypewriterScreen {
public:
    static constexpr std::size_t kSlots = 6;

    /// Saves the game into a file.
    using Save = std::function<daidalos::core::Result<void>(const std::filesystem::path& file)>;

    /// Reads the slots' saves, in directory, and remembers where the checkpoint goes.
    void Open(const std::filesystem::path& directory, std::filesystem::path checkpoint, bool takesRibbons);
    /// True when the player closed it.
    [[nodiscard]] bool Draw(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const InterfaceAssets& hud,
                            Carrier& carrier, const Save& save);

    /// A slot's file.
    [[nodiscard]] static std::filesystem::path SlotFile(const std::filesystem::path& directory, std::size_t slot);

private:
    std::filesystem::path m_directory;
    std::filesystem::path m_checkpoint;
    bool m_takesRibbons = false;
    std::vector<std::optional<SaveSummary>> m_slots;
    std::string m_note;
};

} // namespace game
