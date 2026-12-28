# Age of Empires I · DS Homebrew

[Français](../README.md) · [Development and tests](TESTS.md) · [Companion project](https://github.com/vp-fraps/aoe2-ds-homebrew)

A fan-made real-time strategy game for Nintendo DS and DS Lite. Build a village, train an army and play against the computer or a friend in a local duel.

| Choose a mode | Bronze Age village | Attack the red Town Center |
|:---:|:---:|:---:|
| ![Pyramids at sunset above the game mode menu](captures/menu.png) | ![Resources and minimap above five selected soldiers in the village](captures/village.png) | ![Seven blue soldiers attacking the red village near the bridge](captures/assaut.png) |

*These melonDS screenshots show the built-in demo graphics. Importing your French CD adds the original graphics and French unit voices.*

<details>
<summary><strong>View the stylus controls and world map</strong></summary>

| Press **L** to build | Press **A** to train | Hold **Y** for the map |
|:---:|:---:|:---:|
| ![Touch menu showing building costs, including a granary and a storage pit](captures/construction.png) | ![Town Center selected with two villagers in the training queue](captures/formation.png) | ![World map showing both settlements on opposite sides of the river](captures/carte.png) |

Tap to select a unit. Hold **L** and tap a target to give an order. Use the same gesture on the world map to send troops across the map without moving the camera.

</details>

<details>
<summary><strong>View the Windows player</strong></summary>

The Windows launcher runs the same ROM in melonDS. The buttons on the right change with your selection. Here the Town Center is training a villager. Right-click a tree to send the new villager straight to work.

![Windows launcher showing the two DS screens on the left and Town Center controls on the right](captures/windows.png)

</details>

**Bring your own compatible French copy of Age of Empires Gold Edition.** No commercial data, original installer, game download or compiled ROM is supplied.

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
