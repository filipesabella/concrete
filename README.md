# Concrete

An endless, generated dream of concrete spaces, walked in first person.

- `generator/`: plain C++20 with no engine dependency. Unreal compiles it directly.
- `unreal/`: the walk itself, an Unreal 5.9 C++ project.
- `unreal/Art/`: concrete scans, shaders, and the script that turns them into materials.
- `preview/`: draws a walk through a dream as plans and sections, in one HTML file.
- `tests/`: walks thousands of spaces and checks the rules that must always hold.

```sh
make test
make preview SEED=7 COUNT=20    # writes build/dream-7.html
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
