# Made with Strata

<img src="media/family-orbit.gif" width="720" alt="Strata as a glowing core with a light in it, and the thirty-six projects below as spheres on three rings around it, joined to the core by thin lines; the camera goes once round">

<sub>The family, drawn by Strata v0.7.0 itself through the Python binding
(`tools/make_family_media.py`). Inner ring, violet: renders and previews.
Middle ring, teal: simulations and views. Outer ring, orange: games. Each
sphere's size is its GitHub repository size on a log scale (read on
2026-10-29; Ophidian, the three tic-tac-toes, Apex and graphik on
2026-11-20, and the twelve added since on 2026-12-07), from
Familiar at 125 KB to Beyond Nations at about 74 MB. The core's
point light gives each one its lit side. A still is in
[`media/showcase/family.jpg`](media/showcase/family.jpg).</sub>

Every public project that draws with Strata, with a picture from the project
itself. Each image is copied from that project's own README or docs at the
commit named under it and downscaled to fit here (a still frame where the
original is an animation; follow the link to see it move), or, where a project has no
pictures yet, taken from its live page. None is a mock-up.

Projects that run in a browser are also in the arcade at
<https://danielstephenson.dev/play>.

- [Games](#games)
- [Simulations and views](#simulations-and-views)
- [Renders and previews](#renders-and-previews)
- [Adding a project](#adding-a-project)

## Games

### Beyond Nations

A sandbox nation-simulation RPG: settlements, resources and rival nations grow
around you. The simulation is C# and reaches Strata through the C ABI.
[Repository](https://github.com/Preponderous-Software/beyond-nations) ·
[play in the browser](https://beyond-nations.play.danielstephenson.dev)

<img src="media/showcase/beyond-nations.jpg" width="480" alt="A Beyond Nations town: a plaza with a well and banner, market stalls with nation-coloured awnings, houses, a storehouse, farms, a palisade and residents">

<sub>`.github/media/settlement-town.png` at `Preponderous-Software/beyond-nations@e012fb0`</sub>

### steading

A USD-native colony sim in C++: OpenUSD is the world, save and mod format over
a flat ECS runtime. It uses the renderer and `modules/save`.
[Repository](https://github.com/Preponderous-Software/steading) ·
[play in the browser](https://steading.play.danielstephenson.dev)

<img src="media/showcase/steading.jpg" width="480" alt="A steading colony from seed 42: settlers, huts around the stockpile and trees on green terrain">

<sub>A frame of `docs/images/timelapse.gif` at `Preponderous-Software/steading@1bc2c3b`</sub>

### Kindling

A cozy first-person frontier homestead game: survey, clear, repair and furnish
a ruined cabin, one winter at a time.
[Repository](https://github.com/Preponderous-Software/kindling) ·
[play in the browser](https://kindling.play.danielstephenson.dev)

<img src="media/showcase/kindling.jpg" width="480" alt="The Kindling cabin room restored: the fire lit, a braided rug, curtains and split logs stacked by the hearth">

<sub>`docs/images/game-m5-home.jpg` at `Preponderous-Software/kindling@7ecf1fe`</sub>

### Atman

A first-person game about Advaita Vedānta, set around chores in a river village.
[Repository](https://github.com/Preponderous-Software/atman) ·
[play in the browser](https://atman.play.danielstephenson.dev)

<img src="media/showcase/atman.jpg" width="480" alt="The river at sunset, the sky orange over dark hills">

<sub>`docs/images/m1-sunset.jpg` at `Preponderous-Software/atman@02386ca`</sub>

### orrery

The whole solar system from real JPL data (DE440s, Horizons, SBDB), at true or
compressed scale, with the overlays and space lighting.
[Repository](https://github.com/Preponderous-Software/orrery) ·
[play in the browser](https://orrery.play.danielstephenson.dev)

<img src="media/showcase/orrery.jpg" width="480" alt="The inner solar system at true distances, planets enlarged, with labelled bodies and thousands of small bodies">

<sub>A frame of `docs/media/hero.gif` at `Preponderous-Software/orrery@8d2c090`</sub>

### Sisyphus

A first-person game about keeping software alive: push the boulder up to the
next release.
[Repository](https://github.com/Preponderous-Software/sisyphus) ·
[play in the browser](https://sisyphus.play.danielstephenson.dev)

<img src="media/showcase/sisyphus.jpg" width="480" alt="Pushing the boulder up the mountain toward the next release">

<sub>`docs/images/pushing.jpg` at `Preponderous-Software/sisyphus@88acead`</sub>

### Familiar

A Halloween night: trick-or-treat, light the lanterns for Samhain, and walk the
town as a cat.
[Repository](https://github.com/Preponderous-Software/familiar) ·
[play in the browser](https://familiar.play.danielstephenson.dev)

<img src="media/showcase/familiar.jpg" width="480" alt="Familiar at 5:32 pm on 31 October: a lit house with a porch lamp, autumn trees against the sunset and a picket fence in the foreground">

<sub>Familiar has no pictures in its repository yet. This one is a screenshot
of the live page (headless Chromium, WebGL 2 on SwiftShader), taken on
2026-10-28.</sub>

### FishE

A fishing-village game. The picture above each place's menu is rendered
offline by Strata from a scene file in the game's `art/` directory.
[Repository](https://github.com/Stephenson-Software/FishE)

<img src="media/showcase/fishe.jpg" width="480" alt="A contact sheet of FishE's nine places: the docks, the shop, the bank, the tavern and five homes, each drawn as a cut-away room">

<sub>`docs/images/stills/contact-sheet.png` at `Stephenson-Software/FishE@6072be4`</sub>

### Ophidian

A snake game in Python. Its 3D window (Strata's Python binding, through
graphik's `grid3d`) and its browser build (the [grid relay](#graphik-grid3d-and-the-grid-relay))
are the same game as its 2D window; the browser starts in 3D and `?view=2d`
picks 2D.
[Repository](https://github.com/Preponderous-Software/ophidian) ·
[play in the browser](https://ophidian.play.danielstephenson.dev)

<img src="media/showcase/ophidian.jpg" width="480" alt="The snake, seventeen pieces long, crossing a level-4 board in the 3D window, with the score, power-up timers and the level's narration">

<sub>Rendered fresh by `tools/strata_snapshot.py --level 4 --ticks 150` at
`Preponderous-Software/ophidian@9c4ffa3` (the same render is proposed for its
README).</sub>

### Tic Tak Toe

Tic Tac Toe against the computer, drawn with pygame. The 3D board comes from
graphik's `grid3d`: a Strata window on the desktop, the
[grid relay](#graphik-grid3d-and-the-grid-relay) in the browser, which starts
in 3D.
[Repository](https://github.com/Stephenson-Software/Tic-Tak-Toe) ·
[play in the browser](https://tic-tak-toe.play.danielstephenson.dev)

<img src="media/showcase/tic-tak-toe.jpg" width="480" alt="The 3D board mid-game: white tiles in a dark frame, two red X pieces and two blue O rings">

<sub>Rendered fresh by `tools/strata_snapshot.py` (the board mid-game) at
`Stephenson-Software/Tic-Tak-Toe@7ea2cc2`.</sub>

### Tic Tac Toe (SDL)

Tic Tac Toe against the computer in C++ and SDL2. On the desktop it loads
Strata's library and draws the board in a Strata window; its browser build
sends the board to the [grid relay](#graphik-grid3d-and-the-grid-relay) and
starts in 3D (`?view=2d` picks 2D).
[Repository](https://github.com/Stephenson-Software/Tic-Tac-Toe-Using-SDL) ·
[play in the browser](https://tic-tac-toe-sdl.play.danielstephenson.dev)

<img src="media/showcase/tic-tac-toe-sdl.jpg" width="480" alt="The SDL game's 3D board in the browser mid-game: red X pieces and blue O rings on white tiles in a dark frame">

<sub>A frame of `docs/images/3d-hero.png` in `Stephenson-Software/Tic-Tac-Toe-Using-SDL`
(a local build of its browser page in headless Chromium).</sub>

### Tic Tac Toe (Web)

A two-player Tic Tac Toe in React, with a move list to step back through.
Its board can be drawn in 3D by the
[grid relay](#graphik-grid3d-and-the-grid-relay), the default where WebGL 2
runs; `?view=2d` picks the 2D board.
[Repository](https://github.com/dmccoystephenson/Tic-Tac-Toe-Web-App) ·
[play in the browser](https://tic-tac-toe-web.play.danielstephenson.dev)

<img src="media/showcase/tic-tac-toe-web.jpg" width="480" alt="The React game in the browser after X wins down the middle column: the 3D board on the left, the move list on the right">

<sub>`docs/images/3d-hero.png` in `dmccoystephenson/Tic-Tac-Toe-Web-App`
(a local build of its page in headless Chromium).</sub>

### Barony

Command armies to capture villages and castles against an AI opponent. The browser client draws the map and the field battles through the [grid relay](#graphik-grid3d-and-the-grid-relay) and Strata's web kit.
[Repository](https://github.com/Preponderous-Software/barony) ·
[site](https://barony.preponderous.org)

<img src="media/showcase/barony.jpg" width="480" alt="A Barony field battle in 3D: seventy blue soldiers and sixty red meet in a ploughed field between two farmhouses, with the army strengths and the battle clock along the top">

<sub>A frame of `docs/images/battle-3d.gif` at `Preponderous-Software/barony@6339a76`</sub>

### Forward Two

An open-world 3D river game: paddle from the mountains to the sea, run rapids on the guide's call, race ghosts and share the river live. The sequel to Forward One.
[Repository](https://github.com/Preponderous-Software/forward-two)

<img src="media/showcase/forward-two.jpg" width="480" alt="A raft with its crew on a green river between forested banks, with a place label above the water">

<sub>`docs/media/river.png` at `Preponderous-Software/forward-two@ec092f7`</sub>

### Pumpkin

Carve a jack-o'lantern in the browser, light it, and line the family's carvings up on one porch.
[Repository](https://github.com/Preponderous-Software/pumpkin)

<img src="media/showcase/pumpkin.jpg" width="480" alt="Five lit jack-o'lanterns with different faces in a row on a dark porch">

<sub>`docs/media/porch.png` at `Preponderous-Software/pumpkin@dbfbc2a`</sub>

### Cauldron

Brew potions by matching the recipe card; get it wrong and something silly happens. A small Halloween game.
[Repository](https://github.com/Preponderous-Software/cauldron)

<img src="media/showcase/cauldron.jpg" width="270" alt="The Cauldron game on a phone: a riddle recipe card above a bubbling cauldron, with eight ingredient buttons and Stir below">

<sub>`docs/images/riddle.png` at `Preponderous-Software/cauldron@a45c5f8`</sub>

### Haunted Hayride

Ride a wagon through a night cornfield and catch the friendly spooks with your flashlight. A small Halloween game.
[Repository](https://github.com/Preponderous-Software/haunted-hayride)

<img src="media/showcase/haunted-hayride.jpg" width="480" alt="A tractor and wagon on a dirt track through a night cornfield, a small ghost beside the track in the beam of a flashlight">

<sub>`docs/media/hayride.png` at `Preponderous-Software/haunted-hayride@50aa1e0`</sub>

### Belfry Bats

Steer a flock of bats home to the bell tower before dawn. A small Halloween game.
[Repository](https://github.com/Preponderous-Software/belfry-bats)

<img src="media/showcase/belfry-bats.jpg" width="480" alt="A flock of bats over a moonlit village flying toward a lit bell tower">

<sub>`docs/images/belfry-bats.png` at `Preponderous-Software/belfry-bats@b3cef53`</sub>

### Ghost Lights

Lead lost little ghosts home through a foggy marsh by lantern light. A small Halloween game.
[Repository](https://github.com/Preponderous-Software/ghost-lights)

<img src="media/showcase/ghost-lights.jpg" width="480" alt="A figure with a lantern in a foggy marsh at night, with three pale ghosts around the lantern's circle of light">

<sub>`docs/images/ghost-lights.png` at `Preponderous-Software/ghost-lights@8b1292f`</sub>

### Second Helping

A walkable 3D harvest fair that teaches ranked choice voting.
[Repository](https://github.com/Preponderous-Software/second-helping)

<img src="media/showcase/second-helping.jpg" width="480" alt="Stacked pie towers labelled Pumpkin and Pecan under a striped tent, with a scoreboard of four pies and their vote counts">

<sub>`docs/preview/towers.png` at `Preponderous-Software/second-helping@e5d94c4`</sub>

### Coastline

A walkable island game that teaches fractals: the coastline paradox, the Koch snowflake and fractal dimension.
[Repository](https://github.com/Preponderous-Software/coastline)

<img src="media/showcase/coastline.jpg" width="480" alt="A character on a headland with a yellow chain laid along the coast above the sea, and a prompt to fetch the one-metre chain">

<sub>`docs/preview/chain.png` at `Preponderous-Software/coastline@d83082c`</sub>

## Simulations and views

### Apex

An ecosystem simulation in Python: grass, rabbits, foxes and the rest, each a
source of energy for another. Its 3D window and browser build draw the grid
through graphik's `grid3d` and the
[grid relay](#graphik-grid3d-and-the-grid-relay); the browser starts in 3D.
[Repository](https://github.com/Preponderous-Software/apex) ·
[open in the browser](https://apex.play.danielstephenson.dev)

<img src="media/showcase/apex.jpg" width="480" alt="A 28 by 28 Apex simulation in 3D: green grass tiles, water, rocks, and animals with eyes spread over the board">

<sub>A screenshot of a local build of the browser page at
`Preponderous-Software/apex@a22dfe7` (headless Chromium, WebGL 2 on
SwiftShader), cropped to the board.</sub>

### graphik (grid3d) and the grid relay

[graphik](https://github.com/Stephenson-Software/graphik)'s `grid3d` draws a
grid game's board in 3D: tiles in a frame and pieces that slide between cells
from tick to tick. On the desktop it drives Strata's Python binding. In the
browser it sends small binary messages (board, pieces, HUD, camera) to
Strata's **grid relay** (`web/kit/grid-relay`, wire format in its `WIRE.md`),
a web-kit scene that slides the pieces between ticks itself; the relay ships
prebuilt in Strata's wasm release from 0.9.0. Ophidian, Tic Tak Toe and Apex
use both; the SDL and React tic-tac-toes talk to the relay directly.
[graphik](https://github.com/Stephenson-Software/graphik) ·
[grid relay](../web/kit/grid-relay/)

<img src="media/showcase/grid-relay.jpg" width="480" alt="The grid relay's test scene: a green snake on a checker board in a wooden frame, a red pickup, two grey blocks and a score label">

<sub>`tests/web/grid-relay/snake-settled.desktop.png` in this repository at
`363baa5`, the grid relay's golden image.</sub>

### Microbiome

A virtual microbial community. Its micro-environments run on `modules/sim` and
are drawn by Strata.
[Repository](https://github.com/Preponderous-Software/microbiome) ·
[open in the browser](https://microbiome.play.danielstephenson.dev)

<img src="media/showcase/microbiome.jpg" width="480" alt="A Microbiome chamber: aerobes, fermenters and cross-feeders over a nutrient field, with population and chamber totals">

<sub>A frame of `assets/strata/micro-environment.gif` at `Preponderous-Software/microbiome@e8799be`</sub>

### env-lib-cpp

Base classes for 2D virtual worlds, with an opt-in 3D view on Strata.
[Repository](https://github.com/Preponderous-Software/env-lib-cpp) ·
[open in the browser](https://env-lib-cpp.play.danielstephenson.dev)

<img src="media/showcase/env-lib-cpp.jpg" width="480" alt="Ten walkers drawn as capsules on an 8x8 board">

<sub>A frame of `docs/media/walkers-3d.gif` at `Preponderous-Software/env-lib-cpp@f4d73b4`</sub>

### viron-strata

A live, read-only 3D view of a Viron environment.
[Repository](https://github.com/Preponderous-Software/viron-strata) ·
[open in the browser](https://viron-strata.play.danielstephenson.dev)

<img src="media/showcase/viron-strata.jpg" width="480" alt="A live Viron environment: two 10x10 grids with coloured cubes on their cells">

<sub>A frame of `docs/media/live-random-walk.gif` at `Preponderous-Software/viron-strata@0aecbca`</sub>

### Replay Player

One player for every `usd-replay/1` simulation replay (microbiome, steading,
Beyond Nations, Kindling), on the desktop and in the browser.
[Repository](https://github.com/Preponderous-Software/replay-player) ·
[open in the browser](https://replay-player.play.danielstephenson.dev)

<img src="media/showcase/replay-player.jpg" width="480" alt="A steading replay of seed 42 at tick 400, with the panel and the scrubber">

<sub>A frame of `docs/media/steading.gif` at `Preponderous-Software/replay-player@7e036bd`</sub>

### asn1-viz

3D views of ASN.1 encodings (UPER/APER bit layouts) and schemas, from asn1c.
[Repository](https://github.com/Preponderous-Software/asn1-viz) ·
[open in the browser](https://asn1-viz.play.danielstephenson.dev)

<img src="media/showcase/asn1-viz.jpg" width="480" alt="The PKIX schemas drawn as a city, with Certificate selected">

<sub>`docs/media/pkix-city.png` at `Preponderous-Software/asn1-viz@f58141f`</sub>

### gardener

A CLI that tends a fleet of repositories. Its dashboard's `/3d` page draws the
garden in WebGL 2 with Strata.
[Repository](https://github.com/Stephenson-Software/gardener)

<img src="media/showcase/gardener.jpg" width="480" alt="The gardener 3D garden with example data: raised beds of plants per organisation inside a fence, a gardener tending one bed and another resting by the shed">

<sub>`docs/img/garden3d-gardeners.png` at `Stephenson-Software/gardener@f589de5`</sub>

### playtester

A Python toolkit for AI playtesting. Strata games can run on its headless
Strata driver, and `pt ghosts` renders where players went with the Python
binding.
[Repository](https://github.com/Preponderous-Software/playtester)

<img src="media/showcase/playtester.jpg" width="480" alt="Three Kindling playtest sessions drawn as ghost trails on a grid">

<sub>A frame of `docs/media/ghosts-kindling.gif` at `Preponderous-Software/playtester@065a16e`</sub>

### ponderosa

A walkable, flyable 3D map of Fort Collins, Colorado, streamed in 500 m tiles over a coarse overview. It includes the pipeline that builds tiles for a whole city from OpenStreetMap and USGS elevation data.
[Repository](https://github.com/Preponderous-Software/ponderosa)

<img src="media/showcase/ponderosa.jpg" width="480" alt="The Fort Collins downtown from the air: grey and brick buildings along a street grid, with a green park and a wooded skyline">

<sub>`docs/images/downtown.png` at `Preponderous-Software/ponderosa@460ea25`</sub>

### old-town-walk

Walk or fly through 2 km by 2 km of Old Town Fort Collins, Colorado, in 3D, as a standalone demo for Windows, Linux and the browser, with then-and-now comparisons against historic photographs.
[Repository](https://github.com/dmccoystephenson/old-town-walk)

<img src="media/showcase/old-town-walk.jpg" width="480" alt="Old Town Fort Collins from the air with street-name labels over the buildings">

<sub>`docs/images/old-town.png` at `dmccoystephenson/old-town-walk@ffe1fdf`</sub>

## Renders and previews

### dansplugins.com

The Dan's Plugins Community site. Its world renders on plugin pages are drawn
headless with Strata from example data.
[Repository](https://github.com/Dans-Plugins/dansplugins-dot-com) ·
[site](https://dansplugins.com)

<img src="media/showcase/dansplugins-dot-com.jpg" width="480" alt="Medieval Factions as an archipelago: eight example factions as islands sized by members, with bridges for alliances">

<sub>`public/renders/medieval-factions-archipelago.jpg` at `Dans-Plugins/dansplugins-dot-com@0ebc359`</sub>

### Minecraft-USD-Exporter

Exports Minecraft Java worlds to OpenUSD. Its preview script renders an export
headless with Strata.
[Repository](https://github.com/Dans-Plugins/Minecraft-USD-Exporter)

<img src="media/showcase/minecraft-usd-exporter.jpg" width="480" alt="An exported Minecraft area with three example factions' claims tinted">

<sub>A frame of `docs/images/strata-preview-day.gif` at `Dans-Plugins/Minecraft-USD-Exporter@65436f9`</sub>

### Seasons

A planned seasonal cycle for Minecraft servers. Its README preview, one year of
the default config over a plains farm, is rendered headless with Strata.
[Repository](https://github.com/Dans-Plugins/Seasons)

<img src="media/showcase/seasons.jpg" width="480" alt="A small plains farm in autumn: a farmhouse, a wheat field, a pond and oak trees, with the season timeline below">

<sub>A frame of `docs/images/seasons-year.gif` at `Dans-Plugins/Seasons@85231d4`</sub>

### usd-asset-gate

A CI quality gate for OpenUSD assets. Its optional preview renders before and after images of a changed asset headless with Strata and a diff between them.
[Repository](https://github.com/Preponderous-Software/usd-asset-gate)

<img src="media/showcase/usd-asset-gate.jpg" width="480" alt="Three panels: two grey cubes before the change, the same cubes with one turned orange after it, and a diff with the changed pixels in red">

<sub>`docs/images/preview-yard.png` at `Preponderous-Software/usd-asset-gate@b9a489d`</sub>

## Adding a project

Add an entry when a public project draws with Strata:

1. Take a picture from the project's own README or docs, at a pinned commit,
   or render one fresh. Do not make one up.
2. Downscale it into `docs/media/showcase/` as a still (at most 480 px wide,
   ideally under 50 KB). Use a still frame of an animation; the whole folder
   stays under 2 MB.
3. Add the entry here with the source path and commit, and, if it fits, a
   thumbnail in the README's "Made with Strata" grid.
4. Add the repository to `PROJECTS` in `tools/make_family_media.py` (its size
   from `tools/make_family_media.py --refresh`) and run it to redraw the family
   picture above.

Private projects are not listed.
