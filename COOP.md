# Couch co-op continuation

> **In this fork** (branch `feature/two-player`, 2026-12-23): ShellScribe's co-op merged with this fork's own changes. It stays on this
> branch until it has been played through by two people. On Windows 11 it builds, and `MightyMike.exe --coop-smoke` passes with this fork's
> generous hits in it. Two real controllers each moved their own player (2026-12-23); nobody has
> played a level to its end here yet. On Windows the test writes its two files to `%TEMP%`.
> To keep real controllers out of the test, set `SDL_XINPUT_ENABLED`, `SDL_JOYSTICK_HIDAPI`, `SDL_JOYSTICK_RAWINPUT`, `SDL_JOYSTICK_WGI`
> and `SDL_JOYSTICK_DIRECTINPUT` to `0`.

## Launch

Connect two SDL-compatible gamepads, then double-click `Play-Coop.command` on
macOS, or run the executable with `--coop`:

```sh
./build-release/MightyMike.app/Contents/MacOS/MightyMike --coop
```

On Windows/Linux, run `MightyMike.exe --coop` / `./MightyMike --coop`.
Co-op starts a fresh campaign directly, skipping the title/player-selection
menus. Without `--coop`, the original menus, single-player, and alternating
two-player game remain available. This continuation retains the zero-spare survivor fix. Automated checks and
owner-reported play are recorded separately in `tests/RESULTS.md`. Physical
acceptance of the continuation is still pending.

## Controls and rules

- Left stick or D-pad: move. Right stick: aim in eight directions.
- Right trigger or west face button (X on Xbox): shoot. Tap repeatedly for
  suction cups; automatic weapons fire while held, matching the original game.
- Shoulder buttons: previous/next weapon. East face button also selects next.
- North face button or Back: bunny radar. Start: the menu.
- Two distinct devices are required. The first two detected devices are initially
  assigned P1/P2. The menu shows their names; `swap controllers` swaps the two, and
  with more than two connected it goes through every pair. A disconnect never migrates the other
  controller into the missing player's slot. Reconnection/reassignment requires
  readiness before simulation resumes. P1 retains keyboard/mouse support.
- Each player has separate co-op bindings, independent of single-player settings.
  In the wide view each player's hearts, weapon and ammo sit at one end of the bar at
  the bottom, P1 left and P2 right; `wait` stands for a player who comes back on a
  spare life, `out` for one who has none left and rejoins next level. The bar's own
  `Lives` are the shared spares. The two narrow views have no room there: the same
  boxes are in the playfield's upper corners, and the border still shows P1's weapon.
- Bunnies, keys, coins, score and spare lives are shared. Either player can collect
  the final bunny; both perform the exit animation.
- While both players are alive, the camera follows their midpoint and a movement
  tether keeps both on screen. With one dead player, the camera follows the
  survivor and releases the tether to the dead partner.
  Teleporters take both players to the destination.
- A dead player respawns at the partner's last safe location with two seconds of
  invulnerability if a shared spare remains. With no spare, the survivor can keep
  playing. If both die with a spare, one spare revives both; otherwise game over.
  Finishing a level brings a fallen partner into the next level.
- Co-op saving/loading is disabled and the bonus save selection is skipped.
  Existing single-player save files are not overwritten by a co-op run.

## Telling the players apart

Player 1 wears the original green shirt, player 2 a blue one, and the P1 and P2 over
their heads have the same colors. Turned into a frog, player 2 is a blue frog. The
frames are the original ones: the greens are drawn as the nearest blues of the
level's palette (`CoopSpriteColors` in `src/MeAndMo/Coop.c`).

## The menu

The first gameplay frame of a new game waits in the menu until each player has pressed
Start (their assigned **pause** control); then the game goes on by itself. Later
levels start without asking while both controllers stay connected. During play, either
player's Start (`options` on a PS4 controller: the menu uses the controller's own names)
or keyboard **F1** opens it, and Start, the right face button or `play`
goes back. Disconnection opens it automatically before the next simulation step; held
inputs are cleared and must be released before rearming. Enemies and all gameplay
timers are frozen meanwhile. It is also reachable from the radar and the original quit
dialog via F1.

It is drawn from what the game has (`src/Heart/CoopMenu.c`): the stone of the status bar,
out of which it rises, and the letters of the settings screen, recolored. Those letters
have no signs but `! ? . : @ ,`; the dash is drawn.

Everything works from either controller: D-pad or stick to move, the bottom face button
(or shoot) to choose, the right one to go back. On the keyboard: arrows, Enter, Escape.

- **swap controllers:** both players press Start again afterwards.
- **change buttons:** up and down choose the action, left and right the player. Choose,
  let go, then press the new button or move the stick or trigger all the way. Nothing
  for eight seconds, Escape, or a controller that goes away changes nothing. The new
  one replaces both of the action's old ones.
- **set them all** asks for every action in turn, for the player whose column was chosen
  last; stopping on the way brings the old ones back. **normal buttons** goes back to SDL's
  layout for the controller, or empties the layout of a controller SDL does not know.
- **quit game** asks once more, because a co-op game cannot be saved.

A controller SDL does not know starts with no buttons and says `buttons missing`: choose
`set them all` with the other controller or the keyboard. For N64-style controllers, use
the four C buttons to aim. Movement, shoot, both weapon selectors, radar and pause have
to be set; without aim buttons the direction of movement aims. Changes are saved when
both have pressed Start and the game goes on.

Axis activation uses a one-third-range threshold relative to the captured neutral
value; this handles asymmetric triggers and modest stick drift. Defaults rely on
SDL's existing gamepad mapping. Unmapped devices start unbound and never receive
an inferred layout or an automatically generated SDL database entry. No terminal
commands or database editing are needed for calibration. A device not exposed by
SDL at all still needs its OS connection/driver resolved.

The buttons are kept in a versioned co-op file in SDL's standard user
preferences directory (`Pangea Software/MightyMike/coop-controls-v1.txt`), separate
from legacy preferences. The last device GUID and bindings are retained for each
player; a different device starts with its own defaults/capture. This is two
last-used profiles, not a library of every controller previously connected.


## Build

The normal prerequisites and dependency downloads are described in `BUILD.md`.
With Python, CMake, and Xcode installed, `python3 build.py` remains supported.
For macOS Command Line Tools, after `python3 build.py -1` prepares SDL:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
cmake --build build-release -j 8
```

Use `x86_64` for an Intel Mac, or `arm64;x86_64` for a universal build. The build
copies game data and embeds SDL into the app, including with Makefiles. This
workspace's executable is arm64, targeting macOS 14+. CMake was obtained in
`/private/tmp/mightymike-build-tools/cmake/data/bin/cmake`; that temporary tool
can be replaced with any installed CMake 3.21+.

## Validation

A small optional test uses **real SDL virtual gamepads**, assets, player movement,
weapons, enemy collision code, death and exit animations. No mocks or test service.
Disconnect physical gamepads before running it:

```sh
cmake -S . -B build-coop -DCOOP_SMOKE_TESTS=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
cmake --build build-coop -j 8
SDL_AUDIODRIVER=dummy ./build-coop/MightyMike.app/Contents/MacOS/MightyMike --coop-smoke
```

The test briefly opens a window and exits nonzero on failure. Dummy audio is for
unattended tests; it does not validate audible playback. The test freezes enemy
movement in a clear patch of the real first map to isolate player behavior, and
uses a nonlethal enemy fixture and final-bunny fixture for combat/completion.

See `tests/RESULTS.md` for executed results and the remaining manual checklist.
The screenshot `/private/tmp/mightymike-coop-smoke.ppm` is a rendered test frame.

The map and the picture before a scene show each player's buttons beside the page on a wide screen (`src/Heart/PageControls.c`).
`COOP_CONTROLS_ONLY=1` tests only that, on every page, at four screen shapes and in the two narrow sizes; `COOP_PAGES_ONLY=1` opens
the pages one after the other as the game does (`COOP_SCREEN=1920x1080` for a wide one, `COOP_ONE=1` for one player).
`COOP_PAD=ps4` makes the simulated controllers DualShock 4s, and `COOP_PICTURES=<folder>` keeps pictures.

## Scope and implementation notes

`PlayerState` contains independent avatar, movement, health, transformation,
shield, inventory and firing state. Input is sampled into `PlayerInput` once per
simulation tick; gameplay reads snapshots rather than querying a device itself.
The simulation remains 32 Hz with the existing rendering interpolation.

The object dispatcher brackets each move **and animation** with one explicit
compatibility scope. Owned avatars/shields/flames load their owner's state;
other objects use the nearest living player's state for legacy AI/proximity
behavior. Every exit path saves that state and restores P1 globals and UI input.
Keys/objectives, world objects, enemy freeze, bullet count and economy stay shared.
Death animation flags are redirected to each player's record; the outer death
flag is set only for team game-over. Rendering runs after scopes have closed.

Risk: new mutable player globals, new player-following effects, or new callbacks
must be added to this adapter/ownership tagging. It is an interim compatibility
layer rather than an engine-wide conversion. Nearby AI targeting is deliberately
simple. The existing shared object/projectile limits still apply.

Automated coverage includes all 15 area initializations, simultaneous frog/ship
ownership and disposal, a real teleporter trigger plus transformed warp completion,
platform carry, shared bonus rewards, both exit animations, and next-level setup.
These are controlled regression checks, not a full campaign traversal. Physical
controller feel, audible audio, long map traversal, complete platform paths, and
a full two-person campaign remain pending. Co-op saves remain unsupported.
No networking, split-screen, new artwork, or broader engine rewrite.

## Playtest follow-ups

- The continuation implements assignment, independent capture/calibration,
  button aiming, readiness/reconnection, and P2 inventory display.
- Owner reported basic play working with Switch Pro + N64, then P2 confined
  after P1 died. Reproduced a dead-partner tether defect and changed camera/
  tether rules for a sole survivor. Physical confirmation of that fix remains
  pending. Owner confirmed the lock began after P1 stayed dead with zero lives;
  play had worked normally until then. The exact map location is not captured.
