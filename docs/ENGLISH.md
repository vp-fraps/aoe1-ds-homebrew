# Age of Empires I · DS Homebrew

[Français](../README.md) · [Development and tests](TESTS.md) · [Companion project](https://github.com/vp-fraps/aoe2-ds-homebrew)

A fan-made real-time strategy game for Nintendo DS and DS Lite. The interface and unit voices use the French edition. The Windows launcher runs the same homebrew ROM in melonDS.

**Bring your own compatible French copy of Age of Empires Gold Edition.** The repository contains source code and tests only. No commercial data, original installer, game download or compiled ROM is supplied.

## Getting started

Use the French Gold Edition. The converter accepts the verified raw CD image `Aoe1.bin` (672,989,520 bytes) or a ZIP containing that image. It uses the base game data.

1. Extract the source archive or clone the repository. Keep your personal game files outside the project directory.
2. Install 64-bit Python 3.12 or later with Tk on Windows x64, then start Docker Desktop in Linux container mode. FFmpeg on PATH enables the optional opening movie.
3. Run **Installer.cmd** and select your game file. The installer uses a private virtual environment and downloads build and emulation tools. It converts your media locally without launching the original installer.
4. Run **Jouer sur PC.cmd** for solo play, **Jouer sans intro.cmd** to skip the film, or **Duel sur PC.cmd** to test a two-window match.
5. For a DS, back up any existing BIN and SAV files first. Then copy the contents of `%LOCALAPPDATA%\AoE1DS\DS-Lite` to the root of your microSD. Keep the BIN files at the root and launch `Homebrew/AoE1DS.nds` using a DLDI-compatible setup.

## First match

At the main menu, X starts a peaceful village, A sets up a random map, START starts a battle, Y starts conquest and L starts at the Bronze Age. In a duel, both consoles must use the same build. Press B on both, then A on the host and X on the guest. The link was tested with two emulated consoles. Physical wireless play is experimental.

| Action | DS | Windows |
|---|---|---|
| Select or inspect | Tap or draw a box | Left click or drag |
| Select visible units of one type | Double tap | Double click |
| Move, gather, attack or set a rally point | L + tap | Right click |
| Scroll quickly | R + D-pad | R + arrows |
| Jump to a forum or open the world map | Tap or hold Y | Tap or hold Y |
| Choose military or villagers | X | X |
| Build with a villager | Tap L then pick a building | L then left click |
| Train or cancel a recruit | A or tap L then A | A or L then A |
| Cancel or halt the group | Tap or hold B | Tap or hold B |
| Context action, age up or research | Tap R | Tap R |
| Help, pause and save | START then R | Enter then R |

Up to 50 units per side. The two games share controls, local duels, map generation and save handling. Building costs, unit roles and progression reflect their respective settings. This is a reduced skirmish game. Campaigns, naval combat and the complete PC tech tree remain out of scope for this build.

The source is licensed under [GNU GPL v3](../LICENSE). The license does not apply to the original commercial media. Keep your own data, converted files and saves private.
