# Retroid Pocket 6 rear buttons (InputPlumber)

Measured on the device: `gpio-keys` (`event2`) reports `KEY_VOLUMEUP`, `BTN_C` (306), and `BTN_Z` (309). InputPlumber holds that node (`EVIOCGRAB`). Pressing the rear buttons produces no evdev events on the virtual Xbox pad (`event8`, `045e:0b12`, name `Microsoft Xbox Series S|X Controller`) and none on `InputPlumber Keyboard` (`event6`). The same pad does report `BTN_SOUTH` for the A button. The buttons are dropped inside InputPlumber. This build of the game does not read `/dev/input` itself.

The notes below are from InputPlumber `0f4b199` (release 0.85.0) and SDL `2.32.10` (the version `ci/fedora-aarch64-build.sh` builds).

## Why the Series pad stays silent

`BTN_C` is not a capability. In `src/input/event/evdev.rs` the key match has no `BTN_C` arm, so it falls through to `Capability::NotImplemented`. `process_event` then returns without sending it. `BTN_Z` is `GamepadButton::QuickAccess`, not a paddle. A capability map on the source runs before that fallback (`src/input/source/evdev/gamepad.rs`): a mapped code is translated, and an unmapped code still takes the fallback.

`rsinput_type1` (`rootfs/usr/share/inputplumber/capability_maps/rsinput_type1.yaml`) maps `BTN_Z` to `LeftPaddle1` and `BTN_C` to `RightPaddle1`. Those two capabilities are not on the `xbox-series` target. `get_model_capabilties("xbox-series")` in `src/input/target/xpad.rs` adds `Screenshot` only. `LeftPaddle1`, `LeftPaddle2`, `RightPaddle1`, and `RightPaddle2` are added only for `xbox-elite`. `targets.rs` `write_event` sends an event only to a target that lists that capability, and otherwise traces "No target devices capable of handling this event" and returns. That matches a grabbed `gpio-keys` node whose rear buttons never appear on `event8` or `event6`. The same drop is why `50-onexplayer_apex.yaml` was switched to `xbox-elite` in commit `ce610fe`: paddle capabilities "under xbox-series [are] silently dropped".

`xbox-series` is the node on this machine. `create_virtual_device` names it `Microsoft Xbox Series S|X Controller` and uses USB id `045e:0b12` (`BusType(3)`, vendor `0x045e`, product `0x0b12`). It inserts `BTN_TRIGGER_HAPPY1` through `BTN_TRIGGER_HAPPY4` into the key bitmap for every model, including Series. Nothing in `event_codes_from_capability` emits those four codes for a paddle. Paddle capabilities emit:

| Capability | evdev code |
| --- | --- |
| `RightPaddle1` | `BTN_TRIGGER_HAPPY5` |
| `RightPaddle2` | `BTN_TRIGGER_HAPPY6` |
| `LeftPaddle1` | `BTN_TRIGGER_HAPPY7` |
| `LeftPaddle2` | `BTN_TRIGGER_HAPPY8` |

`xbox-elite` is the target that both lists those capabilities and inserts `BTN_TRIGGER_HAPPY5` through `BTN_TRIGGER_HAPPY8`. Its uinput name is `Microsoft X-Box One Elite 2 pad`, id `045e:0b00`. Upstream `50-ayn_odin2.yaml` already targets `xbox-elite` and attaches a source named `gpio-keys-paddles` with `capability_map_id: rsinput1`. This machine's node is named `gpio-keys`, and the live virtual pad is the Series target, so that upstream file is not the config that is running.

Config files are read from `/etc/inputplumber/devices.d` and `/usr/share/inputplumber/devices`, and capability maps from `/usr/share/inputplumber/capability_maps` and `/etc/inputplumber/capability_maps.d` (`src/config/path.rs`). Files are sorted by filename. The first composite config that matches the machine and the new source device claims that device (`src/input/manager.rs`, `on_source_device_added`). A later config then sees the source as already in use. Capability maps are stored by `id`; a later file with the same `id` replaces the earlier one (`src/config/capability_map.rs`).

## User config

Do this on the handheld. It does not change the game.

1. See which composite is active and which file it came from:

```bash
inputplumber devices list
inputplumber device 0 info
inputplumber device 0 targets list
```

`targets list` on this hardware shows `xbox-series`. `device 0 info` prints the composite `Name`. The usage docs find that file with a fixed-string search of the same `name:` line, for example `grep -R -l -F 'name: AYN Odin 2' /usr/share/inputplumber/devices /etc/inputplumber/devices.d`. Use the name from `device 0 info`, not a guessed one. Keep that file's `matches:` block and its existing gamepad source. The steps below only add the `gpio-keys` source and change the target.

2. Write the capability map. `BTN_Z` and `BTN_C` are the only rear-button codes on `event2`. `KEY_VOLUMEUP` is not in this map, so it still follows the unmapped path.

```bash
sudo mkdir -p /etc/inputplumber/capability_maps.d
sudo tee /etc/inputplumber/capability_maps.d/rp6-gpio-paddles.yaml >/dev/null <<'EOF'
# yaml-language-server: $schema=https://raw.githubusercontent.com/ShadowBlip/InputPlumber/main/rootfs/usr/share/inputplumber/schema/capability_map_v2.json
version: 2
kind: CapabilityMap
name: RP6 gpio-keys paddles
id: rp6-gpio-paddles
mapping:
  - name: BTN_Z to LeftPaddle1
    source_events:
      - evdev:
          event_type: KEY
          event_code: BTN_Z
          value_type: button
    target_event:
      gamepad:
        button: LeftPaddle1
  - name: BTN_C to RightPaddle1
    source_events:
      - evdev:
          event_type: KEY
          event_code: BTN_C
          value_type: button
    target_event:
      gamepad:
        button: RightPaddle1
EOF
```

3. Copy the live composite to a filename that sorts first, then set the target and the `gpio-keys` source. Replace `STOCK.yaml` with the path from step 1.

```bash
sudo mkdir -p /etc/inputplumber/devices.d
sudo cp STOCK.yaml /etc/inputplumber/devices.d/00-rp6-rear-paddles.yaml
```

In `00-rp6-rear-paddles.yaml`:

- Set `target_devices` to `xbox-elite` (remove `xbox-series` if that is the only gamepad target).
- Add this source next to the existing gamepad source. The name is `gpio-keys`, which is the node evtest showed, not `gpio-keys-paddles`.

```yaml
  - group: gamepad
    capability_map_id: rp6-gpio-paddles
    evdev:
      name: gpio-keys
      handler: event*
```

4. Restart and check the target id:

```bash
sudo systemctl restart inputplumber
inputplumber device 0 targets list
```

The gamepad row must be `xbox-elite`. If it is still `xbox-series`, `00-rp6-rear-paddles.yaml` did not claim the devices (the `matches:` block does not fit this machine, or another file sorts earlier). `inputplumber device 0 info` shows the source list; `gpio-keys` has to be on it.

5. Verify with evtest. The event number changes after the restart. Select the device named `Microsoft X-Box One Elite 2 pad`, not the old Series node and not `InputPlumber Keyboard`.

```bash
sudo evtest
```

Press one rear button at a time.

- `BTN_Z` is `LeftPaddle1`, which this target emits as `BTN_TRIGGER_HAPPY7` (press value 1, release value 0).
- `BTN_C` is `RightPaddle1`, emitted as `BTN_TRIGGER_HAPPY5`.

`BTN_TRIGGER_HAPPY6` and `BTN_TRIGGER_HAPPY8` stay unused. There are only two gpio-keys buttons. `KEY_VOLUMEUP` is unchanged by this map.

## What SDL and the game see

SDL 2.32.10 does not treat `BTN_TRIGGER_HAPPY1`–`4` as paddles. The built-in `Xbox Series X Controller` string for `050000005e040000120b000000783f80` (`src/joystick/SDL_gamecontrollerdb.h`) has no `paddle` fields. The Linux backend maps paddles only when the vendor is Microsoft (`0x045e`) and the key bitmap has all of `BTN_TRIGGER_HAPPY5` through `BTN_TRIGGER_HAPPY8` (`src/joystick/linux/SDL_sysjoystick.c`):

| SDL button | evdev code | InputPlumber capability | gpio-keys code |
| --- | --- | --- | --- |
| `SDL_CONTROLLER_BUTTON_PADDLE1` | `BTN_TRIGGER_HAPPY5` | `RightPaddle1` | `BTN_C` |
| `SDL_CONTROLLER_BUTTON_PADDLE2` | `BTN_TRIGGER_HAPPY7` | `LeftPaddle1` | `BTN_Z` |
| `SDL_CONTROLLER_BUTTON_PADDLE3` | `BTN_TRIGGER_HAPPY6` | `RightPaddle2` | none |
| `SDL_CONTROLLER_BUTTON_PADDLE4` | `BTN_TRIGGER_HAPPY8` | `LeftPaddle2` | none |

The header comments in `include/SDL_gamecontroller.h` describe Elite paddle positions. The table above is the assignment in `SDL_sysjoystick.c`, which is what this binary runs.

`Sources/Gui/GamepadInput.cpp` dispatches those SDL buttons as `Paddle1`–`Paddle4`. The defaults are:

| SDL button | config token | default action |
| --- | --- | --- |
| `PADDLE1` (`BTN_C`) | `cg_padToolSpade` (`RightStick,Paddle1`) | spade |
| `PADDLE2` (`BTN_Z`) | `cg_padToolGrenade` (`Paddle2`) | grenade |
| `PADDLE3` | `cg_padToolBlock` (`Paddle3`) | block, no rear button |
| `PADDLE4` | `cg_padToolWeapon` (`Paddle4`) | weapon, no rear button |

After the Elite pad is the one SDL opens, the two rear buttons use those default tool binds. No game change is required for that.

The game opens one GameController. It prefers the InputPlumber elite GUID (`5e040000000b`, `045e:0b00`) over the series GUID (`5e040000120b`, `045e:0b12`), then the first other gamecontroller. The match is the GUID vendor and product, not the device name. `Tests/GamepadChoiceTest.cpp` checks that order.

On the device, this switched the live target and the rear buttons worked:

```bash
sudo inputplumber device 0 targets set xbox-elite mouse touchpad keyboard
```

They showed up as `BTN_TRIGGER_HAPPY5` and `BTN_TRIGGER_HAPPY7` and did spade and grenade in game. A reboot puts the target back.

## Why a reboot returns xbox-series

`50-retroid_pocket6.yaml` already asks for `xbox-elite` and `keyboard`. That is the file in InputPlumber `1822d1e7` (the commit `packages/inputplumber/BASE.env` pins as 0.79.0 in armada-os/armada-packages `f02c7c89`) and the same `target_devices` list in tag `v0.85.0`. `target_devices` is lines 33–38 of that yaml: `xbox-elite`, then `keyboard`. It does not list `xbox-series`, `mouse`, or `touchpad`.

Boot does not stop there. `armada-controller-type.service` (`system_files/usr/lib/systemd/system/armada-controller-type.service` in armada `0eaabf61`) is `After=inputplumber.service` and its `ExecStart` is `/usr/libexec/armada/controller-type apply`. `apply` calls D-Bus `SetTargetDevices` on every composite device. `target_devices()` in that script (lines 107–112) sends the saved type plus `keyboard` and `mouse`, and adds `touchpad` when the type is `xb360` or `xbox-series`. `tests/controller-type-test.py` line 18 locks that list as `xbox-series`, `keyboard`, `mouse`, `touchpad`. That is the set that comes back after a reboot. `SetTargetDevices` (`src/dbus/interface/composite_device.rs` lines 194–216 in InputPlumber v0.85.0) only replaces the running targets. It does not write a config file, so `inputplumber device 0 targets set` lasts until the next `apply`.

`controller_type` is read from `/etc/armada/controller.conf` (`controller-type` lines 9 and 49–60). If the value is missing or not one of the device's types, the first entry of `ARMADA_IP_TARGETS` is used. `system_files/usr/lib/armada/devices/defaults.conf` lines 39–42 set that list to `deck-uhid,xbox-series,xb360,ds5` and say the first entry is the default. `retroid-pocket-6.conf` does not set `ARMADA_IP_TARGETS`. `device-env` sources `defaults.conf`, then for model `Retroid Pocket 6` sources `retroid-pocket-6.conf` (lines 5, 39, and 46–48). `xbox-elite` is not in `CONTROLLER_TYPES` (lines 13–18), so `controller.conf` cannot store it. An unknown value is ignored and the first listed type is applied instead.

An `/etc/inputplumber/devices.d` file is not enough. InputPlumber reads that directory (`src/config/path.rs` lines 37–46) and sorts by filename before directory (`path.rs` lines 96–101), so a `00-` file would be chosen ahead of `/usr/share/inputplumber/devices/50-retroid_pocket6.yaml`. `armada-controller-type.service` then runs and replaces those targets. The helper therefore does not install a composite yaml. The composite-device schema is not used.

## Making elite survive a reboot

From the extracted archive:

```bash
sudo ./tools/rp6-rear-buttons.sh install
```

That writes `/etc/systemd/system/openspades-rp6-rear-buttons.service` and enables it. The unit is `After=inputplumber.service armada-controller-type.service`. Its start command is `/usr/bin/inputplumber device 0 targets set xbox-elite mouse touchpad keyboard`, retried for 15 seconds. It does not change `/usr`. Running `install` again rewrites the same unit. `sudo ./tools/rp6-rear-buttons.sh uninstall` disables the unit and deletes that file. The current boot keeps whatever target is already set; the next boot follows Armada again.

After install, reboot, then:

```bash
inputplumber device 0 targets list
```

The gamepad row has to be `xbox-elite`. `openspades.sh` stays unprivileged. If `inputplumber device 0 targets list` succeeds and does not mention the target this unit was installed with, the launcher prints one line pointing at `sudo ./tools/rp6-rear-buttons.sh install` plus that target. With no unit installed, the line still expects `xbox-elite`.

`install` with no argument is `xbox-elite`. `sudo ./tools/rp6-rear-buttons.sh install ds5-edge` writes the same unit with `inputplumber device 0 targets set ds5-edge keyboard mouse` and a `# RP6_TARGET=ds5-edge` line. Running `install` again with the same argument rewrites the same bytes. `uninstall` disables the unit and deletes that file, and a second `uninstall` is still a no-op. Neither command writes under `/usr`.

`ds5-edge` is the motion target. The device measured `modinfo: ERROR: Module vhci_hcd not found` on this image, so InputPlumber's `deck` target (the one that calls `load_vhci_hcd` and uses USB id `28de:1205`) cannot be created. `deck-uhid` on the RP6 composite stays `28de:12f0`, and SDL 2.32.10's Steam Deck HIDAPI driver only claims `28de:1205`.

InputPlumber 0.83.0 (`4ed1f50c`, the pin in armada `298ad1a`) creates `ds5-edge` with `UHIDDevice::create` (`src/input/target/dualsense.rs`, `create_virtual_device`). `src/input/target/mod.rs` maps `ds5-edge` to `ModelType::Edge` and `BusType::Usb`, so the id is `054c:0df2` (`DS5_EDGE_VID` / `DS5_EDGE_PID` in `src/drivers/dualsense/driver.rs`). The USB input report is 64 bytes (`USBPackedInputDataReport` in `hid_report.rs`). `get_capabilities` lists `Capability::Gyroscope(Source::Center)` and `Capability::Accelerometer(Source::Center)`. Armada patch `0005` emits those same two capabilities from the FastRPC source, and `write_event` delivers an event only to a target that lists it. `LeftPaddle1` is still written to `left_fn` and `RightPaddle1` to `right_fn`.

SDL 2.32.10's PS5 HIDAPI driver (`src/joystick/hidapi/SDL_hidapi_ps5.c`) sets `sensors_supported` for vendor `0x054c` without a calibration reply. A 64-byte first report is the USB enhanced path, and `SetEnhancedMode` then registers gyro and accel at 250 Hz. `SetJoystickSensorsEnabled` sets `report_sensors`, which is what `SDL_GameControllerSetSensorEnabled` calls. The Linux HIDAPI backend enumerates `hidraw` (`src/hidapi/linux/hid.c`), not the Wayland socket. The Fedora aarch64 job builds this SDL with `-DSDL_WAYLAND=ON` and links the game to `/usr/local/lib64/libSDL2` (`ci/fedora-aarch64-build.sh`). Wayland is the video driver. The sensor reports ride hidraw either way.

The uhid node is InputPlumber's, not the game's. Before the live `targets set`, these are read-only:

```bash
modinfo uhid
ls -l /dev/uhid
systemctl show inputplumber -p User -p Group
cat /run/armada/gyro.env
```

`gyro.env` on this device is already `INPUTPLUMBER_FASTRPC=1`. `/dev/uhid` has to exist. InputPlumber opens it; the game does not.

## Gyro

The game reads one SDL game controller (`Sources/Gui/GamepadChoice.h`). It prefers the InputPlumber elite GUID (`5e040000000b`, `045e:0b00`). Gyro aim uses `SDL_GameControllerSetSensorEnabled` and `SDL_CONTROLLERSENSORUPDATE` on that controller. If `SDL_GameControllerHasSensor` is false for the gyro, aim from motion stays at zero. The cvars do not invent a sensor.

### (a) The RP6 has an IMU. Stock InputPlumber 0.79.0 does not read it

The store spec list does not mention motion ([Retroid Pocket 6](https://www.goretroid.com/products/retroid-pocket-6-handheld): processor, RAM, storage, Android 13, the 5.5" 1080p panel, cooling, battery, analog triggers, hall sticks, Wi-Fi, Bluetooth, OTA). LineageOS lists Accelerometer and Gyroscope as peripherals ([wiki](https://wiki.lineageos.org/devices/RP6/), [RP6.yml](https://github.com/LineageOS/lineage_wiki/blob/main/_data/devices/RP6.yml)).

InputPlumber `1822d1e7` (tag message `chore(release): 0.79.0`, 2026-09-03) is the commit `packages/inputplumber/BASE.env` still names in armada-os/armada-packages. `50-retroid_pocket6.yaml` at that commit has two evdev sources (`AYN Odin2 Gamepad` `2020:3001`, and `gpio-keys`) and targets `xbox-elite` and `keyboard`. There is no `iio:` and no `fastrpc:` block. The same yaml text is in InputPlumber `4ed1f50c` (0.83.0). Commit `8223a04` added that file and nothing else.

The IIO driver in that tree (`src/drivers/iio_imu/driver.rs`) only reads a device `industrial_io` can find by name. Nothing in the RP6 composite asks it to. The capability map on those sources is `rsinput1`, which maps keys, not accel or gyro.

The image measured on the device is Armada `20261116.298ad1a` (`PORTING.md` device checks; `os-release` commit `298ad1a8`). That commit's `packages/inputplumber/BASE.env` in armada-os/armada is `VERSION=0.83.0`, `COMMIT=4ed1f50c7801e4f91fd17ce1a7b2b9d8d8b82e69`, not the armada-packages pin. On top of 0.83.0 the image applies `patches/0005` through `0009`. `0007-feat-ssc-device-enablement.patch` adds this source to `50-retroid_pocket6.yaml` and leaves the target as `xbox-elite`:

```yaml
  - group: imu
    fastrpc:
      name: fastrpc-adsp
    config:
      imu:
        # QMI8658 orientation
        mount_matrix:
          x: [0, -1, 0]
          y: [0, 0, 1]
          z: [-1, 0, 0]
        gyro_auto_calibration: true
```

`packages/armada-ssc/README.md` says the Snapdragon Sensor Core serves the gyro and accelerometer, and a board has gyro when `data/<device id>.tar.gz` exists. `data/retroid-pocket-6.tar.gz` is in that package. `system_files/usr/libexec/armada/armada-ssc` writes `/run/armada/gyro.env`. `INPUTPLUMBER_FASTRPC=1` only when that archive's unpacked directory exists and `ARMADA_GYRO` is not `0` (the default is `1`). Patch `0005` says the manager ignores FastRPC devices unless that variable is `1`, and that gyro is passed through in rad/s. `inputplumber.service.d/armada-gyro.conf` loads that file with `EnvironmentFile=-/run/armada/gyro.env`.

So the chip is there, and this image's InputPlumber can read it over FastRPC. Upstream 0.79.0's RP6 yaml does not.

### (b) Which targets SDL can see motion on

A target receives an event only when its capability list contains that event. Otherwise `write_event` in `src/input/composite_device/targets.rs` traces "No target devices capable of handling this event" and returns.

`xbox-elite` does not carry gyro. `get_model_capabilties("xbox-elite")` in `src/input/target/xpad.rs` adds the four paddle buttons and `Screenshot`. It does not add `Gamepad::Gyro` or `Gamepad::Accelerometer`. `get_abs_info` is the two sticks, `ABS_Z`/`ABS_RZ`, and the hat. The virtual device is uinput, id `045e:0b00`, name `Microsoft X-Box One Elite 2 pad`. `xbox-series` and `xb360` use the same struct with even fewer buttons.

SDL 2.32.10 does not invent sensors for that node. `LINUX_JoystickOpen` adds `SDL_SENSOR_GYRO` / `SDL_SENSOR_ACCEL` only when a second evdev node was classified as an accelerometer and shares `EVIOCGUNIQ` with the pad (`src/joystick/linux/SDL_sysjoystick.c`, `GetSensor`, `PrepareJoystickHwdata`). The elite uinput node has no such sibling. Paddles are the separate Microsoft check: vendor `0x045e` and all of `BTN_TRIGGER_HAPPY5` through `BTN_TRIGGER_HAPPY8` map to `PADDLE1`=`HAPPY5`, `PADDLE2`=`HAPPY7`, `PADDLE3`=`HAPPY6`, `PADDLE4`=`HAPPY8`. That is the path the rear buttons already use. It has no gyro samples.

Targets whose `get_capabilities` include both `Gamepad::Gyro` and `Gamepad::Accelerometer` in this tree:

| Target id | Transport | USB id | Paddles in the capability list | SDL 2.32.10 reads gyro from it |
| --- | --- | --- | --- | --- |
| `deck` | `vhci_hcd` virtual USB | `28de:1205` | yes (`LeftPaddle1` is L4, `RightPaddle1` is R4) | yes, HIDAPI Steam Deck driver |
| `deck-uhid` | uhid | `28de:12f0` for this composite | yes, same L4/R4 mapping | no. `SDL_IsJoystickSteamDeck` is only `28de:1205` |
| `ds5` | uhid | `054c:0ce6` | listed, but the normal report's button count drops them | gyro yes, paddles no |
| `ds5-edge` | uhid | `054c:0df2` | yes, but not as Paddle 1 and Paddle 2 | gyro yes, paddles renumbered |
| `hori-steam`, `8bitdo-u2`, `unified-gamepad` | uhid / virtual | their own ids | some | not what Armada selects |

`deck` forces the real Deck id in `on_composite_device_attached` (`src/input/target/steam_deck.rs`: vendor Valve, product `ProductId::SteamDeck` = `0x1205`). It loads `vhci_hcd` before creating the device. `deck-uhid` does not. For composite name `Retroid Pocket 6` the uhid match falls through to the default, `ProductId::Generic` = `0x12f0`. The `Steam Deck` arm of that match keeps `0x12f0` on purpose: the comment says the true PID only works with the VHCI target.

`SDL_IsJoystickSteamDeck` is `GuessControllerType` == `k_eControllerType_SteamDeck`. `controller_list.h` has that type for `28de:1205` only. `0x12f0` is not in the list, so `HIDAPI_DriverSteamDeck_IsSupportedDevice` rejects `deck-uhid`. The driver that would have parsed the report (`SDL_hidapi_steamdeck.c`) turns `sGyro*` into rad/s, `sAccel*` into m/s², and registers both sensors in `OpenJoystick`. `SetSensorsEnabled` returns 0 and leaves them running. The HIDAPI mapping `03000000de2800000512000000016800` is `paddle1:b16,paddle2:b17,paddle3:b18,paddle4:b19`. The driver reports R4 on button 16 and L4 on button 17. InputPlumber sends `RightPaddle1` to R4 and `LeftPaddle1` to L4. That is the same SDL assignment as the elite pad: Paddle 1 = `BTN_C` (spade), Paddle 2 = `BTN_Z` (grenade).

`ds5` and `ds5-edge` share `DualSenseDevice::get_capabilities`, which includes gyro, accel, and all four paddle capabilities. `SDL_hidapi_ps5.c` parses gyro and accel when `report_sensors` is set, which `SDL_GameControllerSetSensorEnabled` turns on. `OpenJoystick` sets 21 buttons for the Edge id `054c:0df2` and 17 for the normal id when a touchpad exists. The guessed HIDAPI mapping (`SDL_CreateMappingForHIDAPIController`) adds `paddle1:b20,paddle2:b19,paddle3:b18,paddle4:b17` only for the Edge. Those indices are the driver's right paddle, left paddle, right function, and left function. InputPlumber writes `LeftPaddle1` to `left_fn` and `RightPaddle1` to `right_fn`, which are the function bits, not the paddle bits. On an Edge pad those two rear keys arrive as Paddle 4 and Paddle 3. The game binds those to weapon and block, not grenade and spade. A normal `ds5` does not get the paddle fields at all.

`SDL_sensor.h` says a device at rest reads `SDL_STANDARD_GRAVITY` upward, and that the positive Y axis is that direction. The Steam Deck driver fills gyro as X, then Z, then −Y, in rad/s. Yaw around that up axis is `data[1]`. Pitch around the right axis is `data[0]`.

### (c) `vhci_hcd` is missing, so the target is `ds5-edge`

The device measured `modinfo: ERROR: Module vhci_hcd not found`. `deck` cannot be created on this image. `deck-uhid` stays `28de:12f0`, which SDL's Steam Deck driver does not open. The target that is both uhid and a sensor pad SDL 2.32.10 will open is `ds5-edge`.

InputPlumber 0.83.0 writes FastRPC samples as `Capability::Gyroscope(Source::Center)` and `Capability::Accelerometer(Source::Center)` (Armada patch `0005`). `ds5-edge`'s `get_capabilities` lists those, and the USB report carries the scaled values (`Capability::Gyroscope` in `dualsense.rs`). There is still no IMU-only target. A second pad next to `xbox-elite` would lose: `ChooseControllerIndex` opens the elite GUID and leaves the Edge closed. The set replaces elite. It is `ds5-edge keyboard mouse`.

On that pad SDL's guessed mapping is `paddle1:b20,paddle2:b19,paddle3:b18,paddle4:b17` (`SDL_CreateMappingForHIDAPIController` in `SDL_gamecontroller.c`). The driver reports the function bits at joystick buttons 17 and 18 (`SDL_CONTROLLER_BUTTON_PS5_LEFT_FUNCTION` and `RIGHT_FUNCTION` in `SDL_hidapi_ps5.c`). InputPlumber's `LeftPaddle1` (`BTN_Z`) is `left_fn` and `RightPaddle1` (`BTN_C`) is `right_fn`. The game therefore sees Paddle 4 for the left rear button and Paddle 3 for the right rear button. The binds are the roles `RightRear` and `LeftRear`, not those indexes. `RightRear` is spade and `LeftRear` is grenade, on elite (Paddle 1 and Paddle 2) and on the Edge (Paddle 3 and Paddle 4). A saved config that still says `Paddle1` or `Paddle2` is the same two roles. The physical rear button is dispatched as that role only, so a saved `Paddle3` or `Paddle4` bind does not also fire. Elite Paddle 3 and Paddle 4 are not rear roles, and a bind on those tokens still fires there. The config file is left as it is. The footer keeps A, B, LB, RB, and Paddle 1 / Paddle 2: SDL already reports the south button as A on this HIDAPI map, and the marks are this port's own shapes.

Confirm the sensor, then set the target for this boot:

```bash
cat /run/armada/gyro.env
sudo inputplumber device 0 targets set ds5-edge keyboard mouse
inputplumber device 0 targets list
```

The gamepad row has to be `ds5-edge`, with no `xbox-elite` beside it. `gyro.env` is `INPUTPLUMBER_FASTRPC=1` on this device. After the game starts:

```bash
grep -F 'Gyro sensor:' ~/.local/share/openspades/Resources/SystemMessages.log
```

`present` with `054c:0df2` means the pad reported a gyro. A rate of `unknown` is the Linux joystick backend: it registers that gyro at 0 Hz because it does not know the hardware rate (`SDL_sysjoystick.c`). The samples can still arrive. `absent` means this build will not aim from motion. To keep that target across a reboot, `sudo ./tools/rp6-rear-buttons.sh install ds5-edge`.

The running view is a console screen wrapped around the client. Mouse look was already forwarded through it. Gyro and the flick stick use `LookRadians`, and that call is forwarded the same way, then `Player::Turn` adds it to the local player's orientation. The world update does not copy a server orientation back over the local player.

While gyro or the flick stick is on, the game also writes one line a second:

```bash
grep -F 'Gyro aim:' ~/.local/share/openspades/Resources/SystemMessages.log
```

`raw` is the last gyro sample in deg/s. `applied yaw` and `applied pitch` are the radians added that frame (`0` when the mode is idle, or when `fresh` is `0`). `flick yaw` is the flick turn consumed that frame. `layout` is `cg_controlLayout`. `flick` is on or off. `flick angle` is the latched angle of the flick that started, so it stays constant while the stick is held still after the turn has already been applied. `ads` is `1` while the left trigger is past the aim gate. `fresh` is `0` when no sensor event arrived in the last 150 ms, which forces the applied aim to zero. `view 1` means the player's orientation was read. `player yaw A -> B` and `pitch A -> B` are that orientation in radians before and after the turn. If those two pairs stay equal while `applied` is not zero, the turn is still not reaching the player.

`cg_gyroMode` is `0` off, `1` always, `2` while the aim-down-sights bind is held, `3` toggle, `4` hold. Mode 2 reads that bind on the same frame the left trigger crosses the gate. `cg_holdAimDownSight` only changes whether the weapon key toggles; it does not turn the gyro off while the trigger is held. The hold and the toggle use `cg_padGyro`, which starts unbound. `cg_gyroSpace` `0` is the SDL axes (yaw is Y, pitch is X). `1` takes yaw around the accelerometer's up axis. `cg_gyroSensitivity` multiplies the sensor rate. `1` turns the view at the same rate the controller is rotating, in radians, and does not go through the mouse curve. Aiming down sights still divides by the zoom scale. A rate quieter than `cg_gyroDeadzone` (rad/s, default `0.02`) is dropped after the rest bias is removed. The bias is the average of samples under `0.05` rad/s once they have lasted `0.4` s. `cg_gyroSmooth` blends toward the new rate (`0` is off). Invert is `cg_gyroInvertYaw` and `cg_gyroInvertPitch`. Setup lists these on the controller tab. Nothing in that path runs when the open controller has no gyro sensor.

`cg_flickStick` `1` takes the right stick off the shaped look curve. Tilting it past `cg_flickThreshold` (default `0.9`) turns by the stick's angle from forward, spread over `cg_flickTime` seconds (default `0.1`) with the ease-out from Jibb Smart's flick-stick article. Rotating the stick after that adds the change in angle on that frame. Gyro still supplies pitch and the small yaw. `0` leaves the stick on the old look curve.

The controller tab's Layout row is `cg_controlLayout`. `0` is Default: it restores the CoD-style binds (spade on the right rear, grenade on the left rear) and turns gyro and flick stick off. `1` is Flick + gyro: flick stick on, gyro always, in player space. `2` is Gyro on aim: the stick look stays, flick stick off, gyro only while the left trigger is held. Pressing A on a caption applies that preset immediately and logs `Layout preset N applied`. Leaving the screen does not apply another preset. The row does not wrap, and the caption order is the id order. It does not add a keyboard or mouse string.

## Framerate log

`cg_stats` draws the current fps on the HUD. `r_debugTiming` and `r_debugTimingOutputLog` time individual GPU passes. Neither keeps an average, a 1% low, or frame-time percentiles, and neither writes a line you can copy without a keyboard. `cg_fpsLog` does. `0` is off. A positive value is the seconds between log lines.

From the extracted archive:

```bash
cd ~/OpenSpades
OPENSPADES_FPS_LOG=10 ./openspades.sh
```

The same interval from a flag, which has to be the first argument:

```bash
./openspades.sh --fps-log
./openspades.sh --fps-log 10
```

`--fps-log` with no number is 10 seconds. `OPENSPADES_FPS_LOG=0 ./openspades.sh` writes `cg_fpsLog: 0` and turns it off. The value stays in `~/.local/share/openspades/Resources/SPConfig.cfg` until that file is changed.

Join a server and play. Every interval, `SystemMessages.log` gets an `FPS stats window` line. Leaving the server, or quitting, adds an `FPS stats session` line for that connection. The main menu is not included. 1% low is the frame rate of the slowest 1% of frames (at least one frame). p50, p95, and p99 are frame times in milliseconds.

The samples are `std::chrono::steady_clock` deltas between frames. `RunFrame`'s `dt` is still `(SDL_GetTicks() - previous) / 1000`, and `SDL_GetTicks` advances in whole milliseconds. That is why an earlier log printed `p50 8.00` and `p50 9.00` at about 120 fps: 1000/120 is 8.333 ms, which a millisecond clock can only store as 8 or 9. A line `FPS stats clock: steady_clock` means this build is past that.

There is no 120 fps constant in the client. `cl_fps` defaults to `0` (`Sources/Gui/SDLRunner.cpp`). The `SDL_Delay` limiter runs only when `cl_fps` is not 0. `r_vsync` defaults to `1`. When it is not 0, startup calls `SDL_GL_SetSwapInterval` with that value. Interval 1 swaps once per vertical blank, so the cap is the display mode SDL reports, not a number in this tree. `openspades.sh` does not set `r_vsync` or `cl_fps`. The startup log line `Frame pacing:` records the requested interval, `SDL_GL_GetSwapInterval`, `cl_fps`, and the current and desktop display mode refresh rates. A refresh of `0 Hz` means SDL did not report one.

`Phase ... ms` lines time connect, shader preload, image/sound/model registration, map decode, terrain renderer setup, and the first 20 world frames (including map chunk realize and the sunlight pass). They are there to show the early 1% low. Nothing in those paths was changed to go faster.

`OPENSPADES_HIGHDPI` defaults to `1`. That sets `SDL_WINDOW_ALLOW_HIGHDPI`, which SDL 2.32.10 uses on Wayland to size the backbuffer as logical window times the compositor scale. `SDL_GetDesktopDisplayMode` stays the logical size (xdg-output), so a 150% scale reports a 1280x720 desktop on a 1920x1080 panel while the drawable can be 1920x1080. `OPENSPADES_HIGHDPI=0 ./openspades.sh` turns the flag off and the backbuffer stays at the logical size. The `Display size:` line records `r_videoWidth`/`r_videoHeight`, fullscreen, the flag, `SDL_GetWindowSize`, `SDL_GL_GetDrawableSize`, `SDL_GetDisplayDPI`, and the two Wayland hints. `Display mode N:` lines are the modes SDL listed.

The fps window and the session both start after `first-frame 1`, so the loading screen is not in the 1% low. `Join load total` is the time from client construction through that first world frame.

Paste this from `~/.local/share/openspades/Resources/SystemMessages.log`, plus the server name:

```bash
grep -E 'Frame pacing:|Display size:|Display mode |FPS stats clock:|FPS stats |Join load total|Phase ' ~/.local/share/openspades/Resources/SystemMessages.log
```

A line looks like:

```text
FPS stats session avg 60.0 fps, 1% low 45.0 fps, frametime p50 16.67 p95 22.40 p99 33.30 ms, frames 6000
```

CI checks that shape under Weston and llvmpipe. Those numbers are not a device result.

## Controller UI

The menus were built for a mouse on a desktop window. On a 7-inch 1920x1080 panel the same layout is a small cluster in the middle of the screen, and the only gamepad cue was a 2px yellow box around the focused control. That box is about four pixels tall at arm's length. Button fills barely change between idle and focused. Nothing on the screen says what A, B, or the bumpers do. The limbo team and weapon picker still draws a mouse cursor on top of the focused row, and it still prints the keyboard numbers 1, 2, and 3. The server list rows are 24px with a 16px font. The pause menu is a 180px stack. The main menu footer is a row of mouse buttons (Quit, Credits, Setup, protocol filters, a text filter) packed against the bottom edge. Setup and the startup window use the same desktop density: tab strips, sliders, and key-binding fields with no shared footer.

The console layout for this handheld:

- One focus style on every controller screen: an amber frame, a few pixels outside the control, drawn the same way for scripted widgets and for limbo rows. A selected choice (a toggled tab, a chosen team) stays the light fill. Focus and selection are different.
- Type stays on the existing GUI font for this slice. A later slice scales the font, the row height, and the pause menu for a 7-inch panel. The prompt bar is already sized for that distance: about 96px tall at 1080p, with glyphs around half of that.
- A footer on each controller screen. The marks are plain circles, capsules, and a plus drawn for this port (`Resources/Gfx/UI/PadGlyphs.png`, generated by `ci/make-pad-glyphs.py`). They are not Xbox or PlayStation artwork. The letter is the game font.
- A confirms. B goes back on every screen, including limbo. Start still leaves a menu, so existing muscle memory keeps working. The footer names B, not every alias.
- LB and RB page the server list, switch Setup tabs, switch the startup tabs, and move between limbo columns. D-pad and the left stick still move one control at a time. The triggers still move up and down, so a shoulder is not the only vertical control.
- The pointer stays hidden until the mouse actually moves. The limbo cursor is not drawn when this chrome is on. The old 2px box is not drawn under the new frame.

`cg_uiScale` (default 2) is the one scale for the GUI font, list rows, buttons, the server browser, limbo, and the pause menu. 1 is the original desktop size. 2 is for a 7-inch 1920x1080 panel: the 16px font becomes 32px and the 750px server list still fits the frame. The 1920x1080 screenshot tour keeps that scale for both passes. `OPENSPADES_UI_KEY_HINTS=1` on the before pass leaves the keyboard and mouse strings in place. The after pass does not set it, so those strings are replaced with the controller token from `packaging/CONTROLS.md` or left blank when the action has no pad bind. A gamepad counts as the active input when SDL has one open, and also while `OPENSPADES_UI_TOUR` is set. Drawing a keyboard or mouse hint in that mode logs `UI keyboard hint:`. The tour fails if that line appears on the after pass. `OPENSPADES_UI_BEFORE=1` still draws the previous focus box and skips the footer. `OPENSPADES_UI_TOUR` is `startup`, `menu`, or `world`. `OPENSPADES_UI_SHOTS` is the directory for the 1920x1080 PNGs. The Fedora aarch64 UI check runs that tour under Xvfb and llvmpipe and uploads `ui-screenshots-1920x1080`.

Still to do, in this order:

1. Scale the GUI font, list rows, buttons, and the pause menu for a 7-inch 1080p panel. 16px type and 24px rows are the next readability problem.
2. Replace the main-menu footer (Quit, Credits, Setup, protocol and text filters) with a console home: large actions, and server filters that cycle without a text field.
3. Rebuild limbo as large team and weapon choices. The 1/2/3 keyboard numbers are hidden while a gamepad is the active input. One column on a 7-inch screen, not three small strips and a mouse cursor.
4. Make the scoreboard readable at the same distance, and decide whether View is hold or toggle on a handheld.
5. Enlarge Setup and the startup tabs. Add a controller text keyboard so binding and filtering do not depend on the Plasma keyboard.
6. The in-game help lines use the controller tokens from `packaging/CONTROLS.md` while a gamepad is active (reload, spectate). The footer glyphs are not drawn on those lines.
7. Let chat be typed from the controller.
8. Remember which control was focused when a screen closes, and return there.

## Sources

- InputPlumber 0.85.0, commit `0f4b1995e9427463ac8af68ddcf316d07ca8a4dd`: `src/input/target/xpad.rs`, `src/input/event/evdev.rs`, `src/input/source/evdev/gamepad.rs`, `src/input/composite_device/targets.rs`, `src/input/composite_device/mod.rs`, `src/input/manager.rs`, `src/config/path.rs`, `src/config/capability_map.rs`, `rootfs/usr/share/inputplumber/capability_maps/rsinput_type1.yaml`, `rootfs/usr/share/inputplumber/devices/50-ayn_odin2.yaml`
- Commit `ce610fef8613aecd060762f6606d334698cf9534` (`xbox-series` drops paddle capabilities)
- Usage: <https://shadowblip.github.io/InputPlumber/usage/>
- SDL 2.32.10: `src/joystick/linux/SDL_sysjoystick.c`, `src/joystick/SDL_gamecontrollerdb.h`, `include/SDL_gamecontroller.h` at tag `release-2.32.10`

---

# Porting notes: Retroid Pocket 6 on Armada OS

This fork is an independent port of OpenSpades. v1 target: the Retroid Pocket 6 running Armada OS (arm64), controller-first, with online play on public servers. This file is the plan. It does not change the game.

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
5. Controller menu navigation (`SDL_GameController`): main menu, setup, server browser. The player name is not typed: `cg_playerName` is set in the install config (the script default today is `Deuce`, in `Resources/Scripts/Gui/MainScreen/CreateProfileScreen.as`), with controller-pickable presets.
6. Handheld default binds for in-game controls.
7. Measure frame time at 1080p on the device, then tune. Keep the before and after numbers.
8. Later, optional: a GLES backend.
9. Later, optional: a PortMaster package.
10. Low priority, last: an on-screen keyboard. Chat is out of scope for the first version, and the name is set from config as in ticket 5. Use the Steam OSK in Game Mode if it works; otherwise an in-game keyboard, and only if a text field still needs it.

## Device checks

Measured on the device on 2026-12-03, over SSH. SSH is toggled under Decky, then Armada Control, then Settings. The login is `armada`. `glxinfo` needs a display, so this session used `eglinfo`.

Verified that day:

- `/etc/os-release`: Armada `20261116.298ad1a`, `ID_LIKE=fedora`, `VERSION_ID=44`.
- `eglinfo -B`: the GBM platform and the surfaceless platform initialized. Wayland and X11 `eglInitialize` failed. That is expected over SSH, where there is no display session.
- First EGL device: freedreno, FD740. OpenGL 4.6 Core Profile and OpenGL 4.6 Compatibility Profile, Mesa 26.3.0, GLSL 4.60. OpenGL ES 3.2, GLSL ES 3.20.
- Second EGL device: llvmpipe. That is the software renderer. The game should use the freedreno device.

Mesa on this image is 26.3.0. The 20261109 release notes cited above say 26.2.6. Desktop GL 4.6 compatibility is present, which is the profile the current renderer needs.

Still unverified: the full required extension list (`GL_ARB_multitexture`, `GL_ARB_shader_objects`, `GL_ARB_shading_language_100`, `GL_ARB_texture_non_power_of_two`, `GL_ARB_vertex_buffer_object`, `GL_EXT_framebuffer_object`). `eglinfo -B` did not enumerate them. Confirm at first launch.

Also not run on that SSH session: `vulkaninfo --summary`, `cat /proc/bus/input/devices` (or `evtest`), and `curl -sI https://services.buildandshoot.com/serverlist.json`. The panel's exact pixel size and the physical control layout are still unchecked. A graphical session is needed before `$XDG_SESSION_TYPE`, `$XDG_CURRENT_DESKTOP`, and `$WAYLAND_DISPLAY` mean anything; this login had none.
