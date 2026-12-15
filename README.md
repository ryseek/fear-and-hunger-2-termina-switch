# Fear & Hunger 2: Termina for Nintendo Switch

Play **Fear & Hunger 2: Termina** offline on a first-generation Nintendo Switch with Atmosphère. This unofficial port combines a native homebrew launcher with a converter for your own [Windows copy of Termina](https://mirohaver.itch.io/fear-hunger-termina).

The converter builds the launcher on your computer, checks your game files and creates a folder ready to copy to microSD. It requires no console keys.

## What you need

- A Switch 1 with Atmosphère and access to the full-memory Homebrew Menu.
- The original **Windows 1.9.1** download, `TERMINA_WIN_FULL.zip`. Leave it zipped.
- [Python 3.10 or newer](https://www.python.org/downloads/) and [Docker](https://www.docker.com/products/docker-desktop/) running on your computer. The first build needs internet access to download the compiler image and Switch V8 libraries.
- About 2 GB free on the card and enough space on your computer for the output and Docker image.

## 1. Convert the game

Download the source with **Code → Download ZIP** and extract it. Open a terminal in the folder containing `convert.py`. Keep your purchased ZIP outside the source folder.

On macOS or Linux, run this command if the game is in Downloads.

```sh
python3 convert.py "$HOME/Downloads/TERMINA_WIN_FULL.zip"
```

On Windows, start Docker Desktop in Linux container mode and run this in PowerShell.

```powershell
py -3 convert.py "$HOME\Downloads\TERMINA_WIN_FULL.zip"
```

You can also pass the path to an extracted, unmodified `www` folder. A successful run verifies **4,572 game files** and the launcher, then prints **Ready**. If the output folder already exists, add `--output Termina-SD-new` to choose another folder.

## 2. Copy to microSD

Merge the new `Termina-SD/switch` folder into the `switch` folder on your card. Keep any existing homebrew and save folders. Check the layout before ejecting the card.

```text
switch/
  F2H2-nx/
    F2H2-nx.nro
    www/
      js/main.js
      data/System.json
      audio/
      fonts/
      img/
      movies/
```

**Keep the output private.** It contains the game you purchased. Only the source project belongs on GitHub.

## 3. Play

Hold **R** while opening an installed game. Keep holding through profile selection until the Homebrew Menu opens. Launch **Fear & Hunger 2: Termina**. If you see *Applet Mode*, close the menu and repeat the full-memory launch. Opening Album alone gives the game too little memory.

Use the left stick or D-pad to move, **A** to confirm, **B** to cancel, **X** or **+** for the game menu and **Y** to run. Hold **−** for two seconds to open the port settings.

Saves are stored in `switch/F2H2-nx/save/`. Back up that whole folder before updating. To update the launcher alone, replace only `F2H2-nx.nro`.

## Troubleshooting

- **Game files differ.** The converter checks the tested Windows 1.9.1 release. Try the original itch.io download without mods or edits.
- **Docker fails.** Start Docker and check that `docker info` works. If you already built the V8 SD launcher, add `--loader "/path/to/F2H2-nx.nro"` to reuse it offline without Docker.
- **Missing files.** Run `python3 convert.py --verify Termina-SD` to recheck the output. You can replace `Termina-SD` with the root of a mounted card. Look for an extra `switch/switch` or `www/www` level.
- **Game closes.** Save a private copy of `switch/F2H2-nx/log.txt` before restarting. Include the last error and the steps that led to it in a bug report. Leave game files and personal data out of reports.

## About the source

This port adapts [r4lix/fh-nx](https://github.com/r4lix/fh-nx/tree/2a221f77f0fe7a01b0d98bb2b37668bcf514ce3b) for Termina. The native runtime is under `host/` and `src/`. The scripts under `host/js/` provide the compatibility layer. The game loads its own scripts and artwork from your private copy.

`build_loader.py` verifies the Switch V8 download and uses a pinned devkitPro compiler image. Only the temporary source and toolchain folder is mounted during compilation, with networking disabled. The game stays on your computer. To run the converter tests without the game, use `python3 -m unittest discover -s tests`.

Fear & Hunger 2: Termina is by Miro Haverinen / Happy Paintings. This is an independent fan project. Thanks to r4lix, devkitPro, libnx, switch-v8, FFmpeg, Dear ImGui, stb, libogg and libvorbis. See the notices under `third_party/`. The upstream fh-nx snapshot has no project-wide license file.
