# H-Hour (ساعة الصفر)

A real-time strategy game in C++20 with raylib, on a real map of Saudi Arabia, for Windows and Android, alone or with up to five players in a room. It is developed in cloud sessions: Ubuntu, no monitor, no graphics card. Nobody's own computer is needed for building, testing or publishing.

Answer in the language of the request, usually Arabic, in plain words for somebody who plays and directs the game but does not program. Say what changed in the game, not in the code. Say plainly what was not tested or does not work.

## Working here

```bash
make setup     # once in a new session: system packages, compiler, raylib
make -j4       # game, match server and tests, in bin/
make check     # builds, then the core tests and the interface scripts
./test.sh ui sea oil                      # only some interface scripts, a minute or two each
make -j4 windows                          # does the Windows program still compile?
```

- After a change that can be seen, look at the pictures the scripts leave in `/tmp/gc-shots` before calling it done. A new feature gets a core test in `tests/tests.cpp` and, if it has a button, steps in a script in `tests/ui/`.
- All interface scripts take a good ten minutes here, so while working run those that touch the change, and run the core tests (half a minute) always. The workflow spreads the scripts over four computers and is done with everything in about ten minutes.
- The drawing speed cannot be judged here, because the processor draws. `expect ms` in the scripts counts only on a PC with a graphics card. Say so when a change makes drawing heavier.
- `.github/workflows/game.yml` runs on every push: the same tests on Linux, the core tests on Windows, the packed Windows program under Wine, and the Android app. The Windows zip and the APK of each run are among its artifacts. This environment cannot build the APK itself.
- `docs/ARCHITECTURE.md` holds the design, the figures behind the balance and the phases. Read the section you are about to change, and keep it and `README.md` true.

## Getting a change to the players

1. Work on the branch of the session. Commit in small finished steps.
2. When the core tests and the scripts near the change pass, push the branch and wait until the workflow `game` is green for it: `gh api "repos/moathkleap/h-hour/actions/runs?branch=<branch>" --jq '.workflow_runs[0]|[.status,.conclusion,.html_url]'`.
3. Bring it to `main` with an ordinary push, never a forced one. The owner has agreed to this for every finished and tested change, so do not ask again. Never bring a failing or half-done state to `main`; say so instead.
4. **A new version for the players only when the owner asks for it.** Then set `docs/releases/current.txt`, `android:versionName` and a higher `android:versionCode` in `android/AndroidManifest.xml`, write `docs/releases/<version>.md` in Arabic with a short English part, and bring that to `main`. The workflow publishes it. Check that the release is there, then give the owner this link, which always leads to the newest version: https://github.com/moathkleap/h-hour/releases/latest

Players in one room need the same version. Raise `kProtocol` in `net/Protocol.h` when messages change, and mention in the notes that everybody has to update.

## Rules that hold

- A real playable game, never a mock-up: no button without a function, no claimed feature that does not exist. No first-person view. Not a web page.
- The server decides everything about money, ownership and battles (`World::execute`). Never trust a client with it. The computer opponent gets no hidden resources.
- Real borders and places come from the sources in `tools/`, never from guesses. The opponent is a fictional force ("القوة القرمزية"), never a real country. Makkah and Madinah are protected zones.
- Models, textures, sounds and music are made by the game's own code. Ask before adding any file from elsewhere, and only with a licence that allows it. Nothing from other games.
- Real money must never buy an advantage in battle.
- One phase at a time. A phase is finished only when its tests pass.
- Buildings and equipment should look as realistic as possible; the first ones were found too weak.
- Interface: dark metal panels, gold accents, blue light; Arabic from right to left and English from left to right.

## Decided with the owner

- One game for Windows and Android, not two; the same rooms. Two graphics levels: enhanced on the PC, light on phones. A browser version is postponed.
- Five seats with fixed colours: green, red, blue, cyan, purple. All equipment and buildings carry their player's colour, because friend and enemy could not be told apart. Five start cities: Riyadh, Jeddah, Dammam, Tabuk, Jizan; the others are taken in battle.
- Oil from the real fields is the main income. The free extractor of each refinery exists because income was too slow.
- Next, each only when the owner says so: a try on a real phone, a permanent signing key for the APK, more buildings and weapons, a second country, a server on the internet, the Play Store.
- Paid services, new accounts and accepting terms: always ask first.

## This repository is public

No names, e-mail addresses, network addresses, invite links, keys or paths from anybody's computer in files, pictures or commit messages. Saved battles and settings (`saves/`) stay out.
