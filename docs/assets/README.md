# H-Hour integration and model review

This branch combines main dc1eff9 and global technology ba66cac. The Saudi landmarks branch is already an ancestor of main. The historical H-Hour-Report.html covers work through 1ed64ef. Its counts, protocol and test results belong to that build.

## Game changes

- 30 unit types and 14 building types. The original 28 unit IDs and all building IDs remain stable. ScoutDrone and SeaDrone are appended as IDs 28 and 29. Both are available at level two. The two production pages and the seven-column production window cover all 30 types.
- The network requires protocol 10 on both peers. Save 13 reads the original 28-type format and the 19-type technology format using the unit count for versions 11 and 12. The latter remaps scout IDs 17/18, including queues and AI memory. Paid building level and tactical pause, timeout and support are independent fields. Keep backups of old saves. The checked-in historical fixtures cover versions 5–9. Both formats of 11/12 still need independent archived samples.
- Research raises buildings in place, keeps paid orders and existing unit models, and preserves sale value. Model-specific cancellation works from both the production matrix and the side panel. Five permanent city scenes coexist with 15 additional protected skyline features. Jizan retains the eight-cell extension.
- The small production preview rotates once every eight seconds. Inspect opens a larger view at a fixed angle. Its renderer shares the battlefield model, shaders and textures. Small list icons are still generic per unit type.

## Design sources

See [reference inventory](references.csv), [rule inventory](roster.csv) and [source checksums](sources.json). The original four PNGs stay with the owner. Cells are numbered from the top left. The arsenal includes eight columns in each of seven rows. The tank lineup has seven columns. The facility grid has 5, 5, 6 and 6 subjects by row, counting the connected wall as one assembly. The technology tree contains seven by seven cells excluding headers. Candidate links are provisional, particularly the two industrial rows, and the mixed defensive structures. The 248 level slots cover the rules currently in the game. Neither inventory counts completed models. Environment, landmark and future classes outside the sheets need separate owner-approved designs.

## Playable armour study

Select the level display, Production, a model and Inspect. Turn by 30 degrees or use Spin. Picking another level keeps the angle. The three bars compare base stats with the same type at level seven. The build time excludes factory and power modifiers. Escape returns to the list. Locked models can be viewed but require research before ordering. The compact list icon represents the type.

The seven panels of Futuristic Tank Progression Lineup are mapped below. The first vehicle uses the existing wheeled recon slot. A main battle tank still requires level two. The client builds these working models from geometry and materials at start-up. They are an interim design pass pending the original export and art review. No additional generation credits were used.

| Reference | Slot | Visible design cues | Near triangles | Far triangles |
| --- | --- | --- | ---: | ---: |
| tank-01-01 | recon L1 | Sand armour, eight wheels, short barrel, elevated sight | 6856 | 1178 |
| tank-01-02 | mbt L2 | Olive hull, exposed road wheels, compact turret | 8223 | 1542 |
| tank-01-03 | mbt L3 | Sand skirts, six side plates, stepped barrel | 8731 | 1726 |
| tank-01-04 | mbt L4 | Two-tone plates, cheek armour and additional sight | 9199 | 1836 |
| tank-01-05 | mbt L5 | Green hull and red sensor pods | 9549 | 1878 |
| tank-01-06 | mbt L6 | Blue-grey panels, radar mast and blue lamps | 10065 | 2004 |
| tank-01-07 | mbt L7 | Wide wedge turret, raised sensor, illuminated barrel shroud | 9883 | 2106 |

Windows client counts from GC_MODELS=1 with no GLBs installed, after subdivision and before upload, summing hull and turret. The far meshes omit internal track hardware. The normal battle shader animates track UVs and wheel rotation with travel. The existing turret pivot remains independent. A validated GLB pair takes priority for that slot. Original design approval, imported textures, measured hardware FPS and visual checks of the rear and moving details remain open.

Run tests/ui/armor.txt for the seven-model field shot, level switching, rotation controls and blocked order. The field lineup uses scripted exhibits. The separate tech.txt scenario builds a factory, researches and delivers an L2 tank. The armor_touch.txt scenario checks both languages at 1200 by 540 on the Windows touch layout. The desktop, touch, tech and arsenal scripts passed locally. The isolated vehicle_glb.py fixture measured 728 marker pixels at L2 and 103 at L3.

## Meshy pilot

Tank-01-02 is the olive main battle tank at level 2. Source pixels (280, 206) to (567, 529) in the 2172 x 724 lineup, with right and bottom exclusive. Meshy task 01a2d0ff-6f89-743e-bbba-003b665a8971 succeeded using T3 smart topology, target 6000 triangles and N1 base colour. Twenty credits were spent. Meshy returned a textured preview and no export formats. No model file, rig, LOD or animation from that task is included. The antennas, light pair and sensor are visible, but the view differs from the source and track detail needs verification. No visual approval or batch production.

## Vehicle import contract

Keep the current C++20 and raylib renderer. For a turret vehicle place prepared near.glb and far.glb under data/models/<unit id>/L<level>/. Both must have two rigid triangle meshes in order, hull then turret, with baked transforms, positions, normals, UV0, a single shared embedded base-colour atlas up to 2048 square and matching UV layouts across LODs. Use +X forward, +Y up, one map cell per unit and the ground at y=0. Turret vertices are relative to the pivot in vehiclePlans. For mbt this is (0.02, 0.305, 0). Align muzzle and ground contact before import. The collision radius stays in units.csv.

The importer caps near and far at 12000 and 3000 triangles, requires fewer triangles at distance, and keeps the existing game art if either part fails. The shared atlas uses mipmaps. Lighting, damage, shadows, camera culling, instanced drawing, suspension and turret aiming use existing systems. Base colour only, with fixed gloss and metal values. No automatic segmentation, skinning, normal map import, track animation or PBR certification. Do not drop a raw fused mesh into the release.

## Verification

On Windows, all 152 core, campaign and network tests passed on a clean rerun. An initial test placed the new shipyard inland and correctly failed save validation. The test now uses the Dammam shore. The 240-unit simulation measured mean 0.59 ms, p99 2.69 ms and worst 3.75 ms per step, against a 50 ms simulation budget. These numbers do not measure graphics FPS.

The arsenal, tech, skyline, scoutflight and scoutsea UI scripts passed locally. The tech script checks the level-two preview and factory delivery. Run python tests/vehicle_glb.py from the repo root after building the Windows client, with Pillow installed. It uses an isolated test-only LOD pair and checks that a marker texture is visible for level 2 and absent from level 3. This verifies the import path only. See GitHub Actions for full platform results.

Before approval, inspect a licensed export from the original task, measure triangles and memory, prepare independent moving parts and LODs, compare matching angles and a full rotation, exercise combat, repair, orders and selection, and capture GPU frame times on identified Windows and Android devices. Remaining scope includes the other assets, rigged infantry, full terrain conversion, additional structures, five quality settings, audio, gameplay additions and final owner approval. No release or merge to main.
