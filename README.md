<p align="center">
  <img src="doc/images/banner.svg" alt="OpenJazz Fidelity: Jazz Jackrabbit (1994), frame by frame" width="100%">
</p>

<p align="center">
  <b>A fork of <a href="https://github.com/AlisterT/openjazz">OpenJazz</a> that plays like the original DOS game, and checks itself against it.</b><br>
  Native C++, with no emulator. Widescreen and network play still work.
</p>

<p align="center">
  <img alt="Reference recordings: 100 of 100 match" src="https://img.shields.io/badge/reference_recordings-100_of_100_match-2ea44f?style=flat-square">
  <img alt="Modelled on Jazz Jackrabbit 1.3" src="https://img.shields.io/badge/modelled_on-Jazz_Jackrabbit_1.3-3b82f6?style=flat-square">
  <a href="doc/licenses.txt"><img alt="License: GPL 2 or later" src="https://img.shields.io/badge/license-GPL--2.0--or--later-6b7280?style=flat-square"></a>
</p>

<p align="center">
  <a href="#what-makes-it-more-accurate">Accuracy</a> ·
  <a href="#how-it-is-checked">How it is checked</a> ·
  <a href="#get-started">Get started</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#status">Status</a>
</p>

---

OpenJazz brought *Jazz Jackrabbit* to modern systems, with gameplay rules of its own. This fork replaces them with the
original's: how Jazz moves, how enemies behave, when bosses strike, even which random numbers come up.

Those rules aren't guesses. They come from [jazz_recon](https://github.com/missingno7/jazz_recon), a **matching
decompilation** of version 1.3: source code that compiles back into the original program, byte for byte.

| **100** | **78 of 79** | **401,086** | **0** |
|:---:|:---:|:---:|:---:|
| recordings of the original game | levels, plus 5 bonus stages | frames compared | differences |

## What makes it more accurate

| | Original OpenJazz | This fork |
|---|---|---|
| **Game speed** | 16 ms steps (62.5 per second) | The original's 59.7 frames per second, or 70.1 in turbo |
| **Movement** | Its own speeds and accelerations | The original's whole-number arithmetic, rounding included |
| **Random events** | None in its levels | The original's random numbers, in the original's order |
| **Bosses** | Special code for two of them | Special code for all nine |
| **Sound** | One set for all episodes | Each episode's own sounds, in the original's four voices |
| **High scores** | None | The original's table and file format |
| **Cheat codes** | In a debug menu | Typed, as in the original |

This is a rewrite in C++ rather than a mechanical translation. Levels, enemies, bosses and bonus stages are simulations that
advance exactly one original frame at a time. Cutscenes, planet approaches, menus, the status panel and the end-of-level
tally follow the original too.

**Quirks are kept** when players would notice them, such as enemies that reappear once they are far enough away, or shields
that hurt what you touch. **Crashes and memory corruption are not.**

## How it is checked

The original game and this fork are given the same key presses. After every frame, their internal state is compared.

```mermaid
flowchart TB
    K["Recorded key presses"] --> O["Original game in DOSBox-X"]
    K --> F["This fork"]
    O --> C["Compare every frame"]
    F --> C
```

In levels that is **38 values per frame**: position, speed, camera, energy, score, the random seed, and every enemy and shot
on screen. These five frames are from the first level. Both games produce exactly these numbers:

| Frame | X | Y | Speed X | Speed Y | Energy | Kills | Random seed |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 204 | 521 | 513 | 6 | 0 | 16 | 0 | 1172187917 |
| 904 | 1958 | 481 | 0 | 0 | 16 | 0 | 4093932767 |
| 1254 | 1733 | 510 | 0 | −5 | 8 | 0 | 4126571246 |
| 2305 | 1828 | 257 | 3 | 0 | 24 | 1 | 1519460699 |
| 2655 | 2152 | 573 | 1 | −8 | 8 | 1 | 2965560613 |

The seed is the strictest test. One random number too many, anywhere, and every later frame differs.

<details>
<summary><b>What this does and doesn't prove</b></summary>

- The levels are those of the version 1.3 CD and *Holiday Hare 1994*. A recording covers about the first minute of play, or a chosen situation. Nobody has compared a complete
  playthrough yet.
- For bonus stages, the score and the random seed are left out, because they never change in the recordings.
- Pictures of levels were compared as well. They match, except for one or two pixels at the water's surface in some levels.
- Menus and cutscenes are checked by eye.

</details>

<details>
<summary><b>Try a comparison yourself</b></summary>

```
OpenJazz --macro <recording> --trace <file.csv> <game directory>
```

This plays a recording in the format of the original's `MACRO.n` files, and writes the state after every frame as CSV. The
reference recordings are not part of this repository. [The simulation's documentation](doc/jj1-simulation.md) has the
details.

</details>

## Still OpenJazz

Accuracy doesn't cost you the modern parts:

- **Widescreen and scaling.** A wider view shows more of the level without changing what happens in it.
- **Network play.** Co-op, battle, team battle and race.
- **Game controllers,** and keys you can change.
- **Optional extras,** all off by default: slow motion, leaving items you don't need, and up to four birds.

<details>
<summary><b>Where it differs from the original on purpose</b></summary>

- A new game first asks whether to play alone or over the network.
- Turbo is faster in every level. In the original, a world's first level runs at normal speed.
- Missing bonus stages are skipped.
- Keys you use to play don't also save, load or change the volume.

The [full list](doc/jj1-simulation.md#compatibility-decisions) is in the documentation.

</details>

## Get started

**1. Get the game's files.** They are not included. Any release of Jazz Jackrabbit 1 should work, even the shareware
version. Version 1.3 is the one this fork is modelled on.

**2. Get this fork.** [Download it](https://github.com/missingno7/openjazz/releases) for Windows, Linux, Android, the web,
Wii, 3DS, Switch or PSP.

**3. Play.** Put `OpenJazz` next to the game's files and start it, or pass it their folder:

```sh
OpenJazz path/to/jazz
```

<details>
<summary><b>Build it yourself</b></summary>
<br>

You need a C++ compiler, [CMake](https://cmake.org) and [SDL 3.4](https://libsdl.org).

```sh
git clone -b fidelity https://github.com/missingno7/openjazz.git
cd openjazz
cmake -B build -S . -DSDL_VERSION=3 -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

More about [building](doc/BUILDING.md) and [platforms](doc/PLATFORMS.md).

</details>

## Controls

| Action | Key |
|---|---|
| Move | <kbd>←</kbd> <kbd>→</kbd> |
| Jump, swim up | <kbd>Left Alt</kbd>, or <kbd>Right Alt</kbd> on Windows |
| Shoot | <kbd>Space</kbd> |
| Change weapon | <kbd>Left Ctrl</kbd>, or <kbd>1</kbd> to <kbd>5</kbd> |
| Pause | <kbd>P</kbd> |
| Save, load | <kbd>F6</kbd>, <kbd>F5</kbd> |
| Full screen | <kbd>Alt</kbd> + <kbd>Enter</kbd> |

Change them in the setup options. The [manual](res/unix/OpenJazz.6.adoc#ingame-controls) lists the rest.

## Status

| Part | State |
|---|---|
| **Jazz Jackrabbit 1** | Playable |
| **Windows, SDL 3** | What this fork is developed and tested on |
| **Linux, SDL 2 and 3** | Matches all recordings of the original |
| **Android, web** | Start and play, not tested further |
| **Wii, 3DS, Switch, PSP** | Built, but not tested |
| **Network play** | Tested on one computer so far, not between two |
| **Jazz Jackrabbit 2** | Not supported |

## Credits

OpenJazz was started by **AJ Thomson** in 2005 and is maintained by **Carsten Teibes**, with
[many contributors](res/unix/OpenJazz.6.adoc#authors). This fork stands on their work.

- Matching decompilation of the original: [missingno7/jazz_recon](https://github.com/missingno7/jazz_recon)
- Original project: [AlisterT/openjazz](https://github.com/AlisterT/openjazz) · [homepage](http://alister.eu/jazz/oj/)
- License: GNU General Public License, version 2 or later. See [licenses.txt](doc/licenses.txt).

<sub>Jazz Jackrabbit™ was made by Epic MegaGames. This project is not affiliated with or endorsed by Epic Games.</sub>
