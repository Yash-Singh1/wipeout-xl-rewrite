# The port's own tracks

The class menu's CONCEPT line races five tracks made for this port. Each is a Python script in `designs/`, built by
the kit in `kit/` into one file, `assets/tracks/NAME.trk`, that goes into the program. Nothing in them comes from a
disc: every picture is painted and every model built by its script.

```
python3 tools/tracks/build.py NAME --out DIR --textures DIR --plan DIR    # DIR/NAME.trk, a sheet of its pictures, its map
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/shoot.py DIR/NAME.trk OUT --every 60 --first 3450 --frames 5700
WIPEOUT_XL_DISC=XL.cue python3 tools/tracks/drive.py DIR/NAME.trk [xl] --driver average|good --where
```

`shoot.py` races it hidden on the autopilot and keeps pictures (`OUT/sheet.png` is all of them together; `--menu`: the
class menu; `--scale 2`, `--wide`). `drive.py` drives it with the pad as a person would, and says how it went; `xl` does the
same on XL's own tracks, to compare. Neither needs the program built again (`WIPEOUT_TRACK_FILE`).

## The way round

* Units are the game's: a road is 3500 wide, a section 1780 long, a ship 450 long; Venom does about 13 000-17 000 a second,
  Rapier 15 000-19 000, Phantom 19 000-24 000. Heights (`h`, y in a model) go **up**. Headings are compass degrees: 0 = +z, 90 = +x.
* The plan is a closed list of `corners((x, z, h, r, 'name'), ...)` in thousands; `helix(...)` gives a part of a circle.
  A *place* is `'name'`, `'name+5000'`, `'name-1200'` (units along the road) or a number (3.5: half way from corner 3 to 4).
* `road.width/height/banked/jump/fork/pit_lane`, then `build()`, then `surface/walls/speed/weapon/grid`; `road.point(road.s(place),
  side, up)` is a point by it, `place.frame(road, place, side, up)` the same with axes for `Model.frame`.
* The order of a design: `plan()`, the light, tiles and pictures, `sky.panorama`, the road's tiles and walls, models, motion.
  `designs/starbase.py` is the one to learn from.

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
