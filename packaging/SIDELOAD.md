# Sideload OpenSpades on a Retroid Pocket 6 running Armada

The downloadable build is the GitHub Actions artifact `openspades-fedora44-aarch64` from the sideload packaging pull request (the tip of the stack). It is a `.tar.gz` built on Fedora 44 aarch64. It does not contain `pak000-Nonfree.pak` or `font-unifont.pak`. The launcher downloads those from the official `yvt/openspades-paks` release `r33` the first time it runs.

This has not been run on the device. The steps below match Armada as measured on 2026-12-03: user `armada`, Game Mode is Gamescope, Desktop Mode is KDE Plasma, controller input goes through InputPlumber.

## 1. Download the archive

On a computer, open the pull request's Actions run and download `openspades-fedora44-aarch64`. The file inside the zip GitHub adds around the artifact is `openspades-fedora44-aarch64.tar.gz`.

## 2. Copy it to the Pocket

Use either path.

### SSH

1. On the Pocket, open Armada Tools and enable SSH.
2. From the computer, replace `<pocket-ip>` with the address shown on the device:

```sh
scp openspades-fedora44-aarch64.tar.gz armada@<pocket-ip>:~/
```

The SSH user is `armada`.

### USB

1. On the Pocket, open Decky and then Armada Control.
2. Use its USB file transfer and copy `openspades-fedora44-aarch64.tar.gz` into the `armada` home directory.

## 3. Unpack

In Desktop Mode, open Konsole, or use the SSH session:

```sh
mkdir -p "$HOME/OpenSpades"
tar -xzf "$HOME/openspades-fedora44-aarch64.tar.gz" -C "$HOME/OpenSpades"
```

## 4. Player name and presets

The client binary still defaults the player name to upstream's `Deuce`. This archive adds `~/OpenSpades/user-config.cfg`, which the launcher copies on first run to:

```text
~/.local/share/openspades/Resources/SPConfig.cfg
```

Before the first launch, edit `~/OpenSpades/user-config.cfg` if you want a different name or a different controller preset list. `cg_playerNamePresets` is a comma-separated list. Delete either line to drop back to the built-in default. After the first launch, edit `SPConfig.cfg` while the game is closed. The game rewrites that file on exit and keeps the values.

## 5. First launch (Desktop Mode)

```sh
~/OpenSpades/openspades.sh
```

The script needs the network once, to fetch the official paks into `~/.local/share/openspades/Resources/`. It also writes a desktop entry at `~/.local/share/applications/openspades-armada.desktop`. After that, OpenSpades shows up in the Plasma menu.

If the pak download fails, the game still starts and Quick Connect still works. Run the script again when the device is online.

## 6. Game Mode

1. In Desktop Mode, open Steam.
2. Games, Add a Non-Steam Game to My Library, Browse.
3. Select `/home/armada/OpenSpades/openspades.sh`.
4. Return to Game Mode and launch that shortcut.

Steam and Gamescope were not exercised from this repository. If the shortcut does not start, launch `openspades.sh` from Desktop Mode first and confirm the paks downloaded.

## 7. Controller profile

In Armada Control, set InputPlumber's emulation to Xbox 360 or Xbox Series before testing the gamepad. The client speaks SDL's GameController API. Menu navigation does not depend on the in-game binding config. In-game buttons are config values; see `CONTROLS.md` in this tree once that packaging revision is included.

## What to try

- Main menu, Setup, and the server browser with the controller only: move, confirm, back out.
- Server list loads. If it does not, the error text should stay on screen and Quick Connect should still connect.
- The name in use is whatever `user-config.cfg` / `SPConfig.cfg` says.
- Join a public 0.75 server.
- In game: move, aim, fire, aim down sights, jump, crouch, sprint, tools, block color, reload, team/weapon, scoreboard, menu.
- Show FPS and frame time (see `CONTROLS.md`).
- If the rear paddles do nothing, open Controller Test and note the controller name and the button numbers in `SystemMessages.log`.
