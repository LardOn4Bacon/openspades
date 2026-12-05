# Porting notes: Retroid Pocket 6 on Armada OS

This fork (`LardOn4Bacon/openspades`) is an independent port of OpenSpades. v1 target: the Retroid Pocket 6 running Armada OS (arm64), controller-first, with online play on public servers. This file is the plan. It does not change the game.

The tree these notes were checked against is `master` at `ff9b3e71`. License stays GPLv3 (`LICENSE`). Credits stay in `AUTHORS`. Do not add `pak000-Nonfree.pak`, or any other non-free asset, to the repo or as its own download.

## Platform

Armada OS is a community SteamOS-like Linux for ARM handhelds ([armadaos.dev](https://armadaos.dev/), [armada-os/armada](https://github.com/armada-os/armada)). Base is Fedora bootc. Device support comes from ROCKNIX. The build follows the Bazzite/Universal Blue pattern ([credits](https://armadaos.dev/project/credits/)). Release current when these notes were gathered: [20261109](https://github.com/armada-os/armada/releases/tag/20261109) (2026-11-09). The RP6 checked below is a later image, 20261116. The RP6 is listed as SM8550 ([supported devices](https://armadaos.dev/devices/supported-devices/)).

That release ships Mesa 26.2.6, Gamescope 3.17.0-ogc1, InputPlumber 0.83.0, and Plasma 6.8.2. The Mesa package set includes `mesa-dri-drivers`, `mesa-vulkan-drivers`, `mesa-libGL`, and `mesa-libEGL`, plus Turnip A740 and SM8550 Freedreno patches ([mesa/build.sh](https://github.com/armada-os/armada-packages/blob/main/mesa/build.sh), [mesa/PATCHES.md](https://github.com/armada-os/armada-packages/blob/main/mesa/PATCHES.md)). Drivers are open (Freedreno GL, Turnip Vulkan), not the Qualcomm blob.

Game Mode is Gamescope. Desktop Mode is KDE Plasma ([desktop mode](https://armadaos.dev/using-armada/desktop-mode/)). Software is installed from the Armada Store (Decky), Bazaar (Flatpak), and APKs via Waydroid. SSH is turned on under Decky, then Armada Control, then Settings. The default user is `armada`. PortMaster does not list Armada ([FAQ](https://portmaster.games/faq/)). Armada Control can present the gamepad as an Xbox 360, Xbox Series, Steam Deck, or DualSense pad ([Armada Control](https://armadaos.dev/using-armada/armada-control/)).

The Retroid Pocket 6 ([product page](https://www.goretroid.com/products/retroid-pocket-6-handheld)) is a Snapdragon 8 Gen 2 (SM8550) with an Adreno 740, 8 or 12 GB LPDDR5x, a 5.5" 1080p 120 Hz AMOLED, analog L2/R2, hall sticks, and active cooling.

## What this tree does

**Renderer.** `r_renderer` defaults to `gl`. The other renderer is `sw` (`Sources/Gui/SDLRunner.cpp`). GL goes through GLEW and desktop OpenGL (`Sources/Gui/SDLGLDevice.cpp`, `CMakeLists.txt`). There is no GLES or EGL backend. Startup treats GL as unusable unless these extensions are present (`Sources/Gui/StartupScreenHelper.cpp`):

- `GL_ARB_multitexture`
- `GL_ARB_shader_objects`
- `GL_ARB_shading_language_100`
- `GL_ARB_texture_non_power_of_two`
- `GL_ARB_vertex_buffer_object`
- `GL_EXT_framebuffer_object`

Shaders in `Resources/Shaders/` are legacy desktop GLSL (`attribute`, `varying`, `gl_FragColor`). The files have no `#version` line. `Sources/Draw/GLProgramManager.cpp` prepends feature `#define`s and compiles that text.

**Input.** The game loop calls `SDL_Init(SDL_INIT_VIDEO)` only (`Sources/Gui/SDLRunner.cpp`) and handles keyboard, mouse, wheel, and text input. Nothing under `Sources/` references `SDL_GameController` or a joystick subsystem. The splash window also inits `SDL_INIT_TIMER`. No path inits a gamepad.

**Dependencies.** CMake, SDL2, SDL2_image, OpenGL, GLEW (skipped on Apple), zlib, libcurl, FreeType, opus, and opusfile. A Linux build that does not use vcpkg also needs libXext (`CMakeLists.txt`). OpenAL is a runtime load, not a default link: `Sources/Audio/ALFuncs.cpp` dlopens `libopenal.so.1`, then `libopenal.so.0`, then `libopenal.so`. ENet 1.3.17 is bundled (`Sources/ENet/include/enet/enet.h`).

**CI.** `.github/workflows/ci.yml` builds Windows (Win32), macOS (x86_64), and Nix on `ubuntu-22.04`. There is no arm64 job.

**Paks.** Assets in `Resources/` are packed into `pak002-Base.pak`, `pak005-Models.pak`, `pak010-BaseSkin.pak`, `pak050-Locales.pak`, and `pak999-References.pak` (`Resources/CMakeLists.txt`). `OPENSPADES_NONFREE_RESOURCES` defaults to ON. On Unix that runs `Resources/downloadpak.sh`, which downloads [OpenSpadesDevPackage-r33.zip](https://github.com/yvt/openspades-paks/releases/download/r33/OpenSpadesDevPackage-r33.zip) and extracts `pak000-Nonfree.pak` and `font-unifont.pak` (`Resources/PakLocation.txt`). `pak000-Nonfree.pak` is not compatible with GPLv3: do not commit it, and do not publish it as a standalone file. `font-unifont.pak` is the GPLv2 Unifont pack. `README.md` calls that file `font-uniform.pak`; the scripts use `font-unifont.pak`.

`flatpak/jp.yvt.OpenSpades.json` is the packaging template in this tree. It fetches the same r33 zip as Flatpak `extra-data`, and `flatpak/disable-nonfree-download.patch` keeps the build from downloading those paks while compiling. The manifest itself sets no architecture filter. The published Flathub app is reported as x86_64-only because its `flathub.json` sets `only-arches` ([flathub/jp.yvt.OpenSpades](https://github.com/flathub/jp.yvt.OpenSpades)). That Flathub file was not re-read for this note.

## Chosen path

Build native aarch64 Linux. Package it as an aarch64 Flatpak based on `flatpak/jp.yvt.OpenSpades.json`, or as a `$HOME` tarball with a `.desktop` file and a Steam non-Steam shortcut so Game Mode can launch it. Leave `r_renderer=gl` and use Mesa desktop GL (Freedreno). Armada already ships that as `mesa-libGL`.

v1 is not an APK, not a PortMaster package, and not a GLES rewrite. The client is a desktop GL program with the extension list above, PortMaster does not target Armada, and Waydroid would be a separate Android port. A GLES backend is optional later. This Pocket 6 already exposes an OpenGL 4.6 compatibility profile (see Device checks). What is still open is whether that profile advertises every extension startup requires.

Paks built from `Resources/` can go in the package. Keep `pak000-Nonfree.pak` out of git and out of CI artifacts. If an install needs it, fetch it at install time (as the Flatpak `extra-data` source does) and do not upload that pak by itself.

## Online play

The client speaks Ace of Spades 0.75 and 0.76. `ProtocolVersion::v075` is 3 and `v076` is 4 (`Sources/Core/ServerAddress.h`). `NetClient::Connect` passes that value as the ENet connect data (`Sources/Client/NetClient.cpp`).

`cl_serverListUrl` defaults to `http://services.buildandshoot.com/serverlist.json` (`Sources/Gui/MainScreenHelper.cpp`). Snapshot from 3 Dec 2026, 8:25 PM PT, not rechecked while writing this file: that HTTP URL returned 500, and `https://services.buildandshoot.com/serverlist.json` returned 200 with 43 servers (42 live 0.75, one stale 0.76). With the HTTP default, the in-game browser should fail. Direct connect does not use this URL.

**Hypothesis, not confirmed by a compile.** In the Linux block of `Sources/AngelScript/source/as_config.h` (`defined(__linux__) && !defined(ANDROID)`), a 64-bit target selects `AS_X64_GCC` when `defined(__LP64__) && !defined(__arm64__) && !defined(__PPC64__)`. The file never tests `__aarch64__`. The 32-bit ARM branch tests `__arm__` / `__ARMEL__`, which aarch64 does not set. Linux aarch64 compilers define `__aarch64__` and `__LP64__`, and they usually do not define `__arm64__` (the Apple block in the same file is the one that checks `__arm64__`, and that block does select `AS_MAX_PORTABILITY`). If `__arm64__` is unset, the Linux block takes the x86_64 calling convention instead of the final `AS_MAX_PORTABILITY` fallback. That would break AngelScript, which runs the menus and the server browser. Confirm with a preprocessor dump or by opening the menu on device. The fix is to recognize aarch64, or to force `AS_MAX_PORTABILITY`.

`NetPacketWriter::Write` for 16- and 32-bit values emits explicit little-endian bytes. `NetPacketWriter::Update` for a `uint32_t` does not: it stores the host value through an unaligned `uint32_t*` and comments that this assumes a little-endian machine with unaligned stores (`Sources/Client/NetClient.cpp`). aarch64 is little-endian and normally allows that store, so this is low risk. Still join a live server on the device before treating online play as done.

## Ticket plan

One pull request each, all against this fork's `master`. Do not open them on `yvt/openspades`.

1. CI: aarch64 Linux build on GitHub Actions. No non-free paks in the artifacts.
2. AngelScript on Linux aarch64: fix the calling-convention selection, or build with `AS_MAX_PORTABILITY`.
3. Online play: HTTPS as the default server-list URL, a failed fetch that leaves the client usable, direct connect unchanged. Join a live 0.75 server on the device.
4. Packaging: aarch64 Flatpak, or a tarball plus `.desktop` and a Steam shortcut. Fetch paks at install time.
5. Controller menu navigation (`SDL_GameController`): main menu, setup, server browser. The player name is not typed: `cg_playerName` defaults to `LardOn4Bacon` in config (the script default today is `Deuce`, in `Resources/Scripts/Gui/MainScreen/CreateProfileScreen.as`), with controller-pickable presets.
6. Handheld default binds for in-game controls.
7. Measure frame time at 1080p on the device, then tune. Keep the before and after numbers.
8. Later, optional: a GLES backend.
9. Later, optional: a PortMaster package.
10. Low priority, last: an on-screen keyboard. Jhmaal does not plan to chat, and the name is set from config as in ticket 5. Use the Steam OSK in Game Mode if it works; otherwise an in-game keyboard, and only if a text field still needs it.

## Device checks

Measured by Jhmaal on his RP6 on 2026-12-03, over SSH. SSH is toggled under Decky, then Armada Control, then Settings. The login is `armada`. `glxinfo` needs a display, so this session used `eglinfo`.

Verified that day:

- `/etc/os-release`: Armada `20261116.298ad1a`, `ID_LIKE=fedora`, `VERSION_ID=44`.
- `eglinfo -B`: the GBM platform and the surfaceless platform initialized. Wayland and X11 `eglInitialize` failed. That is expected over SSH, where there is no display session.
- First EGL device: freedreno, FD740. OpenGL 4.6 Core Profile and OpenGL 4.6 Compatibility Profile, Mesa 26.3.0, GLSL 4.60. OpenGL ES 3.2, GLSL ES 3.20.
- Second EGL device: llvmpipe. That is the software renderer. The game should use the freedreno device.

Mesa on this image is 26.3.0. The 20261109 release notes cited above say 26.2.6. Desktop GL 4.6 compatibility is present, which is the profile the current renderer needs.

Still unverified: the full required extension list (`GL_ARB_multitexture`, `GL_ARB_shader_objects`, `GL_ARB_shading_language_100`, `GL_ARB_texture_non_power_of_two`, `GL_ARB_vertex_buffer_object`, `GL_EXT_framebuffer_object`). `eglinfo -B` did not enumerate them. Confirm at first launch.

Also not run on that SSH session: `vulkaninfo --summary`, `cat /proc/bus/input/devices` (or `evtest`), and `curl -sI https://services.buildandshoot.com/serverlist.json`. The panel's exact pixel size and the physical control layout are still unchecked. A graphical session is needed before `$XDG_SESSION_TYPE`, `$XDG_CURRENT_DESKTOP`, and `$WAYLAND_DISPLAY` mean anything; this login had none.
