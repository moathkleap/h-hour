# H-Hour Remaining Requirements

This checklist records the implementation state observed in the 0.5.0 source before extending it. A UI control or data entry alone does not count as gameplay behavior.

## Verified existing systems

- [x] HQ based elimination and last surviving team victory (`World::checkVictory`); existing tests cover ordinary city loss and HQ destruction.
- [x] City readiness, income and nearby support can fall during combat and recover; cities are map sites, not destructible building entities.
- [x] Makkah and Madinah are no combat/capture zones.
- [x] Seven technology levels, research, building upgrades, unit stats and level-specific appearance are in the existing data, simulation and renderer.
- [x] Unit/building production, local save migration, city readiness persistence and authoritative multiplayer views are implemented.
- [x] Shared rally points and sequenced plans are implemented in the simulation, UI and save/network state.
- [x] Saudi terrain, roads, 33 city sites, district-based construction and the existing Jizan construction area are represented and tested.
- [x] AI uses the shared command rules and has Easy, Normal and Hard difficulty settings; README records known balance limitations.
- [x] Synthesized effects, music, combat alerts and event camera behavior exist.

## Implemented in this phase

- [x] Add distinct permanent 3D city models for Riyadh, Jeddah, Dammam, Al-Kharj and Jizan.
- [x] Keep the models in the city renderer as geographic decoration, outside combat entity state.
- [x] Add a simulation regression test for the five city records and continued play while each is attacked.

## Remaining work

- [ ] Expand unit categories and strategic abilities beyond the current 17 units; integrate every addition through production, AI, UI, persistence, rendering and network state.
- [ ] Add the requested fourth Expert difficulty and scenario tests without undisclosed resource or damage cheats.
- [ ] Extend rally and plan controls with the requested grouping, pause/resume and robust recovery behaviors where current behavior is incomplete.
- [ ] Improve attack alerts with region/type/severity/direction and quick-response actions; test multiplayer behavior and notification throttling.
- [ ] Add missing audio event coverage and state-driven music transitions where current synthesized cues do not cover them.
- [ ] Expand terrain-aware movement, effects and large-army performance coverage.
- [ ] Add multiplayer persistence/compatibility scenarios and the missing team victory, technology and visual-tier regression cases.
- [ ] Reassess the five major cities' strategic protection semantics. Keep their geographic models permanent while preserving the current capture and readiness mechanics unless game rules are explicitly changed.
- [ ] Build the game and run core/UI/network tests after each implementation phase.

## Validation

- [x] GitHub Actions run 37 completed successfully: Linux and Windows builds, Android build, Windows core tests, Linux core tests, all four Linux UI partitions and the downloaded Windows program scenarios under Wine.
- [x] `git diff --check` passed locally.
- [ ] The full gameplay specification remains broader than this phase; see the remaining work above.
