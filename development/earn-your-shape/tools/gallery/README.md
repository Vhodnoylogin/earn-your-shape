# Release gallery

The gallery runs from a local directory. Keep `index.html`, `gallery.css`,
`gallery.js`, `data.js` and `frames/` together. It needs no service or internet
connection. The comparison slider reveals two recorded images at the same
camera angle. It never interpolates shapes.

## Repeating the captures

Use an isolated Morphbench 0.11.0 RC2 with the matching Earn Your Shape editor
enabled. The [editor tests](../../../morphbench-plugin/src/test/README.md) explain
the browser setup. Use the covered HIMBO 5.8, CBBE 2.0.3, 3BA 2.48 and BHUNP
3.34 NeverNude models, both weight endpoints and their matching TRI files.
Check coverage visually on each generated body before preparing media.
No meshes, textures or TRI files are provided here. The model names are relative
to the isolated catalog and are listed in the generated `w0.json` and `w1.json`.
Set `LP_PLAYWRIGHT` and `LP_CHROME` if Playwright and its browser are external.

Run in PowerShell from `development/morphbench-plugin` with a new output
directory. Set `$url` to your own running loopback host.

```powershell
$gallery = '../earn-your-shape/tools/gallery'
$inputs = 'target/gallery-inputs'
$evidence = 'target/evidence/release'
node "$gallery/scenarios.cjs" $inputs
$common = @('src/test/browser/calibration-capture.cjs', '--url', $url, '--framings', 'body',
            '--views', 'front,side,back,threequarter', '--strictgeometry', 'true', '--singles', 'true')
foreach ($i in 0,1) {
  node @common --fixtures "$inputs/w$i.json" --zoom 1.25 --output "$evidence/rc2-w$i"
  if ($LASTEXITCODE) { throw "Training capture $i failed" }
}
node @common --fixtures "$inputs/w1.json" --zoom 1.19 --scenario "$inputs/workouts.json" --output "$evidence/workouts"
if ($LASTEXITCODE) { throw 'Workout capture failed' }
node @common --fixtures "$inputs/w1.json" --zoom 1.19 --config "$inputs/standalone.json" --scenario "$inputs/nutrition.json" --output "$evidence/nutrition"
if ($LASTEXITCODE) { throw 'Nutrition capture failed' }
node "$gallery/collect.cjs" $evidence target/gallery
if ($LASTEXITCODE) { throw 'Capture verification failed' }
node "$gallery/render.cjs" target/gallery target/posters
```

The collector verifies the current source lock, configuration, profiles, step
sequences, geometry results, camera settings and source PNG digests. It exports
192 original frames and 48 numerical results. Frames are comparable within
each three-state set. The second zoom setting gives the independent exercise
and nutrition series extra margin. The renderer checks the page at multiple
widths and captures ten 1920 × 1080 layouts in each language. Only the `en`
and `ru` directories are publication media. The other renders are layout checks.
The game screenshots have a separate origin and stay outside this gallery.

## In-game comparisons for 0.3.0

The [SE photography procedure](../../src/test/README.md) creates two closed
managed trials from the same disposable starting save. Use `series` for
training and rest and `food` to compare body fat at the same training level.
Select views only after checking clothes, skin tone, framing, lighting and
the visible change in each pair. The game media use no editor illustrations.

Run these examples from this directory. The two trial paths are private.
Use new destinations on your build drive. Set `LP_PLAYWRIGHT` and
`LP_CHROME` if those tools are external.

```powershell
$select = '../../src/test/release/select_frames.py'
python -B $select $trainingTrial series $trainingExport front angle side full
python -B $select $foodTrial food $foodExport front angle side
node game.cjs $trainingExport $foodExport $gallery
node check-game.cjs $gallery
node render-cover.cjs $gallery $emptyMediaDirectory angle
python -B ../gallery_archive.py $trainingExport $foodExport $newGalleryZip
```

Append `--menu <directory>` to include the ten original SkyUI screenshots
from SE 1.7.104. The packager checks each PNG against the
[reviewed catalog](skyui/frames.json) and adds a bilingual viewer. Only
listed screenshots are included. The comparison-only viewer also works
without the optional directory.

Stop on the first nonzero exit. The selector checks the managed receipt,
original save inventory, body weight, skin tone, SHA-256, HUD and camera
position, pitch, yaw and field of view before and after each marked exposure.
It requires an exact camera match for every stage in a given view. The
viewer builder rechecks file digests, starting save identity and profile
measurements. Each displayed measurement is the LP contribution to a
RaceMenu morph. Its value does not express a percentage of muscle or fat.

The portable viewer includes the original covered character frames. Keep
the gallery folder together and open `index.html` in a browser. The query
`?lang=ru&view=angle&pair=12` opens the Russian rest comparison. Test both
languages and all pairs, with direct links, six window widths, keyboard
and pointer control. The cover and header are browser renders of a local
title layout with two unmodified in-game images. Use the original pairs for
the Nexus comparison sliders. Exclude scratch exports, run data, saved games
and local paths from the release.

The final command recreates the viewer in a temporary directory beside
the destination using the two selected exports. Only the viewer files and
named PNG frames enter the ZIP. It reopens the archive and compares every
member against its input. Keep the cover and header outside this ZIP.
