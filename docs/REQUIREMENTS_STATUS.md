# H-Hour RTS implementation and validation

## Technical checklist

- [x] Keep the existing C++20 world, fixed ticks, data rules, path fields, seven technology levels, mission scripts, fog filtering, server authority and HQ elimination.
- [x] Keep all cities as persistent map sites. Reserve distinct permanent landmark models for Riyadh, Jeddah, Dammam, Al-Kharj and Jazan. Expand Jazan by eight cells without changing the height map, coastline, roads, cost or slope tests.
- [x] Extend production from 17 to 28 units. Use the 14 existing building types. The roster table in the README lists all 11 additions and their unlocks. Level one remains the starting level. Later research, upgrade and maintenance multipliers remain in the existing rules.
- [x] Use the existing mixed producer rally control, including group changes, removal, upgrades, save and owner views. Reject prohibited destinations. Keep stage editing, insertion, five-stage execution, hold/clear conditions and return/defend choices. Add reorder, pause, resume, cancellation, deadlines and allied reinforcement gates.
- [x] Add Expert for skirmish and network seats. The same economy, visibility, power, build, production and combat rules apply. Expert considers upkeep, counters, front-line rallies, scouting sorties, airlift, two-stage reconnaissance and HQ threats. Campaign stars and scenario modifiers keep their original three levels.
- [x] Add tactical report controls, contact direction from visible forces, threat, victim, quiet and response indicators, frequency and severity settings. Keep nearby manual orders and active plans intact. Local notification windows expire. Preferences persist independently of battle saves.
- [x] Use the existing synthesizer and mixer for boarding, retreat, upgrades, failed stages, pausing and resuming. Vary the two-layer score with planning, fire, danger and match end. Preserve voice caps, alert ducking and victory/defeat cues.
- [x] Preserve ground, sea and flight navigation and terrain effects. Allow larger unit spacing, stop reporting movement into a blocked cell, and use a shorter flow-field step near persistent obstacles. Airlift reuses the berth, rider, landing, fuel, upkeep and aircraft systems.
- [x] Add versioned save and network state and presentation helpers independent of raylib.

## Where the changes live

| Area | Implementation |
|---|---|
| Simulation | `core/include/gc/{Data,Map,Types,World}.h`, `core/src/{World,Plan,Data,Air,Sea,Ai,AiSea}.cpp`, `data/rules/units.csv` |
| Compatibility | `core/include/gc/Save.h`, `core/src/{Save,View}.cpp`, `net/Protocol.h` |
| Controls, models, effects and audio | `client/Game*`, `Lobby`, `Main`, `Storage`, `Text.h`, `Presentation.h`, `Models.h`, `Outfits`, `Vehicles`, `Town`, `Render` |
| Validation | `tests/tests.cpp`, `tests/ui/{cinema,plan,sound}.txt`, `test.ps1`, existing GitHub Actions |

## Validation evidence

- Built the Windows client, server and test executable with LLVM-MinGW and raylib. All 148 tests in the Windows core suite passed on the revised implementation. The loopback match delivered 11,990 views, averaged 5.5 KB/s per player and recorded a 10.4 ms worst tick. All 23 Windows interface scenarios passed with 461 checks, including the original touch coordinates, 23.22 ms in battle and 16.58 ms in the mission benchmark. The final screenshot review identified missing Arabic numeral glyphs in the page selector, now using the digits supported by the existing game font. See the PR for platform results.
- Ran the five-city test, actual team HQ combat, destruction of five non-HQ building types, loss of all troops and income, and victory by last HQ. The zero-income fixture removes the normal HQ stipend only in its local test rules.
- Checked 53 factory and 18 airfield footprints in the new belt on the shipping map. These are alternative positions, some overlapping. Existing earthwork and access tests remain enabled.
- Tested production and mid-queue save/load of each specialist, owner-view replication, level-seven passengers, VTOL loading and unloading, missile jamming, interception, Expert spending and exploration, host selection, reinforcement arrival, stage timeout, paused save and rally retention. Exercised the existing loopback network match.
- Generated a version 10 save from commit 5a1b0b8, then loaded it in a version 12 build. Technology 5, a level 4 factory, the queued tank and 9.27% production progress survived. The reader retains branches for versions 5–9 and 11. Those versions were not individually replayed.
- The first Windows UI pass exposed touch input covered by the taller planner. Retesting the original taps at 1200 by 540 produced a two-stage plan. A convoy regression led to limiting the short-step recovery to units within 18 cells and stalled for eight seconds. A ranged engagement on Linux exposed a camera test that only counted units near the shooter. It now checks visible formations at both ends of a volley.
- A 224-unit, eight-plan run averaged 0.11 ms per tick with a 0.87 ms 99th percentile and 5.54 ms worst tick. A separate 35-minute Expert versus Hard sample reached 179 units, averaged 0.55 ms and had a 61 ms spike during concurrent work. It ended at the time limit. These are observations on one machine.

## Scope and remaining validation

- The original campaign objectives, surrender and disconnect rules remain intact. HQ elimination is the normal skirmish and team victory rule. Makkah and Madinah retain their separate noncombat restrictions. Major cities can change hands and lose readiness.
- Visuals use four equipment tiers over seven levels, type-specific building extensions and shared model parts. Landmarks are stylized. Specialist teams inherit category sounds. No new building class, recorded dialogue, dedicated music track per economic phase, UE5 runtime or independent missile-design subsystem was added.
- Strategic effects cover simulated long-range fire, interception, jamming, scouting and temporary city disruption. Availability of a reserve order does not guarantee arrival. A quiet report means six seconds without a new hit. The direction is an estimate from visible contacts. Fog can hide the attacker.
- A transport that loses its passengers cannot restore their old group orders. Landing creates fresh unit IDs at the retained health and level. Persistent online match restoration, exhaustive tactical combinations, long multi-platform balance series, physical phone profiling and frame-by-frame checking of every model remain unverified or outside this patch.
- Next priority is to run seeded head-to-head series across starting cities, profile peak simulation ticks and model memory on real phones, then tune future units and Expert responses against those measurements.
