# Concept circuits

Concept tracks are off by default. Press **~** to open the debug console,
turn on **Files → Enable Concept tracks**. In Arcade or Time Trial, choose
**Racing Class → CONCEPT** and use left and right to select a course. Turn
the same switch off to hide the five bundled courses and installed `.trk`
files again. Neither needs a restart.

They stay separate from the XL class lists and do not set XL lap or race records.
Each course has a fixed class, a repair lane and three timed sectors.

| Course | Class | Racing line | Seconds per gate |
| --- | --- | --- | --- |
| Karman Line | Rapier | Take the cyan dive on the left for more boosts or the wider amber climb on the right. Aim for the recovery deck and climb back over it. | 20 / 21 / 20 |
| Theed Falls | Venom | Take the left aqueduct for extra pads or stay low under the three sluices. | 22 / 21 / 21 |
| Kobe Pier 7 | Rapier | Brake after the railway crossing. Switch sides between the offset bridge towers to catch both boosts. | 18 / 18 / 19 |
| Hekla | Rapier | Land the first jump on the banked shelf. Aim for the left pad before the second launch. | 18 / 19 / 18 |
| Tibanna | Phantom | Take the left detour after the grid for repairs or stay on the straight for a boost. Tighten your line as the spiral narrows. | 20 / 20 / 20 |

The scripts in `designs/` build the geometry and markings. The builder samples the
[source atlases](art/README.md) for materials and four of the horizons. Karman Line uses
a spherical Earth projected onto a cube around the camera. Gameplay still requires
the player's own game data.

The rotating models in the **Wipeout** row combine the player's 1995 disc
roads with scenery from [landmarks.py](landmarks.py). Run
`python3 -B tools/tracks/landmarks.py` after editing those models, then
rebuild the game. Each scenery file uses the corresponding road's name,
pivot and scale. Keep its faces flat-shaded and untextured.

## Explore a course in 3D

### Free camera and Play in the game

The track viewer works on every single-player circuit, including retail XL,
Wipeout, Wipeout 64 and Concept tracks. Press **~** and choose **Track Viewer**
in the debug console, choose a track from the list and click **Open in viewer**.
The track loads straight into the viewer from the title, the menus or another
race. Choosing the course already loaded keeps its race where it is.
Choose **Play** or press **Enter** to start racing. The list includes tracks you
have not unlocked, and Concept and custom tracks even while they are off in Files,
so a race begun from it keeps no records or medals. Your own menu choices are
back when you leave.

Under Wipeout XL, **Unnamed Track** is a circuit its developers left unfinished on
the disc, without textures. It is only offered here, not in the racing menus.
An original Wipeout circuit has two versions, with their own sky and scenery:
choose **Venom** or **Rapier** beside the list.

For a shortcut, press **F6** on **Racing Class** to toggle the viewer for
the next race, then finish choosing your ship.
Press **F6** during a race to explore from above your ship. Play resumes
the race where you left it, including the countdown and any triggered events.
From the pause menu, press **F6** to explore. Choose **Pause menu** or press
**F6** or **Enter** to return with the race still paused and the same option selected.
You can also press **F6** while the results are on screen. Choose **Results**
or press **Enter** to return without advancing the results.
The viewer draws the full circuit without distance fade or downsampling. Ambient scenery
keeps moving. Music and sound effects pause together and resume when you
return to the race. Your race graphics settings stay unchanged.

* Hold the right mouse button and drag to look, or use the arrow keys.
  Hold the middle button and drag to pan: what you took hold of follows the pointer.
  Fly with **WASD**, rise with **E**, descend with **Q** and hold **Shift**
  to boost. Scroll to zoom. Set travel speed with the speed slider.
* Choose **Run** or press **R** for a looping camera lap from the start line.
  The camera follows the road without driving your ship or advancing the race.
  Adjust the speed slider or drag the progress bar or navigator to jump ahead.
  Where the road divides, click either way in the navigator or use the buttons
  under it to choose **Left** or **Right** at each fork and whether to take the
  **Pit lane**. You can choose before the run or during it. The way not taken is dimmed.
  Right-drag to look around and press **F** to face forward again.
  **Space** pauses or resumes the run and scenery together. Starting a run
  resumes a frozen scene. **R** or **WASD**
  returns to free flight at the current position.
* Click the **track name** for the course source, main loop length and
  elevation range in game units, geometry, tile counts and time gates.
* **Space** or **Freeze** holds the scene while you move the camera.
  Press **Space** again to resume. Click a tree or bird in Valparaiso
  to select that individual sprite. Transparent pixels let you pick through it.
* **P** turns the cursor into a live magnifier in either workspace. You can
  still move, zoom, right-drag to look or orbit, and play animations. Click
  to pin a screen pixel and inspect its changing RGB value and draw order.
  Select a row to outline the triangle. Right-click to clear the pin.
  **P** or **Esc** puts the magnifier away. Use **Space** to pause separately.
* **Left-click** scenery, sky or track to inspect it. The brackets follow the
  selection. **Frame object** moves the camera to the selected model. For
  track faces, **Go to section** returns to the road.
* **I** shows or hides the inspector. The navigator and camera stay above
  the selection. Click the map or drag the section slider to jump without
  clearing the selection. **F** frames the nearest section and **Home**
  returns to your ship.
  A checkered bar on the map marks the start line and green bars mark the
  checkpoints. Point at one to see its name and the time it adds.
* The **eye** beside **Inspector** shows or hides the track, scenery and
  skybox independently. A crossed eye means at least one layer is hidden.
  Press **Esc** to close the menu.
* **H** hides or restores the interface. While viewing, the renderer uses
  high-precision depth testing even with console ordering selected for races.

### Animation workspace in the game

Choose **Animation** or press **O**. Select scenery to view the model alone,
or select the sky to look around inside the skybox. **Browse clips** lists
the selection, race events (even those hidden until a later lap) and ambient motion.
Click a moving object and choose **Open animation**. For example, at
Talon’s Reach section 22 the camera droid hovers and turns to face you.
Its isolated clip shows the vertical travel from the front. Repeated model
names in **Browse clips** include the nearest section number.

The viewer also runs the circuit’s texture changes, lights, fans, rotating
signs, radar, birds and weather. Gare d’Europa’s train and zeppelin repeat
their runs so you can watch without advancing a lap. The 1995 and 64
circuits use their own scenery and texture sequences. Material clips show
their steps on the timeline. Each Valparaiso bird has its own wing cycle.
The rescue droid patrols over the jump, and its clip follows one lap of that patrol.
The flight path, weather and live video panels run in the scene. Opening a clip parks the scene and
leaves the free camera in place.

* **Show in track** returns to the circuit and frames the current model,
  including a model chosen in **Browse clips**. A dormant race event appears
  in a preview pose until you clear the selection. **Track** or **Esc**
  returns to the previous camera position instead.
* Drag to orbit, **middle-drag** to pan, scroll to zoom, use **WASD** and **Q/E** to move and
  press **F** to reset the view. The sky camera stays inside the skybox.
* Moving clips open with **Show path** on. Gold dots mark keys. **Follow**
  keeps the model centred for close inspection while it moves.
* **Space** pauses or resumes. Drag the playhead or the frame number to
  scrub. **Left** and **Right** step a frame. Hold **Shift** to jump
  between keys. **Home** and **End** go to the first and last frames.
* Gold diamonds on the ruler mark authored keys. Click one to inspect that
  pose. Red, green and blue curves show changes along X, Y and Z, each
  scaled to its own range. The readout gives the actual position and
  rotation. Continuous spins and blinks have no authored keys.
* **Loop** repeats the preview independently of any race trigger. Playback
  speed ranges from 0.1× to 2×. Select a surface in the track view to
  inspect animated colours or lighting on that material.
* **Esc** or **O** returns to the track camera. **Enter** exits the viewer
  to the race, pause menu or results.

### Opening view for authors

Set `track.opening_view = (section_index, heading_degrees, height)` before
returning the track from `make()`. The section is a zero-based index into
`road.sections`, before branches are numbered for racing. Heading runs
clockwise from +Z. The camera sits 14,000 units back and aims 2,200 units
above the section. Height is measured above the road in units of 100,
from 100 to 25,500. The kit rounds the heading to 1/256 turn.
The optional pose uses the spare word at byte 76 of the XLT1 info block.
Without a pose, the camera opens above the starting grid.

## Make a track

Start with Python 3, NumPy and Pillow. Run these commands from the repository root.
The example creates an editable course outside the game source tree.

```sh
python3 tools/tracks/build.py --new ~/courses/tideway.py
python3 tools/tracks/build.py ~/courses/tideway.py --check --plan ~/courses/build
```

Edit the returned file's `make()` function. Its starting design has a relay
tower, an animated beacon, a grid, pads and a separate repair lane. Replace
the course plan and scenery to suit your own design. The filename seeds the
title and unique model ID. Keep the ID stable when changing the title.
The starter accepts 1–15 lowercase ASCII letters, digits or underscores, beginning
with a letter. Avoid the bundled IDs `karman`, `theed`, `kobe`, `hekla` and `tibanna`.

For a driving review, use this build of the port and your own NTSC game data.
The executable defaults to `build/mac/wipeoutxl`. Relative paths are resolved
from the directory where you run the command.

```sh
export WIPEOUT_XL_DISC="/path/to/Wipeout XL.cue"
export WIPEOUT_GAME="/path/to/wipeoutxl"
python3 tools/tracks/build.py ~/courses/tideway.py --review
```

External designs write to `build/` next to the script. Pass `--out DIR` to
choose another folder. The game reads only the compiled `.trk`. The builder
executes the Python design, so use trusted scripts and packages.

### Install and play

In the debug console's **Files** page, check **Enable Concept tracks** and
choose **Show tracks folder**.
Copy `~/courses/build/tideway.trk` there and restart the game. On macOS the
usual location is `~/Library/Application Support/Psygnosis/WipeoutXL/tracks/`.
Remove a file and restart to uninstall it. The same folder works in portable
mode beside the settings file.

The five built-in tracks come first. The game adds up to eleven more in
filename order. It skips duplicate Concept model IDs, including case variants.
The loader checks the container, parts and selector model, with limits of
16 MiB packed and 32 MiB unpacked. It does not validate every game asset.
Read the log for files skipped during startup.

For isolated testing, `WIPEOUT_TRACK_DIR` overrides the folder without
enabling Concept. An empty value disables scanning. Hidden runs ignore
personal settings and the personal folder. Set `WIPEOUT_CONCEPT_TRACKS=1`
to enable the collection in a hidden run and set `WIPEOUT_TRACK_DIR` to
include a test folder. An explicit `WIPEOUT_TRACK_FILE` works even with
Concept off and loads only that package. This lets you test a new revision
of a bundled track without installing it.

### What to check before sharing

`--review` checks clearance, draws the plan, then races the main route and
each fork, pit or painted repair strip separately. The test driver steers
using the normal pad controls and race clock. Runs are hidden and muted
with temporary saves. The default budget is 9000 fields including the menus.
Increase it with `--frames` for longer courses.

* Read the JSON report next to the package. A passing run completes lap one
  without rescue and crosses the requested branch midpoint. Pit and strip
  checks also require time on a marked repair face. A miss returns a nonzero
  exit status. Review the approach before changing a lane the driver missed.
* Check `largest_drops` for the game section and the corresponding design
  `place`. A speed loss can come from traffic, weapons or a wall. Check the
  contact sheet and use `shoot.py` for a closer look.
* `events` lists triggered models that actually started during lap one. Verify
  the intended cues on each route. Continuous motion and later laps need
  separate inspection. The tests measure reachability with one driver.
  Play the course to judge sightlines, timing and whether the choices feel worthwhile.
* Keep the source and any art needed to rebuild it. Share the package, plan,
  and a representative race view. The disc data stays with the player.

To repeat the checks on the bundled designs, run
`python3 tools/tracks/build.py --review`.
Reports go in `build/track-review/`. Run `python3 -B tools/tracks/test_tracks.py`
for builder and report tests. Setting `WIPEOUT_XL_DISC` also runs in-game
checks for installed tracks, the free camera, animation and race resumption.

## Build and test

Install NumPy and Pillow for the builder. Rebuild the game after changing the
packed files in `assets/tracks/`. To try a single file, set `WIPEOUT_TRACK_FILE`
to its absolute path or use the test tools below. Set `WIPEOUT_GAME` to use an
executable other than `build/mac/wipeoutxl`.

```sh
python3 tools/tracks/build.py --check
python3 tools/tracks/build.py hekla --check --out DIR --textures DIR --plan DIR
# Diagnostic course with labelled faces for checking texture orientation
python3 tools/tracks/build.py _test --out DIR
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/shoot.py DIR/hekla.trk OUT --every 60 --first 3450 --frames 7500
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/drive.py DIR/hekla.trk --driver good --where --frames 18000
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/drive.py DIR/hekla.trk --gates
```

* `--check` clips solid scenery against the inside of the banked road, including
  the forks and pits. It tests the rest pose, samples moving paths at and
  between keys and checks rotors every 30 degrees. Check in the game too.
  A fast object can cross the road between samples.
  Both `--check` and `--review` warn about overlapping, same-facing solid
  faces within each model. Check the named faces for flicker in the viewer.
  The check skips glow cards and does not compare separate models.
* `shoot.py` runs hidden on autopilot. Inspect `OUT/sheet.png` or pass `--menu`
  for the selector. The checkpoint logger holds the clock open.
* `drive.py` tests steering and airbrakes with the normal race clock. Use `average`
  or `good` for two reaction times, or `--driver 1.3,2,1,450,900` to seek alternate
  lanes. Add `xl` to the list of tracks for a comparison with the disc courses.
  Lap times are measured between consecutive crossings in the control log.
  The test tools assume NTSC timing.
* `--gates` uses the slowest flying-lap sector on autopilot plus 50%, rounded
  up to whole seconds. The initial countdown comes from the ship class.

## The way round

* Units are the game's: a road is 3500 wide, a section 1780 long, a ship 450 long; Venom does about 13 000-17 000 a second,
  Rapier 15 000-19 000, Phantom 19 000-24 000. Heights (`h`, y in a model) go **up**. Headings are compass degrees: 0 = +z, 90 = +x.
* The plan is a closed list of `corners((x, z, h, r, 'name'), ...)` in thousands; `helix(...)` gives a part of a circle.
  A *place* is `'name'`, `'name+5000'`, `'name-1200'` (units along the road) or a number (3.5: half way from corner 3 to 4).
* `road.width/height/banked/jump/fork/pit_lane`, then `build()`, then `surface/walls/speed/weapon/grid`; `road.point(road.s(place),
  side, up)` is a point by it, `place.frame(road, place, side, up)` the same with axes for `Model.frame`.
* Start with `designs/_routes.py` for the plan and `designs/_race.py` for the
  road surfaces, lights, boost pads, pickups and checkpoint times.
  `designs/_passages.py` builds the tunnels and open galleries from the
  banked cross sections of the road. The collision rails remain continuous.
  Each venue has its own scenery script, such as `designs/kobe.py`.
* Use `road.pit_lane(start, end)` before `build()` for a repair detour. For
  a painted left shoulder, use `road.repair_strip(start, end)` after
  laying the surface. The right side can still carry a speed pad.
* Gate times are three positive integers in seconds. Allow up to 64 weapon
  pads, counting both sides of a double pad separately.

## Tiles (the road and its walls)

* `t.tile(name, picture)`: 128 x 128, at most 24 of them. On the road a tile's **left edge is the road's side, its right edge the
  road's middle** (the right half of the road shows the mirror image) and its **top is ahead**. On walls make the picture upright as
  seen from the road and turn it with `on_wall(p)`; lettering on the right wall needs its own tile: `on_wall(p, True)` with
  `Profile(..., right=[...])`.
* The names `speed`, `weapon`, `pit`, `start`, `grid` are used by the marking functions (`roads.speed_pad` ...). The game colours the
  speed pads blue, the weapon pads green and the pits red itself, so paint them white and grey.
* `Profile(points, tiles, roof=False)`: the wall's shape, (out, up) from the road's edge, one tile a face. A section has at most
  7 faces: the road's 2, and 2 a side with or without a roof.
* XL's roads: a worn, streaky, *mid-dark* surface, slanted blocks of the track's colour along the sides, an arrow head across the
  middle now and then, plain ones between (`roads.set_of`, `roads.lay`). The walls carry the track's name and stripes.

## Pictures and models

* `t.texture(name, picture, kind='solid'|'cut'|'glow')`: sizes 16 to 128 (a multiple of 4 wide), 16 colours. `cut` has holes (alpha),
  `glow` is added to what is behind (light, flames, halos). Keep to about 40, and the video memory under 90 % (build.py says).
* `m = t.model('name')` (unique, at most 15 letters); `m.move(at, heading, scale, pitch, roll)` or `m.frame(at, x, y, z)`, then
  `face, tiled, box, tube, lathe`; `strut(m, a, b, size, texture)`. A face's corners go clockwise seen from its front, from the top left.
  `both=True` is seen from both sides; `lit=False` keeps its own colour (signs, lamps); colours may go over 1 (up to 2).
* The light is baked: `Light(sun, sun_colour, sky, ground)`, `.lamp(at, colour, reach)` adds lamps, `.fog`; `section.light` and
  `section.tint` for the road (dark in a tunnel).
* A model is at most 32 000 from its middle and 1000 corners; cut long things into pieces of 5-8 sections. No more than 110 models near
  any place, and as a guide 10 000-14 000 polygons in all; the largest pieces nearest the road.
* A texture is best with about 60-120 units a pixel by the road (a 64 picture over 4000-6000 units); windows 1 pixel wide flicker.
* `place.sweep(...)` builds what follows the road (rock faces, pipes, banks), `place.ground(...)` a floor that stays under it,
  `place.Clear(road)` tells how near the road a point is. Nothing solid may stand on the road or hang lower than 3000 over it.
* `t.menu_landmarks`: an optional function taking `(model, road, project)`.
  Add untextured geometry to the rotating menu model. Use
  `model.move(project(road.point(road.s(at))), place.heading(road, at))`
  to build at a bend. The deck is 34 menu units wide. The entire model
  shares a 1,000-vertex budget. See `designs/_miniatures.py`.
* `t.flipbook(name, pictures, ticks)` returns a looping texture. Supply
  2 to 256 equally sized RGB arrays with values from 0 to 1 and a width
  divisible by eight. Each picture lasts `ticks` game frames. All pictures
  share a 16-colour palette and one texture slot. See the river, falls and
  foam in `designs/theed.py`.
* `t.motion`: `spin`, `keys` (a path; `trigger=place`: as the player passes), `blink`, `cycle` (a palette going round), `flash`. Things that
  move need `t.model(name, pivot=their middle)` and corners about the pivot.

## Is it any good?

* Build it, race it, look at every picture of the sheet, and at some at full size. Look for: walls with holes, things
  inside out, stretched or flickering textures, things hanging in the air, the road lost against the ground, empty stretches.
* From everywhere on the lap there is something worth seeing within a second or two, and the next corner can be read.
* `drive.py`: at the same class XL's tracks give the average driver a lap of 47-61 s, places 7-9 of 12 and no rescues.

## Designs for the Unnamed Track

These three courses are not released. `build.py` writes them to `unreleased/`
and the game does not include them. To try them, copy the files to your
custom tracks folder or set `WIPEOUT_TRACK_DIR` to that folder.

| Course | Class | Racing line | Seconds per gate |
| --- | --- | --- | --- |
| Mojave Terminal | Rapier | A desert spaceport. Recharge on the red left half after the drop off the mesa, then take the runway over the gorge. | 22 / 22 / 24 |
| Triton Deep | Venom | An undersea station on the same road, raced slower. Climb the seamount in glass tubes and ride the current across the trench. | 27 / 25 / 28 |
| Isfjorden | Phantom | The same road again in a Svalbard snowstorm. Brake for the chicanes and the two kinks after the fjord. | 21 / 21 / 23 |

Mojave Terminal, Triton Deep and Isfjorden share the road of the disc's
unfinished `track04`. No corner of that road moves. `kit/disc.py` reads it
from `WIPEOUT_XL_DISC`, and the `.trk` file holds only a tile, flags and a
colour for each face. The game puts these on the disc's own faces and leaves
these courses out when the disc lacks that road. Without a disc,
`build.py` skips them.

`designs/_terminal.py` holds what the three share. A place is a section
number. The sections are about twice the usual length, so each road tile
carries two marks and the game spaces the grid and scales speed pads and
weapon ranges to match. Nearly every section has tall walls and a roof.
`t.tile(name, picture, alpha)` cuts windows into them or clears them
altogether. The walls still hold the ships.

The drop after section 136 and the leap after section 203 are too long for
any ship. On these courses every ship that leaves the lip is carried along
a curve to the landing, through the rings of light.

Each course has its own events. At Mojave a chase plane escorts you over
the gorge on the first two laps and the rocket on the summit lifts off on
lap two. At Triton a whale dives beside the crossing on lap one and a manta
glides over it on lap two. At Isfjorden an icebreaker crosses the fjord on
lap one and a weather balloon goes up on lap two.

## Karman Line scenery

After the solar wing, follow the red shoulder left under the PIT sign for
shield repairs. The service lane curves away from the straight and rejoins
before the underpass. Staying right gives you a shorter run and a speed pad.

The first flypast is tied to lap one. On lap two the welder lifts away
when a ship controlled by the player approaches from either the main road
or the pits. The tanker waits until lap three to ignite. The last lap
leaves that straight clear. The tug by the solar farm moves independently.

For a one-shot scene use `t.motion.keys(..., lap=2, trigger=place)` or
`lap=2, radius=11200`. A radius is measured from the player's ship to
the first key in world units. Set `wait=True` to hold that pose before
the event, and `earlier=True` to show it on earlier laps as well.

For a cue that should fire on either path through a split, use
`t.motion.keys(model, keys, trigger=5.23, both_routes=True)`. The builder
pairs the main section with its counterpart on the branch and keeps one
animation clock. Theed uses this for its flock. A plain section trigger
still fires only on the main road. For later laps, set `WIPEOUT_TRACK_EVENTS=1`
to log the lap, tick, section and model each time a cue starts.
