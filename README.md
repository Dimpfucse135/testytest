# Keep Gravity Momentum

Keeps the player's vertical velocity unchanged whenever gravity switches.
For Geometry Dash 2.2074 (Geode 4.10.2) and 2.2081 (Geode 5.11.2).

## Build on GitHub (no tools to install)
1. Put these files in a new GitHub repository, including the `.github` folder.
2. Open the Actions tab and wait for the "Build" run.
3. Download the artifact matching your GD version and platform, and unzip it.
4. Copy the `.geode` file into your `geode/mods` folder and restart the game.

## Build locally (Geode CLI and SDK installed)
    geode sdk update v5.11.2      # for 2.2081
    geode sdk install-binaries
    geode build

For 2.2074, copy `mod-2.2074.json` over `mod.json` and use SDK v4.10.2.

## Notes
- Progress and completions are not saved while the mod is enabled.
- Replace `yourname` in both mod.json files with your own name.
