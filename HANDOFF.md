# Handoff, 2026-12-23

Read `README.md` first: it covers the design, the commands and the conventions.

## What the user asked for

After walking the gray version they said: "1 yes, 2 yes" (scale and pace; the numbering is
from an earlier message, so this is a reading), and asked for:

1. Photorealistic concrete, "like in real brutalist structures". "Smooth" was wrong.
2. Some of the structures outside.
3. Z levels in some of the rooms: "maybe some platforms and staircases here and there".
4. More space between objects of interest, such as columns, and the walls: "maybe 3x".

Then, while walking the new version (dream 123): "i quite liked the thinner connecting stair
cases! make some rooms like twice as large". Nothing else said yet about how it looks.

- Size: `largeChance`, 35% in every mood but vast, doubles length, width, height and column
  spacing (`enlarged` in `space.cpp`). Low ceilings stay low; no height passes 40 modules.

Then: "really enjoying the update", and asked for:

- Yellow stairs much rarer, "maybe 15%", leading to the "happier" rooms. `Journey.happy` marks
  a third of the quiet, vast and sacred spaces; only stairs to them are lit warm (15.2%).
  Happy rooms get more open air, windows and water, and are the only ones with dawn
  (`brightened` in `space.cpp`).
- All stairs thin. Every one is 0.9 m wide (`stairWidth` in `space.hpp`), inside rooms too.
  Flights beside a gallery stand one module out from it, because its parapet hung over the
  steps and the walker got stuck. The altar has one thin flight at each end.
- Some rooms less bright: exposure and local contrast in `SetEyes` in `Walker.cpp`.
- One more pass on the concrete, which is "very good": tie holes, hairline cracks, rarer rough
  patches, tone per pour. Midway they added "those bit stain streaks are too much" and to clean
  up "the carpetting", read as the blotchy floors and the fabric look of the walls. Streaks,
  floor blotches and the stripes of the upright boards are now faint.

Then: "the walls look great", and:

- Stair lamps 25% dimmer (`landingGlow` in `blocks.cpp`).
- The blank painting much darker: its own finish, `canvas`, almost black (`Raise.cpp`).
- Falling water comes out of a thin dark slit (`slitFor` in `blocks.cpp`), a real slot in the
  wall.
- They "really enjoyed" the lamp over the chair and the one by the painting: keep both. Of the
  outside one, read as the chair in the open (dream 123, room 5): "perfect", leave it alone.

Then asked for:

- The slit a third smaller: 5 to 13 cm high now, by the height of the fall.
- The connecting stairs another third dimmer: landings measure about 0.7 of what they were.
  Looking down from the door hardly changes, because the eye adapts.
- The chair in concrete: `Finish::furniture`, one smooth board per face, thin bevels. The one
  in the open first kept its plain gray, because they had called it perfect; they then said it
  "still looks untextured". It has more pits and mottling than the indoor one, because no lamp
  shows its relief.
- Sometimes a backless bench: 40% of indoor chairs (`Placed.bench`, `benchAt` in `blocks.cpp`),
  under the same lamp. "Less wide" meant the long edge: 200 to 132 cm. It is also 32 cm deep
  instead of 46, from first misreading that; they saw it and said "the rest looks good".
  Where there are columns it stands exactly between two of them (`betweenColumns`).
- Rain outside sometimes: 35% of open spaces, never the happy ones, so never at dawn
  (`OpenAir.rain`). `M_Rain` draws the streaks; the concrete gets wet, and puddles and pools
  get rings. Then "much lighter, more like a drizzle, falling slower too": 2 to 2.8 m/s, short
  faint drops, few rings. Nothing falls under a gallery or on the stairs between rooms.

Then: "everything live is good", and asked for:

- The connecting stairs "darker still", "almost like twilight". Lamps alone cannot do it,
  because the eye adapts, so `DimStairs` in `Walker.cpp` also lowers the exposure by one stop
  inside a stair, eased in and out. With dimmer lamps (`landingGlow`), pictures from inside
  measure 30 to 40% of the brightness they had.
- A sphere, 1.5 to 3 m across (`Feature::sphere`). About 11% of spaces: half stand on the
  floor, a quarter float, a quarter float and are dripped on. "Float on top of water" was read
  as hovering 15 to 35 cm above floor level, so that water can drip off underneath.
- The drip: drops leave a hole in the ceiling, run round the ball and fall in the pool, where
  they make rings. `CourseOf` in `Raise.cpp` works out the delays, and all three materials
  read one clock, `shaders/drops.hlsl`. A slot of light beside the hole (`slotBeside` in
  `space.cpp`) shows up the wet surface. Never in the open air.

## State

- **Generator: done.** `make test` holds over 24,000 spaces.
- **Unreal: seen and tuned** from pictures of dreams 12, 42, 99 and 7.
  The user has not yet walked it since the last changes.
- **Light:** MegaLights, for soft shadows from the big panels. Lamps are 5000 K, edge glow
  5200 K, the dawn sun 4000 K and the white point 5800 K. Any warmer, and the light bouncing
  between walls makes the concrete look like wood.
- **Upright boards:** contrast cut to 0.1, and they run on through the pours above and below.
- **Climbing holds:** `-Autopilot=20 -Climb` finished in dreams 12, 42, 7 and 1234.
- **Speed:** a real-time walk of dream 42 at 2560 x 1440, about a minute from room 1, rendered
  off screen: 8.3 ms a frame (the 120 fps cap), GPU 4.6 ms, worst 10 ms. The same in the
  rain (dream 12, room 2), worst 12 ms.
- On GitHub, private: https://github.com/filipesabella/concrete (branch `master`).

## Next steps

1. Ask the user to walk it, and tune from what they say.
2. Still first guesses: `SkyNits`, `DawnNits` and `SunLux` in `Raise.cpp`, and the damp and
   puddle amounts in `concrete.hlsl`.
3. Then the placeholders below. Rain is silent too.

## Findings

- Judge colour only in settled pictures. After a jump the sky's light takes about 100 frames
  to be captured (`r.SkyLight.RealTimeReflectionCapture.TimeSlice`), and exposure about 10 s.
  Pictures wait 10 s; `-Settle=<seconds>` changes that.
- Rain in dreams 12 (room 2), 7 (25, with the chair) and 1234 (17). Benches in 42 (7) and 7 (11).
  Take pictures of rings at `-fps=60`; at 12 the picture smears them.
- Two editors can take pictures at once with `-saveddirsuffix=<name>`, which saves to
  `unreal/Saved_<name>`. The second complains about port 8000; that is harmless.
- To measure speed: `-ResX=2560 -ResY=1440 -ForceRes -csvGpuStats -ExecCmds="csvprofile start"`
  with the autopilot and without `-benchmark`. It writes to `unreal/Saved/Profiling/CSV`.
- Setting a property on a material from Python compiles it every time. `put` in
  `build_assets.py` sets them silently; keep using it. The final compile waits and reports.
- Changing a renderer setting in `DefaultEngine.ini` rebuilds the engine's own shaders, which
  took 12 minutes when ray tracing was turned on. Shaders are cached after that.
- The shader compiler rejects `a ? b : c` when `a` is a vector; use `step` or `select`.
- Killing `make` does not stop the editor it started. Stop the `UnrealEditor` process by id.
- On Linux, Unreal reads its `UE-Name` environment variables as `UE_Name`. Start it with
  `/opt/unreal-engine/unreal-editor`, which keeps the shader cache out of the home folder.
- Unreal still keeps settings, logs and a copy of zenserver in `~/.config/Epic` (449 MB).
- Engine source is in `/opt/unreal-engine/5.9.0/Engine/Source`; check APIs there.
- Spheres: standing in dreams 1 (room 7) and 2 (7); floating in 2 (12), 1 (18) and 42 (33, in
  the rain); dripped on in 2 (32), 42 (10), 1 (13) and 3 (27).
- To see something move, add `-dumpmovie` to `-Shots`: every frame lands in
  `Screenshots/LinuxEditor` of the saved folder. The last frames show the feature.
- Columns in pools end at floor level, 12 cm above the water, which leaves a dark gap under
  them. Not fixed; the user has not mentioned it.
- To screenshot a preview, use headless Firefox with a throwaway profile. It is a snap: it
  cannot write to `/tmp`, so let it write to `build/`.
- Unreal's build accelerator fails to link when `rm` on the PATH is a script, as it is in
  Claude's shell. The Makefile passes `-NoUBA`, which avoids it.
- The engine scales mouse input by 0.07 before Enhanced Input sees it.
- `-ExecCmds="Input.+key W"` holds a key down, to test controls without a real keyboard.
- Uncapped at 2560 x 1440, the picture froze for up to 1.4 s at certain spots: the RHISubmission
  thread falls behind and the renderer waits for it. The cure is the 120 fps cap, set in
  `DreamGameMode.cpp` because the engine resets `t.MaxFPS` from the config. Do not use
  `r.AllowOcclusionQueries=0` (the backlog stays); `r.HZBOcclusion=1` freezes just the same.
- The lamp seemed to have a second, misplaced reflection in room 6's old pool. Not looked into.

## Placeholders to replace

- Stairs: each landing is lit by a plain glowing panel (`landingGlow` in `blocks.cpp`).
- Windows and skylights of closed rooms are glowing panels.
- The altar is still plain dark gray (`Finish::object`).
- No sound.
- Wave function collapse over a kit of modules (README, "Detail") is not written.
