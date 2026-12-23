Daidalos Engine Next - the editor and the tools
===============================================

The level editor of Daidalos Engine Next, a ray-traced engine for interiors, with its command-line tools and a small
level to start from.

Requirements
------------

- Windows 10 or 11, 64-bit, or Linux x86-64 with a C library at least as recent as Ubuntu 24.04's.
- A GPU and driver with Vulkan 1.4 and hardware ray tracing (VK_KHR_acceleration_structure and
  VK_KHR_ray_query): NVIDIA RTX 30 series, AMD RDNA 2, Intel Arc A or newer. The editor refuses to
  start, with a message, on a GPU without them.

The editor
----------

Start editor (editor.exe on Windows). It opens assets/Starter/Starter.level.json: two rooms made of blocks, with
lights, effects, loose crates and a player's start.

  Right button held, W A S D    Fly
  Ctrl+N, Ctrl+S                New level, save
  Alt+P                         Play the level in the editor; Shift+Escape stops
  Alt+S                         Simulate: physics, effects and triggers run
  Ctrl+P                        Every command, by its name

Levels are files under assets/, in any folder. assets/Shared/ holds sounds, effects, decals, lights, weapons and
props to use in them. How levels are made, and how games are written on the engine:
https://github.com/SBXdev3D/daidalos-engine-next/blob/main/docs/GUIDE.md

To open a game's own levels, copy its folder (assets/Manor or assets/Factory) from the game's archive of the same
version into this assets/. F5 plays a level in the game's own program, when that is copied beside the editor too.

Settings are in daidalos.cfg and editor.cfg. The editor writes editor.log, and the window layout beside it.

The tools
---------

  texture-tool     Makes the engine's KTX2 textures from images
  crash-report     Reads a crash dump (.dmp) into text

Start each without arguments to see how it is used.

Licences
--------

The engine and the editor: MIT or Apache 2.0, at your option, in LICENSE-MIT and LICENSE-APACHE.
What the levels can use:
assets/Shared/LICENSE.md, and assets/credits.txt for who made what. The fonts: SIL Open Font License 1.1, in
assets/Fonts/OFL.txt. The libraries the engine is built with: THIRD_PARTY_NOTICES/.

The other downloads, and the sources: https://github.com/SBXdev3D/daidalos-engine-next
