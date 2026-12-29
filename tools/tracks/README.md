# Concept circuits

Choose **Racing Class → CONCEPT**, then use left and right to select a course.
Each course has a fixed class, a repair lane and three timed sectors.

| Course | Class | Racing line | Seconds per gate |
| --- | --- | --- | --- |
| Karman Line | Rapier | Take the cyan dive on the left for more boosts or the wider amber climb on the right. Aim for the recovery deck and climb back over it. | 20 / 21 / 20 |
| Theed Falls | Venom | Take the left aqueduct for extra pads or stay low under the three sluices. | 22 / 21 / 21 |
| Kobe Pier 7 | Rapier | Brake after the railway crossing. Switch sides between the offset bridge towers to catch both boosts. | 18 / 18 / 19 |
| Hekla | Rapier | Land the first jump on the banked shelf. Aim for the left pad before the second launch. | 18 / 19 / 18 |
| Tibanna | Phantom | Use the red left half of the straight after the grid to recharge. Tighten your line as the spiral narrows. | 20 / 20 / 20 |

The scripts in `designs/` build the geometry and markings. The builder samples the
[source atlases](art/README.md) for materials and four of the horizons. Karman Line uses
a spherical Earth projected onto a cube around the camera. Gameplay still requires
the player's own game data.

## Build and test

Install NumPy and Pillow for the builder. Rebuild the game after changing the
packed files in `assets/tracks/`. To try a single file, set `WIPEOUT_TRACK_FILE`
to its absolute path or use the test tools below. Set `WIPEOUT_GAME` to use an
executable other than `build/mac/wipeoutxl`.

```sh
python3 tools/tracks/build.py --check
python3 tools/tracks/build.py hekla --check --out DIR --textures DIR --plan DIR
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/shoot.py DIR/hekla.trk OUT --every 60 --first 3450 --frames 7500
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/drive.py DIR/hekla.trk --driver good --where --frames 18000
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/drive.py DIR/hekla.trk --gates
```

* `--check` clips solid scenery against the inside of the banked road, including
  the forks and pits. It tests the rest pose, samples moving paths at and
  between keys and checks rotors every 30 degrees. Check in the game too.
  A fast object can cross the road between samples.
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
* `t.motion`: `spin`, `keys` (a path; `trigger=place`: as the player passes), `blink`, `cycle` (a palette going round), `flash`. Things that
  move need `t.model(name, pivot=their middle)` and corners about the pivot.

## Is it any good?

* Build it, race it, look at every picture of the sheet, and at some at full size. Look for: walls with holes, things
  inside out, stretched or flickering textures, things hanging in the air, the road lost against the ground, empty stretches.
* From everywhere on the lap there is something worth seeing within a second or two, and the next corner can be read.
* `drive.py`: at the same class XL's tracks give the average driver a lap of 47-61 s, places 7-9 of 12 and no rescues.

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
