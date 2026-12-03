Daidalos Engine Next - the factory and the manor
================================================

Two games built on Daidalos Engine Next: sandbox, a first-person shooter set in a dark underground factory,
and manor, a first-person survival horror game in an old house.

Requirements
------------

- Windows 10 or 11, 64-bit, or Linux x86-64 with a C library at least as recent as Ubuntu 24.04's.
- A GPU and driver with Vulkan 1.4 and hardware ray tracing (VK_KHR_acceleration_structure and
  VK_KHR_ray_query): NVIDIA RTX 30 series, AMD RDNA 2, Intel Arc A or newer. The games refuse to
  start, with a message, on a GPU without them.

Playing the factory
-------------------

Start sandbox (sandbox.exe on Windows). It looks for assets/ in the working directory, then beside the
executable.

  Mouse, right stick        Look
  W, A, S, D, left stick    Move
  Shift                     Run
  Space                     Jump
  C, left Ctrl              Crouch
  W on a ladder             Climb up, or down when looking down
  Left button, right trig.  Fire
  R, right shoulder         Reload
  1, 2, Q, wheel, D-pad up  Change weapons
  E                         Use a door
  F                         Flashlight
  F5                        Restart
  P, right stick click      Photo mode
  F12                       Screenshot, into Screenshots/
  Tab                       Free the mouse
  Escape                    Pause

Keys and buttons can be changed in Options > Controls.

Settings
--------

daidalos.cfg holds the engine's settings and sandbox.cfg the game's, each commented. The options menu
saves the player's choices to user.cfg; delete it to go back to the defaults. The command line overrides
them all with +name value, for example:

  sandbox +window.fullscreen true

The sandbox writes sandbox.log (the previous run's stays as sandbox.previous.log), and on Windows crash
dumps to crashdumps/, in the working directory. After a crash, the next start writes a readable report beside
the dump (crashdumps/<name>.dmp.txt) and the menu says so. Nothing is sent anywhere: attach the report to a bug
report if you wish.

Playing the manor
-----------------

Start manor (manor.exe on Windows). A new game asks for its difficulty: on hard the house holds less, a blow
takes half as much again, and a save takes an ink ribbon. The game is saved at the typewriters of the house's
quiet rooms; "Continue", on the main menu and after a death, goes on from the last save.

  Mouse, right stick             Look
  W, A, S, D, left stick         Move
  Shift, left stick click        Run
  Space, A button                Jump
  C, B button                    Crouch, to go under what is low and to step quietly
  Right button, left shoulder    Aim: the gun comes up to the eye, and its sights are the reticle
  Left button, right trigger     Fire: wide from the hip, true from the eye held still
  R, right shoulder              Reload
  1, 2, Q, D-pad                 Change weapons
  X, D-pad down                  Turn round
  E                              Use: doors, drawers, typewriters, what lies about
  Tab, Back                      Inventory
  M                              Map
  F                              Flashlight
  P, right stick click           Photo mode
  F12                            Screenshot, into Screenshots/
  Escape                         Pause

The house is seen through her eyes. The run goes forward only, and lowers the gun: firing stops it. Options >
Accessibility > Camera shake sets how much the head moves with her steps. "manor.third_person true" in
manor.cfg, or "+manor.third_person true" after manor.exe, plays it seen from behind her instead.

Its settings are manor.cfg and manor.user.cfg, its saves are in saves/manor/, its log is manor.log and its crash
dumps go to crashdumps/manor/.

In both games, with Options > Video > Resolution on Dynamic, as it is at first, the picture's size follows the
target frame rate (60 at first): where the GPU is too slow for it, the game draws fewer pixels and scales them
up rather than slow down.

Licences
--------

The engine and the games: MIT or Apache 2.0, at your option, in LICENSE-MIT and LICENSE-APACHE.
The factory's level: assets/Factory/LICENSE.md. The manor's house: the LICENSE.md files under assets/Manor/, and
assets/credits.txt for who made what. The fonts: SIL Open Font License 1.1, in assets/Fonts/OFL.txt.
The libraries the engine is built with: THIRD_PARTY_NOTICES/.
