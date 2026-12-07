# Sideload OpenSpades on a Retroid Pocket 6 running Armada

The downloadable build is the GitHub Actions artifact `openspades-fedora44-aarch64` from the tip of the stack. It is built on Fedora 44 aarch64. It does not contain `pak000-Nonfree.pak` or `font-unifont.pak`. The launcher downloads those from the official `yvt/openspades-paks` release `r33` the first time it runs. Shared libraries the image does not provide, including GLEW, are real files in `lib/` next to `bin/`. Nothing needs `dnf`.

The first device launch, from a tree extracted into `~`, failed with `libGLEW.so.2.2: cannot open shared object file`. That archive stored soname symlinks without their targets. This revision copies the real libraries and sets RPATH to `$ORIGIN/../lib`. It has still not been played through on the Pocket.

Armada as measured on 2026-12-03: user `armada`, home `/var/home/armada`, Game Mode is Gamescope, Desktop Mode is KDE Plasma, controller input goes through InputPlumber. The image is immutable Fedora 44 bootc.

## 1. Download the archive

On a computer, open the pull request's Actions run and download `openspades-fedora44-aarch64`. GitHub wraps it in a zip. Unzip that. The file inside may be `openspades-fedora44-aarch64.tar.gz`, or a plain `.tar` if the download path already decompressed it.

## 2. Copy it to the Pocket

SSH and USB file transfer are both under Quick Access Menu > Decky > Armada Control > Settings.

### SSH

1. On the Pocket, open Quick Access Menu > Decky > Armada Control > Settings and enable SSH.
2. From the computer, replace `<pocket-ip>` with the address shown on the device:

```sh
scp openspades-fedora44-aarch64.tar* armada@<pocket-ip>:~/
```

The SSH user is `armada`.

### USB

1. On the Pocket, open Quick Access Menu > Decky > Armada Control > Settings.
2. Use its USB file transfer and copy the `.tar` or `.tar.gz` into the `armada` home directory.

## 3. Unpack

In Desktop Mode, open Konsole, or use the SSH session. `tar -xf` autodetects gzip, so the same command works for a `.tar.gz` and for a plain `.tar`. Extract into `~/OpenSpades`, not into `~`. An extract into `~` scatters `bin/` and `lib/` across the home directory (`/var/home/armada/bin/openspades`), which is the layout that failed.

```sh
mkdir -p "$HOME/OpenSpades"
tar -xf "$HOME"/openspades-fedora44-aarch64.tar* -C "$HOME/OpenSpades"
```

If a previous attempt left `~/bin/openspades`, do not launch that copy. The new tree is `~/OpenSpades`.

## 4. Player name and presets

The client binary still defaults the player name to upstream's `Deuce`. This archive adds `~/OpenSpades/user-config.cfg`, which the launcher copies on first run to:

```text
~/.local/share/openspades/Resources/SPConfig.cfg
```

Before the first launch, edit `~/OpenSpades/user-config.cfg` if you want a different name or a different controller preset list. `cg_playerNamePresets` is a comma-separated list. Delete either line to drop back to the built-in default. After the first launch, edit `SPConfig.cfg` while the game is closed. The game rewrites that file on exit and keeps the values.

## 5. First launch (Desktop Mode)

An SSH shell does not inherit the Plasma session. The launcher reads `WAYLAND_DISPLAY`, `DISPLAY`, `XAUTHORITY`, and `XDG_RUNTIME_DIR` from the running `plasmashell` or `kwin` process and logs what it picked. It also lists `/run/user/<uid>/wayland-*`. It does not assume the socket is `wayland-0`. Values already set in the shell are left alone. A missing display still exits before the game can save a software renderer.

```sh
~/OpenSpades/openspades.sh
```

The launcher writes `r_renderer: gl` into `SPConfig.cfg` on every start. To keep the software renderer, launch with `OPENSPADES_RENDERER=sw`. It also writes `r_fullscreen: 1`, `r_videoWidth: 1920`, and `r_videoHeight: 1080` so the window matches the Pocket's panel. Override those with `OPENSPADES_FULLSCREEN`, `OPENSPADES_WIDTH`, and `OPENSPADES_HEIGHT`. On the Plasma desktop, when a Wayland socket exists and `SDL_VIDEODRIVER` is not set, the launcher selects SDL's Wayland driver. An explicit `SDL_VIDEODRIVER`, including `SDL_VIDEODRIVER=x11`, is left as set. Over SSH, `SDL_VIDEODRIVER=x11` uses the `DISPLAY` and `XAUTHORITY` copied from the Plasma session. Every run appends a timestamped line to `~/.local/share/openspades/launcher.log`, including the working directory, the driver, and the game's exit code. The client's `milestone:` lines (SDL init, the window, the first swapped frame) are copied into that same file.

The script needs the network once, to fetch the official paks into `~/.local/share/openspades/Resources/`. It also writes a desktop entry at `~/.local/share/applications/openspades-armada.desktop`. After that, OpenSpades shows up in the Plasma menu.

If the pak download fails, the game still starts and Quick Connect still works. Run the script again when the device is online.

## 6. Game Mode

1. In Desktop Mode, open Steam.
2. Games, Add a Non-Steam Game to My Library, Browse.
3. Select `/var/home/armada/OpenSpades/openspades.sh` (`$HOME/OpenSpades/openspades.sh`).
4. Leave the shortcut's compatibility tool unset. Proton and FEX are for other titles. This client is a native aarch64 program.
5. Return to Game Mode and launch that shortcut.

Game Mode is a Gamescope session (`gamescope-session-plus steam`). Gamescope presents a game through that game's Xwayland, so the launcher selects `SDL_VIDEODRIVER=x11` when it sees a Gamescope session and a `DISPLAY`. It does not hand SDL the Gamescope Wayland socket. It also drops `LD_PRELOAD` and `LD_LIBRARY_PATH` inherited from Steam before it sets `LD_LIBRARY_PATH` to the archive `lib/` directory, and it `cd`s to its own directory before starting the client.

A black screen with Steam's B-to-quit overlay means the process is still running and Gamescope has no frame to scan out. The launcher log has a timestamp on every step, and the client adds `milestone:` lines for SDL init, the window, and the first swapped frame. That file is still on disk:

```sh
cat ~/.local/share/openspades/launcher.log
tail -n 80 ~/.local/share/openspades/Resources/SystemMessages.log
```

A missing `launcher.log` means the script never ran (the shortcut target is not this file, or the dynamic linker stopped `/bin/sh` before the script could clear `LD_PRELOAD`). Desktop Mode can still launch `openspades.sh` from a terminal to confirm the paks downloaded.

## 7. Controller profile

In Quick Access Menu > Decky > Armada Control, set InputPlumber's emulation to Xbox 360 or Xbox Series before testing the gamepad. The client speaks SDL's GameController API. Menu navigation does not depend on the in-game binding config. In-game buttons are config values; see `CONTROLS.md` in this tree once that packaging revision is included.

## What to try

- Main menu, Setup, and the server browser with the controller only: move, confirm, back out.
- Server list loads. If it does not, the error text should stay on screen and Quick Connect should still connect.
- The name in use is whatever `user-config.cfg` / `SPConfig.cfg` says.
- Join a public 0.75 server.
- In game: move, aim, fire, aim down sights, jump, crouch, sprint, tools, block color, reload, team/weapon, scoreboard, menu.
- Show FPS and frame time (see `CONTROLS.md`).
- If the rear paddles do nothing, open Controller Test and note the controller name and the button numbers in `SystemMessages.log`.
