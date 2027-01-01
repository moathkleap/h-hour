# H-Hour integration and model review

This branch combines main dc1eff9 and global technology ba66cac. The Saudi landmarks branch is already an ancestor of main. The historical H-Hour-Report.html covers work through 1ed64ef. Its counts, protocol and test results belong to that build.

## Game changes

- 30 unit types and 14 building types. The original 28 unit IDs and all building IDs remain stable. ScoutDrone and SeaDrone are appended as IDs 28 and 29. Both are available at level two. The two production pages and the seven-column production window cover all 30 types.
- The network requires protocol 10 on both peers. Save 13 reads the original 28-type format and the 19-type technology format using the unit count for versions 11 and 12. The latter remaps scout IDs 17/18, including queues and AI memory. Paid building level and tactical pause, timeout and support are independent fields. Keep backups of old saves. The checked-in historical fixtures cover versions 5–9. Both formats of 11/12 still need independent archived samples.
- Research raises buildings in place, keeps paid orders and existing unit models, and preserves sale value. Model-specific cancellation works from both the production matrix and the side panel. Five permanent city scenes coexist with 15 additional protected skyline features. Jizan retains the eight-cell extension.
- The small production preview rotates once every eight seconds. Inspect opens a larger view at a fixed angle. Its renderer shares the battlefield model, shaders and textures. Small list icons are still generic per unit type.

## Design sources

See [reference inventory](references.csv), [rule inventory](roster.csv) and [source checksums](sources.json). The original four PNGs stay with the owner. Cells are numbered from the top left. The arsenal includes eight columns in each of seven rows. The tank lineup has seven columns. The facility grid has 5, 5, 6 and 6 subjects by row, counting the connected wall as one assembly. The technology tree contains seven by seven cells excluding headers. Candidate links are provisional, particularly the two industrial rows, and the mixed defensive structures. The 248 level slots cover the rules currently in the game. Neither inventory counts completed models. Environment, landmark and future classes outside the sheets need separate owner-approved designs.

## Building evolution

In a match, press L or tap the level in the top bar, then choose Buildings. If a building is selected the catalogue starts there. The 14 building types can be compared at a fixed angle or rotated. Levels below the first valid rule are disabled. Previewing a future level does not issue commands, change the research level or spend funds. Escape returns to technology.

| Reference row | Playable type | Changes by level |
| --- | --- | --- |
| Tree 7 | Headquarters | Radio post, flag office, communications wing, atrium, lookout towers, reinforced frame, illuminated spire and court |
| Tree 2 | Barracks | Field tent, block, upper office, parade ground, guard wing, dish, triple spire |
| Tree 3 | Research | Small dish, dome, large dish, ribbed dome, blue observatory, orbital ring, illuminated globe |
| Tree 1 | Tank factory | Shed, twin lanes, mezzanine, handling arms, second hall, gantry, power core |
| Tree 5 | Air base | Six hangar and tower roof configurations from L2. Runway and four stands retained |
| Tree 6 | Shipyard | Six service hall roof and dock configurations from L2. Slipway and portal crane retained |

The industrial row is assigned to the existing tank factory. The four main rows use 28 whole in-engine meshes with separate near and far geometry. Each upgraded body replaces its predecessor in the renderer. The air and naval rows use 12 roof assemblies over existing models. The eight other types keep six original L1 models and gain 48 complete bodies at L2 to L7. Repair and air defense start at L2. This gives 94 playable building slots in total. The building art is for review, with no Meshy export or visual approval yet. Classes absent from the game rules remain pending. IDs, building lots, production, weapons, save data and the network protocol are unchanged.

Structures.cpp defines the four main families, the moving pump and the delivery truck. Extensions.cpp builds the eight utility and defense families. The three rotating stations have separate assemblies with level-specific pivots. The construction height includes the rotating assembly. Power and refinery exhausts use the original effect positions. Architecture.h contains the arched roofs. Models.cpp builds each level and tracks its construction height. Render.cpp uses the same level for the map, remembered buildings, placement preview, inspection and exhibits. The three-second research reveal can be skipped. The gallery hides the buried foundation. The illustrated lineup in base_evolution.txt uses scripted exhibits and level grants to compare silhouettes. The tech.txt test uses real research and factory production.

Windows checks include the 152 core tests, particularly levels_global_research_preserves_orders, which advances L2 through L7 and checks research cost, health ratio, layout, rally point and paid queue progress. The 240-unit benchmark averaged 0.26 ms per simulation tick with p99 of 1.15 ms. The catalogue tests are facilities.txt and facilities_touch.txt. Touch is simulated under Windows in both interface languages. Physical Android testing and GPU frame timing remain open.

Near and far counts from the Windows client with GC_MODELS=1 and no external models, in level order. Each cell shows triangles at the two distances. Air and naval counts include the retained base.

| Building | L1 | L2 | L3 | L4 | L5 | L6 | L7 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Headquarters | 8216 / 2218 | 9140 / 2198 | 11052 / 2506 | 10826 / 2256 | 12258 / 2936 | 13482 / 3200 | 15754 / 4114 |
| Barracks | 2642 / 626 | 4512 / 792 | 4972 / 850 | 5408 / 982 | 6576 / 1052 | 6372 / 1476 | 5988 / 1256 |
| Research | 3918 / 1134 | 6766 / 1062 | 7094 / 1390 | 9162 / 1470 | 9778 / 1682 | 11654 / 2258 | 11306 / 2172 |
| Tank factory | 5994 / 1466 | 11036 / 1740 | 12306 / 1958 | 14270 / 2354 | 15470 / 2502 | 16982 / 2734 | 15148 / 3052 |
| Air base | — | 34638 / 8124 | 35646 / 8358 | 36154 / 8514 | 36470 / 8666 | 36630 / 8754 | 36966 / 8930 |
| Shipyard | — | 31204 / 6832 | 31476 / 6936 | 31888 / 7060 | 32136 / 7188 | 32632 / 7404 | 33184 / 7548 |

## Utility and defense review

The table below lists candidate reference cells on the facility sheet. Tree row 4 combines different roles. Its columns guide the gun at L1, L2, L3 and L7, missile racks at L4 and L6 and radar at L5. All three retain their own game rules through the other levels. The facility sheet has one view per design. Intermediate variants and rear surfaces are interpretations. Repair shares the armoured workshop reference because there is no dedicated repair view. The original six first-level models remain subject to comparison.

| Facility | Rule | In-engine details |
| --- | --- | --- |
| 01-05 | power | Two cooling stacks, turbine pipes and a ribbed core |
| 04-01 | oilpump | Walking beam, crank and counterweights, second pump from L5 |
| 04-02 | refinery | Tanks, spiral stairs, steam column and flare tower |
| 04-04 | logistics | Loading bays, vehicles, canopy and dispatch tower |
| 02-03 | repair | Open service tracks, moving tool arms and overhead gantry |
| 01-03, 03-04, 03-05 | radar | Dish, arrays, radome and rotating rings |
| 03-02 | turret | Independent gun carriage and level-specific barrels |
| 03-01 | sam | Angled racks, second row from L5 and a top sensor at L7 |

Run tests/ui/support.txt in enhanced mode with GC_MODELS=1 and save stdout to a log. Run python tests/facility_models.py PATH_TO_LOG from the repository root. It verifies both triangle counts for every legal slot and checks that only the three rotating types have a separate head. The checks below include those heads. The gallery and seven scripted exhibit lineups test rendering without paying for research. The oil, air and tech scenarios separately exercise extraction, air defense construction and production. These counts measure geometry and do not establish frame rates or certify art.

| Building | L1 | L2 | L3 | L4 | L5 | L6 | L7 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| power | 6776 / 2424 | 5148 / 1546 | 6904 / 2150 | 7644 / 2550 | 7724 / 2550 | 7968 / 2598 | 8470 / 2702 |
| oilpump | 6940 / 1532 | 4796 / 988 | 6340 / 1144 | 6984 / 1252 | 7918 / 1522 | 9686 / 1678 | 10330 / 1786 |
| refinery | 24140 / 6536 | 14844 / 2872 | 17472 / 3694 | 18168 / 4014 | 19316 / 4422 | 22148 / 5072 | 23256 / 5384 |
| logistics | 18812 / 4082 | 11104 / 968 | 15454 / 1194 | 14012 / 1386 | 17622 / 1562 | 18058 / 1874 | 18586 / 2034 |
| repair | — | 6090 / 1170 | 7522 / 1818 | 7896 / 1994 | 8680 / 2292 | 9416 / 2452 | 10092 / 2744 |
| turret | 6315 / 1532 | 3188 / 1012 | 3768 / 1196 | 4648 / 1356 | 5528 / 2076 | 6530 / 2660 | 5444 / 1700 |
| sam | — | 4080 / 1240 | 4574 / 1340 | 5740 / 1616 | 6872 / 1864 | 8068 / 2176 | 8388 / 2224 |
| radar | 10006 / 1838 | 3228 / 1216 | 4892 / 1124 | 5496 / 1074 | 6372 / 1378 | 7164 / 1522 | 4516 / 1458 |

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
