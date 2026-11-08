# WmrSimHost

A development tool that drives a simulated Windows Mixed Reality headset, so that the game can
be played and tested with UEVR without wearing the headset. It is used by the
`player-character-control` skill (`.claude/skills/player-character-control/SKILL.md`), which
describes the whole setup.

It uses the Microsoft Perception Simulation standalone package (Preview), installed in
`C:\Program Files\Microsoft Perception Simulation`. The build references its .NET assemblies and
copies `PerceptionSimulationManager.dll` next to the EXE.

## Build

```powershell
dotnet build tools\WmrSimHost\WmrSimHost.csproj -c Release
```

The EXE lands in `tools\WmrSimHost\bin\Release\net48\WmrSimHost.exe` (.NET Framework 4.8, x64).

## Run

```powershell
WmrSimHost.exe run [seconds]     # install the headset and serve commands; 0 = until shutdown
WmrSimHost.exe send '<json>'     # send one command to the running host, print the reply
```

`run` installs one simulated headset, reports a user wearing it, turns both controllers on and
listens on `\\.\pipe\WmrSimHost`. It runs every SDK call on its main thread and stops on
`shutdown`, Ctrl+C or the time limit. A second `run` refuses to start.

The headset belongs to the host process. It disappears when the host exits, and another
process that installs a headset replaces it. So nothing else may call `InstallSimulatedHeadset`.

## Commands

One JSON object per `send`. The reply is `{"ok":true,"result":...}` or
`{"ok":false,"error":"..."}`. Angles are degrees. `hand` is `"left"` or `"right"`. Commands with
`"ms"` undo themselves after that many milliseconds.

| Command | Example | Notes |
|---|---|---|
| `status` | `{"cmd":"status"}` | Headset, device flags, body, head and both controllers. |
| `stick` | `{"cmd":"stick","hand":"left","x":0,"y":1,"ms":2000}` | Thumbstick, -1 to 1. Without `ms` it stays. |
| `touchpad` | `{"cmd":"touchpad","hand":"right","x":0,"y":0.8,"press":true,"ms":300}` | Touches the trackpad at x, y (-1 to 1); with `press` it also clicks there. After `ms` the finger lifts and the position goes back to the center. |
| `button` | `{"cmd":"button","hand":"right","button":"grip","down":true,"ms":300}` | Buttons: `trigger`, `grip`, `menu`, `home`, `stick_click`, `touchpad_press`, `touchpad_touch`. |
| `analog` | `{"cmd":"analog","hand":"right","button":"trigger","value":0.6}` | Analog value of `trigger` or `grip`, 0 to 1. |
| `tracking` | `{"cmd":"tracking","hand":"right","state":"lost"}` | `tracked`, `lost` or `off`. |
| `pose` | `{"cmd":"pose","hand":"right","position":[0.24,1.39,-0.49],"rotation":[15,6,0]}` | Controller position in meters relative to the simulated body, rotation as yaw, pitch, roll. Both optional. |
| `head` | `{"cmd":"head","rotation":[30,-10,0]}` | Head rotation relative to the body. A positive yaw raises the game's yaw by the same amount. |
| `turn` | `{"cmd":"turn","degrees":90}` | Turns the body. A positive angle raises the game's yaw by the same amount. |
| `move` | `{"cmd":"move","offset":[0,0,-0.5]}` | Moves the body in meters, relative to its facing. |
| `release` | `{"cmd":"release","hand":"right"}` | Stick and trackpad to center, buttons and analog values up. Without `hand`: both. |
| `device` | `{"cmd":"device","user_present":true,"head_tracker":"default"}` | `head_tracker`: `default`, `orientation` or `position`. |
| `shutdown` | `{"cmd":"shutdown"}` | Stops the host and removes the headset. |
