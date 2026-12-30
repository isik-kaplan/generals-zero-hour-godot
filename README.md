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

The newest builds are under [Releases](https://github.com/isik-kaplan/generals-zero-hour-godot/releases/latest). Everybody in a match needs the same version; the main menu shows it. Coldwake finds a Steam or EA installation of the game by itself, or asks for the folder.

- **Windows**: `Coldwake-setup.exe` installs it for you alone, without administrator rights, and adds `coldwake://` links; or unpack `Coldwake-windows.zip` into a folder of its own. The builds are not signed with a bought certificate, so Windows shows "Windows protected your PC" and "Unknown publisher" at the first start: "More info", then "Run anyway".
- **macOS** (Apple silicon, 15 or newer): open `Coldwake-macos.dmg`, drag Coldwake to Applications and start it there. macOS says that Apple could not check it for malware: click Done, then System Settings, Privacy & Security, scroll down to Coldwake, "Open Anyway", and confirm with your password. Once for the first start.
- **Linux** (x86-64): unpack `Coldwake-linux.tar.gz` and start it there, or run `./install.sh` in it: it installs for you alone, without root, with a menu entry and links; `./install.sh remove` takes it away. It is new and has not been played yet.

At its start the game asks GitHub once whether there is a newer version, and tells it only its own version; "Updates" in the main menu turns that off. An update is installed only when you click, and only when it carries our signature.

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
