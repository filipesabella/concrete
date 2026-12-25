# Concrete

An endless, generated dream of concrete spaces, walked in first person.

- `generator/`: plain C++20 with no engine dependency. Unreal compiles it directly.
- `web/`: the walk in TypeScript and Three.js with the C++ generator in WebAssembly.
- `unreal/`: the original walk, an Unreal 5.9 C++ project.
- `unreal/Art/`: concrete scans, shaders, and the script that turns them into materials.
- `preview/`: draws a walk through a dream as plans and sections, in one HTML file.
- `tests/`: walks thousands of spaces and checks the rules that must always hold.

## Walk in a browser

[Enter Concrete](https://filipesabella.github.io/concrete/) in a browser with WebGL 2
and WebAssembly. Each visit picks a random four-digit seed unless the link specifies
one. Select the seed and room to jump to another entrance. To walk offline, open
the self-contained file `build/concrete.html` after building from source.

Click **Enter dream**. Walk with WASD or the arrows, look with the mouse, hold Shift to
run at 4 m/s, and press Escape to pause. Drag to look if mouse capture is unavailable.
On touchscreens, drag on the left to walk and on the right to look.

Select **Share** in the pause menu to copy a link to the current room's entrance.
The link includes any detours you took. Offline links put the route after `#`
because some desktop launchers strip the query from local file URLs.
For example, `concrete.html#s42r4v2.1` opens seed 42, room 4 via exits 2 and 1.
Someone with a copy elsewhere can append the same fragment to their file address.
Older links with `?seed=` still work when pasted into the browser address bar.

To build from source, use Node 24, npm and Zig 0.14.1. Zig supplies the C++ compiler
and WASI libraries. If `zig` is already on your path you can skip the first command.
You can also pass `ZIG=/path/to/zig` to make.

```sh
uv pip install --target web/.tools ziglang==0.14.1
npm ci --prefix web
make web
xdg-open build/concrete.html
```

The build embeds the generator, shaders and twelve concrete scans at up to 2048 pixels
wide. It reads the scans directly from `unreal/Art`, so it needs no Unreal installation.

On entering a room, WebGL traces soft shadows and three diffuse bounces of the lamps,
sun and sky. It times the first room, and a slow machine gets a coarser result.
Pools and puddles share a mirrored view.
The materials use the same world coordinates and noise as the Unreal shaders.
Light, fog and exposure follow the Unreal version's units and camera. Small
differences remain, mostly close to lamps and on walls lit only by reflected light.

Append options to the file address to reproduce a walk or inspect a view.

- `?seed=42&room=33` starts in the rain. Seeds are unsigned 64-bit integers.
  Direct jumps accept rooms 1–1000. Walking can continue past that range.
- `?seed=42&room=3&via=2` enters room 3 through the second exit from room 2.
  Earlier rooms follow the usual route. An unavailable exit uses the default route.
- `?seed=42&room=4&via=2.1` continues from that room through its first exit.
- `?seed=42&autopilot=24&climb` follows the route for 24 crossings, including
  platforms. Omit `&climb` for the direct route.
- `?seed=42&room=10&view=5` shows a fixed view from the stair.

For automated checks and shots, use Playwright's Chromium or set `CHROME` to an
existing Chromium executable. The plan comparison also uses the native C++ build.

```sh
(cd web && npx playwright install chromium)  # if needed
make web-test
npm --prefix web run shots -- 42 1,4,6,13   # writes build/shots/room-NN-V.png
```

## Native builds

```sh
make test
make preview SEED=7 COUNT=20    # writes plans and sections to build/dream-7.html
make walk SEED=42 ROOM=6        # builds and walks; ROOM counts as in the preview
make assets                     # after a change in unreal/Art; ONLY=M_Water for just one
```

Walk with WASD or the arrows, look with the mouse, hold shift to hurry, press escape to
wake up. For a window: `WALK_FLAGS="-windowed -ResX=1600 -ResY=900"`.

## How a space is made

1. **Journey** (`journey.cpp`): picks the next mood and feature from what came recently.
   Pacing and rarity live here.
2. **Space** (`space.cpp`): picks proportions, exits, columns, feature, water, light and
   sound. The `profiles` table holds the look and sound of every mood.
3. **Detail**: wave function collapse over a kit of concrete modules. Not written yet.

`generate(node)` is a pure function. To walk back, keep the `Node` of each space visited
and generate it again: it comes back identical.

## How a space becomes walkable

1. **Blocks** (`blocks.cpp`): turns a space or a stair into boxes in centimetres: concrete,
   water, invisible barriers around pools, glowing surfaces, and the sky over open spaces.
2. **Walk** (`walk.cpp`): knows where you are, which way you came, and how each space is
   turned and moved so that the stair under your feet never moves.
3. **Raise and Dream** (`unreal/`): puts the blocks in the world with collision and light,
   and swaps the spaces as you pass the middle of a stair.

The geometry lives in the first two, where `make test` checks it. To check the engine
side, let it walk by itself:

```sh
make walk SEED=42 WALK_FLAGS="-Autopilot=24 -nullrhi -benchmark -fps=60 -unattended"
make walk SEED=42 WALK_FLAGS="-Shots=1,4,6,13 -RenderOffScreen -benchmark -fps=30"
```

The first checks collision, and logs an error if it gets stuck; add `-Climb` to send it up
every platform and gallery on the way. The second jumps to each room listed and saves
views of it as `unreal/Saved/Shots/room-NN-V.png`, each after 10 seconds for the light to
settle (`-Settle=<seconds>`). View 5 is from inside the stair, and view 6 shows the feature,
if there is one.

## Concrete

The scans in `unreal/Art/scans` come from Poly Haven (CC0): https://polyhaven.com/textures
`pack_scans.py` made them neutral gray. `shaders/concrete.hlsl` adds what makes a building
of them: separate pours, joints, tie holes, cracks, faint streaks, damp, puddles and worn
edges. It places everything by position in the world, so walls made of several blocks show no
seams.

## Conventions

- One unit is 0.9 m. x is east, y is north, z is up. This is right-handed; Unreal is
  left-handed, so swap x and y when crossing over.
- You always enter a space through its south wall, whichever way the last one faced.
- Only one space and its stairs exist at a time, so spaces may overlap without
  conflict. Swap them at `swapPoint(stair)`, where neither door can be seen.
