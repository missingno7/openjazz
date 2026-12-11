The first release of this fork of [OpenJazz](https://github.com/AlisterT/openjazz), which plays like the original *Jazz Jackrabbit* 1.3 for DOS. See the [readme](https://github.com/missingno7/openjazz#readme) for what is different.

You need the game's files, which are not included. The shareware version works too.

| Download | For | Tested |
|---|---|---|
| `windows-mingw-x86_64` | Windows, 64-bit | Yes, matches all recordings of the original |
| `linux-glibc2.35-x86_64` | Linux, such as Ubuntu 22.04 or newer. Needs SDL 2 | Yes, matches all recordings of the original |
| `web` | Your own web server. Needs [game files packed](https://emscripten.org/docs/porting/files/packaging_files.html) as `data.js` and `data.data` | Started and played briefly |
| `android-debug` | Android 7 or newer. Needs a keyboard or gamepad, there are no touch controls | Started and played briefly, in an emulator |
| `wii`, `3ds`, `switch`, `psp` | Consoles with homebrew | **No**, they only have been built |

The `README.txt` in each archive tells where the game's files go. On Android, it's `Android/data/io.github.missingno7.openjazz/files`.

Tried it on a console? Please tell how it went.
