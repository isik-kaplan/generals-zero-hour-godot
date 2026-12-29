# Coldwake

An unofficial engine for Command & Conquer: Generals – Zero Hour that draws with [Godot](https://godotengine.org). It contains no game data: you need your own installation of the game, and it is only read, never changed.

This is a modified version, begun in December 2026, of the source code that Electronic Arts released under the GNU General Public License version 3, by way of TheSuperHackers' GeneralsGameCode and [GeneralsX](https://github.com/fbraz3/GeneralsX) (revision `e71fb1c79c46c33c9fc855355efbbe806aa98484`). It is not made, supported or approved by Electronic Arts, and has no connection with it. All trademarks belong to their owners.

Licence: GPL version 3 with EA's additional terms, see [gx/LICENSE.md](gx/LICENSE.md).

| Folder | What is in it |
|---|---|
| `gx` | the game's rules and the connection to Godot (`gx/Godot`) |
| `godot` | what draws the game and takes the input |
| `net` | matches between computers, and the server for matches over the internet |
| `next` | the version in which EA's code is replaced piece by piece; not finished |
| `ci`, `.github` | the build on GitHub |
| `test-*`, `check-*` | tests; most need the game's files |
| `reference` | checksums that the tests compare with |

## Download

The newest builds for Windows, macOS (Apple silicon, 15 or newer) and Linux (x86-64) are under [Releases](https://github.com/isik-kaplan/generals-zero-hour-godot/releases/latest). Unzip it outside the game's folder and start Coldwake. It finds a Steam or EA installation by itself, or asks for the folder. Windows and macOS warn about an unknown program, because the builds are not signed; on macOS allow it under System Settings, Privacy & Security. The Linux build is new and has not been played yet. Everybody in a match needs the same version; the main menu shows it.

It is young: expect faults, and please report what you see.

## Play online

MULTIPLAYER, ONLINE: everybody with the same build meets in one lobby. The matches go through a small server, so nobody has to open a port. NETWORK is for the home network, or for friends in one VPN. Play custom maps only with people you trust for now.

For a server of your own, run `docker compose up -d` in `net` and open UDP port 8089. The players then put this into `server.cfg` in the game's save folder, and use NETWORK:

```
[server]
address="your.server:8089"
room="a name for your group"
```

## Build

`.github/workflows/build.yml` has every step. In short: Visual Studio 2022, [godot-cpp](https://github.com/godotengine/godot-cpp) and [vcpkg](https://github.com/microsoft/vcpkg) in folders of that name beside `gx`, then `ci\build-windows.bat` and `ci\package-windows.ps1`. On macOS and Linux: `ci/build-unix.sh` and `ci/package-unix.sh`.
