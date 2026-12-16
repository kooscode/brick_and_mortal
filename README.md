# Brick & Mortal

<p align="center">
  <img src="docs/images/ember_king.jpg" width="720" alt="The Ember King rises in his citadel, rings of fire across the arena, captured from a real Xbox">
  <br><sub>The Ember King wakes on the twentieth floor. Captured at 720p from a real Xbox.</sub>
</p>

An original voxel dungeon crawler for the original Xbox: twenty floors under a crumbling city, four guardians and a
king of fire beneath them all. Made from the ground up on **[XODK](https://github.com/kooscode/xodk)**, the Xbox Open
Development Kit, at 1280 x 720 and 60 frames a second.

*Centuries ago, the first people of Ashlar made a terrible bargain with the Ember King: his fire, to forge an
everlasting city. Four Cornerstones sealed him away, until he turned their guardians against the city. Now the
foundations are cracking. Go down, free the guardians, take back the four Cornerstones and rebuild the seal.*

## Try it now

Download `Brick_and_Mortal_v1.0.zip` from [Releases](https://github.com/kooscode/brick_and_mortal/releases/latest). It
holds a `Brick & Mortal` folder with the game as a disc image (`Brick_and_Mortal.iso`), the ISO launcher
(`default.xbe`, which is not the game itself) and a `README.txt`.
Builds made with `make package` also include dashboard covers in `_resources/artwork/`.

- **xemu:** load `Brick_and_Mortal.iso` with Machine > Load Disc; the launcher is not needed. For 720p, set the AV pack
  to HDTV and turn the HD modes on in the dashboard.
- **Xbox:** copy the whole folder to the hard disk (e.g. `F:\Games\Brick and Mortal\`) and start `default.xbe` from
  your dashboard: the launcher mounts the ISO beside it as the DVD drive, through the BIOS's virtual disc device as
  [OXOS](https://github.com/kooscode/oxos) has, and starts the game. 720p needs the HDTV AV pack and the dashboard's HD
  settings.

Press START on the title for the menu. Runs are saved to the dashboard, one save per run.

<table>
<tr>
<td width="50%"><img src="docs/images/title.jpg" alt="The title screen over a floor of the Sunken Gardens" width="450"><br><sub>The title, over a different floor each time</sub></td>
<td width="50%"><img src="docs/images/new_run.jpg" alt="The new run form: a name and a difficulty" width="450"><br><sub>A new run: a name and a difficulty, in XODK UI</sub></td>
</tr>
</table>

## The game

<table>
<tr>
<td width="50%"><img src="docs/images/fallen_foundations.jpg" alt="An aura shield blazing gold in the ruined cellars of the Fallen Foundations" width="450"><br><sub><b>The Fallen Foundations</b> (floors 1-4): the ruined cellars of the city</sub></td>
<td width="50%"><img src="docs/images/sunken_gardens.jpg" alt="A fight among glowing crystals in the mossy Sunken Gardens" width="450"><br><sub><b>The Sunken Gardens</b> (6-9): moss, standing water and slimes</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/images/forgotten_kingdom.jpg" alt="Skeleton archers by a reflecting pool in the Forgotten Kingdom" width="450"><br><sub><b>The Forgotten Kingdom</b> (11-14): the cemetery of the first king's army</sub></td>
<td width="50%"><img src="docs/images/molten_depths.jpg" alt="A river of lava in the forges of the Molten Depths" width="450"><br><sub><b>The Molten Depths</b> (16-19): the forges where the mortar was made</sub></td>
</tr>
</table>

- **Twenty floors**, every one generated anew: rooms and corridors lit by torches, lava, crystals and the glowing
  cracks of the Ember King's fire, brighter the deeper you go.
- **Fight with sword, bow and fire:** a three-blow combo, a dodge roll, a bow that finds its mark, potions and the
  Ember Burst. Chests hold upgrades and fire gifts: the **fire sword** and **fire arrows**, whose burns stack and char
  foes black. A ring of fire round their slots burns down as they run out.
- **Shamblers, bone archers, slimes that split, brutes and Sappers**, goblins who run at you with a lit bomb.
- **Named runs at four difficulties** (Easy, Normal, Heroic, Legendary), saved at every floor's end: continue, or go
  back to any floor you reached with the gear you had.
- **A story told in the dungeon:** a prologue, a note from the people of Ashlar on every floor, the Ember King's voice
  in the dark, and an ending.

<p align="center">
  <img src="docs/images/ember_burst.jpg" width="720" alt="The Ember Burst: a ring of fire hurling back a crowd of foes">
  <br><sub>The Ember Burst throws a ring of fire through a crowd.</sub>
</p>

## The guardians

Every fifth floor is a guardian's arena. Each one fallen gives up its Cornerstone, and each Cornerstone gives a gift:
less damage taken, healing, and a skeleton archer at your side.

<table>
<tr>
<td width="50%"><img src="docs/images/warden.jpg" alt="The Hollow Warden glowing red as it slams the ground" width="450"><br><sub><b>The Hollow Warden</b>, floor 5: slams and charges. Make it charge a wall.</sub></td>
<td width="50%"><img src="docs/images/brood_mother.jpg" alt="The Brood Mother burning inside her own green shockwave" width="450"><br><sub><b>The Brood Mother</b>, floor 10: leaps, lands in a shockwave, and spawns slimes</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/images/bone_lord.jpg" alt="The Bone Lord on his throne room floor, struck by a fire arrow" width="450"><br><sub><b>The Bone Lord</b>, floor 15: fans of arrows and rings of bone shards</sub></td>
<td width="50%"><img src="docs/images/ember_king_fight.jpg" alt="The Ember King, burning, with the skeleton ally at the hero's side" width="450"><br><sub><b>The Ember King</b>, floor 20: rings of fire and bombs. Take back the last Cornerstone from his armour.</sub></td>
</tr>
</table>

### The ending

<table>
<tr>
<td width="33%"><img src="docs/images/ending_flare.jpg" alt="The seal flares as the four Cornerstones go into it" width="290"></td>
<td width="33%"><img src="docs/images/ending_crumble.jpg" alt="The Ember King's armour crumbles beside the seal" width="290"></td>
<td width="33%"><img src="docs/images/ending_ember.jpg" alt="A tiny ember still burns beneath the seal" width="290"></td>
</tr>
</table>

## Made on XODK

<a href="https://github.com/kooscode/xodk"><img src="docs/images/made_with_xodk.svg" width="240" align="right" alt="Made with XODK"></a>

Brick & Mortal is a plain C++23 program on [XODK](https://github.com/kooscode/xodk). The whole build is a Makefile
that names the title and its sources and includes `xodk.mk`:

```make
XODK_TITLE := Brick & Mortal
XODK_TITLE_ID := BM-001
XODK_SOURCES := src/main.cpp src/world/world.cpp src/render/render.cpp src/game/game.cpp ...
include $(XODK_SDK)/xodk.mk
```

XODK gives the game everything below its own code:

- **The NV2A's full feature set through OpenGL 1.5:** ARB vertex programs, all eight register combiner stages,
  texture shaders, shadow maps, cube maps, render targets and `glClipPlane`, in 16-bit colour with Z-cull.
- **The whole console behind plain calls:** SDL3 for pads and rumble, the APU's hardware voices for the sound,
  dashboard saves for the runs and records, threads for building floors in the background.
- **XODK UI:** the menus, the on-screen keyboard, lists, dialogs and the controller-button glyphs, all skinned in the
  game's colours.
- **A one-command loop with a console on the network:** `make run` sends a build to the Xbox and starts it; `xodk log`
  streams its debug output, `xodk screenshot` grabs the screen, and `xodk pad` presses buttons from the PC. Every
  screenshot on this page was taken that way, from a real Xbox.

The game is about **12,500 lines of C++** and a single 2.3 MB `default.xbe` with **no asset files**. Every block, character,
sound and song is made by the code when it starts.

### The look

| Look | How |
|---|---|
| Bump-mapped, per-pixel lit walls with specular glints | all eight combiner stages: the hero's lantern (N.L), a half vector normalized per pixel through a cube map (N.H to the 16th), a key light in texture space, baked coloured light and fog |
| Real shadows | a 256Â² depth map from the lantern (ARB_shadow), read inside the same combiner pass |
| Water that mirrors the room | the scene mirrored into a render target, cut at the water by `glClipPlane`, read through rippling offsets (texture shader `OFFSET_TEXTURE_2D_NV`), Fresnel-mixed with the lit water |
| Churning lava and glowing cracks | the same offset texture shader, brightened in the combiners; bloom on everything that glows |
| Shiny characters | the vertex program reflects the eye ray into a world-space cube map; bump mapping from the atlas's normal map |
| Mist, smoke and a colour grade | noise layers scrolled against each other, soft alpha smoke, a vignette and per-region tint |
| Walls never hide the hero | walls on the line of sight fade to 18%, with each block's outline kept |

A steady 60 fps at 720p with every effect on: about 6-9 ms of CPU and 11-15 ms of GPU a frame in busy fights. A
floor is generated in about 100 ms on a worker thread.

## Controls

| Pad | Does |
|---|---|
| Left stick, d-pad | move |
| A | sword (hold for the three-blow combo) |
| B | dodge roll |
| X | bow |
| Y | potion |
| Right trigger | Ember Burst |
| START | pause; on the title, the menu |

## Building

```sh
git clone https://github.com/kooscode/brick_and_mortal
cd brick_and_mortal
make package
```

The first `make` downloads the [XODK](https://github.com/kooscode/xodk) SDK release the game is pinned to (0.1.14),
checks its SHA-256 and unpacks it into `third_party/xodk_sdk`. XODK needs LLVM 21 (on Ubuntu 26.04:
`sudo apt install clang-21 lld-21 llvm-21`).

| Command | What it does |
|---|---|
| `make` | the game: `build/xbox/default.xbe` |
| `make package` | the release zip: `build/package/Brick_and_Mortal_v1.0.zip` (the ISO, launcher, dashboard covers and README.txt) |
| `make run` | sends the game to the console named in `local.mk` (`xodk discover --save`) and starts it |
| `make BRICK_AND_MORTAL_AUTOPLAY=yes` | a bot plays every floor by itself |
| `make BRICK_AND_MORTAL_START_FLOOR=N` | runs start on floor N, with gear to match |

To build against another XODK SDK, set `XODK_SDK` to its folder in a `local.mk` next to the Makefile (not in git).
After changing a `BRICK_AND_MORTAL_*` option, `rm -rf build/bin/objects` first: make does not see a changed flag.

## Source layout

The code follows XODK's [C++ style guide](https://github.com/kooscode/xodk): `src/` by area, each header beside its code.

| Folder | Holds |
|---|---|
| `src/main.cpp` | start-up, the modes (title, prologue, demo, play, pause, ending), checkpoints, the ending's camera |
| `src/game/` | the play, split by job: the hero, enemies, the four guardians, combat and burns, loot, projectiles, the Cornerstones, effects, the ending; the bot behind the demo |
| `src/world/` | floor generation, regions, baked coloured light, chunk meshes with ambient occlusion, the flow field enemies follow |
| `src/render/` | the frame's passes, the vertex programs, every register combiner set-up, and the pixel art painted at start-up |
| `src/scene/` | the blocky characters on their rig, props, particles and moving lights, gathered for the renderer |
| `src/audio/` | the effects and music, synthesised at start-up, played on the APU's voices |
| `src/hud/`, `src/menus/` | the HUD and screens; the menus in XODK UI |
| `src/runs/`, `src/story/` | named runs as dashboard saves; the story's words ([docs/story.md](docs/story.md)) |
| `src/console/`, `src/maths/` | the screen and the log; vector shorthands, random numbers, hashing |
| `iso_launcher/` | the launcher that mounts the ISO and starts the game from it |
| `tools/` | the script that fetches the pinned XODK release |

<a href="https://github.com/kooscode/oxos"><img src="docs/images/oxos_boot.jpg" width="240" align="right"
    alt="The OXOS boot screen"></a>

$\color{#39FF14}\textbf{Made possible by OXOS.}$ The game was built and tested on
[OXOS](https://github.com/kooscode/oxos), the open-source Xbox kernel. Its serial kernel sends the game's debug output
to the PC, its dashboard's FTP server takes each new build with no one at the console, and its virtual disc device lets
the launcher play the game from an ISO on the hard disk. Thank you, OXOS!

## Dashboard cover

<img src="artwork/poster_small.jpg" width="180" alt="Brick & Mortal Xbox cover showing the Ember King fight">

Keep `_resources` beside `default.xbe` for dashboards that use `poster.jpg` and `poster_small.jpg`.
The cover pairs the [title screen](docs/images/title.jpg) with the [Ember King fight](docs/images/ember_king_fight.jpg).
Thanks to **Team Resurgent and Darkone83** for the [Xbox Cover Art Builder](https://github.com/Team-Resurgent/Xbox-Cover-Art-Builder)
[case frame](https://github.com/Team-Resurgent/Xbox-Cover-Art-Builder/blob/73a28aff44cfc698f33315c4c954dc0e11c20939/bg2.png).
The dashboard covers are distributed separately under [GPLv3](artwork/COPYING.txt).

## License

Brick & Mortal is released under the Unlicense ([`LICENSE`](LICENSE)). Built with
[XODK](https://github.com/kooscode/xodk) (its OpenGL, SDL3, APU, UI and runtime) and tested on the
[OXOS](https://github.com/kooscode/oxos) kernel.
