# Controller defaults

Menu navigation is fixed so a bad bind cannot trap you in Setup: D-pad or left stick moves, the triggers also move up and down, LB/RB page a list or switch tabs, A confirms, and B goes back (Start still backs out of a menu too). In-game buttons are config values. Change them in Setup, Controller, or in `SPConfig.cfg` while the game is closed. On a row, press A, then the control you want. Start cancels that prompt. Press-to-bind stores one control. A comma-separated list such as `RightStick,Paddle1` is kept until you rebind that row; edit the config file to put a control on more than one action.

Sticks are analog. L3 and R3 in the table are stick clicks. `cg_gamepadSensitivity` (default 1.2), `cg_gamepadDeadzone` (default 0.18), `cg_gamepadAimExponent` (default 1.7), and `cg_gamepadSwapSticks` (default 0) tune look. Aim-down-sights defaults to hold (`cg_holdAimDownSight` 1), which matches a trigger.

| Control | Action | Config |
| --- | --- | --- |
| Left stick | Move | (analog) |
| Right stick | Aim | (analog) |
| RT | Fire | `cg_padAttack` `RightTrigger` |
| LT | Aim down sights | `cg_padAltAttack` `LeftTrigger` |
| A | Jump | `cg_padJump` `A` |
| B | Crouch (hold) | `cg_padCrouch` `B` |
| L3 | Sprint (hold) | `cg_padSprint` `LeftStick` |
| R3 | Equip spade | `cg_padToolSpade` `RightStick,Paddle1` |
| Y | Next tool | `cg_padToolNext` `Y` |
| X | Reload | `cg_padReload` `X` |
| LB | Previous block color | `cg_padPalettePrev` `LeftShoulder` |
| RB | Next block color | `cg_padPaletteNext` `RightShoulder` |
| D-pad left / right | Block color left / right | `cg_padPaletteLeft` `DPadLeft`, `cg_padPaletteRight` `DPadRight` |
| D-pad up | Team / weapon (limbo) | `cg_padLimbo` `DPadUp` |
| D-pad down and Back/Select | Scoreboard (hold) | `cg_padScoreboard` `Back,DPadDown` |
| Start | Menu | `cg_padMenu` `Start` |
| Paddle 1 | Equip spade, same as R3 | included in `cg_padToolSpade` |
| Paddle 2 | Equip grenade | `cg_padToolGrenade` `Paddle2` |
| Paddle 3 | Equip block | `cg_padToolBlock` `Paddle3` |
| Paddle 4 | Equip weapon | `cg_padToolWeapon` `Paddle4` |

Paddle tokens are `Paddle1` through `Paddle4` (SDL `SDL_CONTROLLER_BUTTON_PADDLE1`–`4`), plus `Misc1` and `Touchpad` when that SDL has them. If InputPlumber does not map the rear buttons into the GameController profile, they show up as `JoyN` (a raw joystick button that is not in the mapping). The game does not require the paddles. Bind `JoyN` to an action the same way as any other token once you know N.

## Seeing what the paddles send

Pause, then Controller Test. Or Setup, Controller, Controller Test. The screen and `SystemMessages.log` (under the OpenSpades user directory) log the controller name and each press as `button <token> (sdl <n>, joy <n>)`. An unmapped rear button is `raw joy button <n>`.

## FPS

Pause, Show FPS. Or press F10 (`cg_keyToggleStats`). Or bind Show FPS on the Controller page (`cg_padToggleStats`, unbound by default). The line is `fps` and the last frame in milliseconds. The same toggle is Game Options, Show Statistics (`cg_stats`).

## Limbo

D-pad up opens team and weapon select. On that screen the D-pad moves, LB/RB change column, and A confirms. B or Start leaves it.
