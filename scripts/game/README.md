# Game control scripts

These scripts drive the running game: load a save, go to the title screen, open or close the
pause menu. They call the HTTP API of the UEVR MCP plugin (`uevr_mcp.dll`), so the game must
run with UEVR injected and that plugin loaded (see `.claude/skills/uevr-mcp/SKILL.md`). They
work the same with the real headset and with the simulated Windows Mixed Reality headset.

Run them from the repository root:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\game\load-save.ps1 -List
powershell -ExecutionPolicy Bypass -File scripts\game\load-save.ps1 -Name 'Save 44' -Wait
powershell -ExecutionPolicy Bypass -File scripts\game\main-menu.ps1
powershell -ExecutionPolicy Bypass -File scripts\game\pause-menu.ps1
powershell -ExecutionPolicy Bypass -File scripts\game\pause-menu.ps1 -Close
```

| Script | Game function it calls | Notes |
|---|---|---|
| `load-save.ps1` | `GI_SinglePlayer_C.ManualLoad(SaveName, 0)` | The name is the save file's name without `.sav` (`QuickSave`, `AutoSave`, `Save 12`). `-List` reads the save folder on disk, newest first; it works without the game. A name without a file there is refused. Works from the title screen and in the game. |
| `main-menu.ps1` | `GI_SinglePlayer_C.OpenPersistentMapByType(0)`, then `WIDGET_SplashScreen_Title_C.TryAnyKey` | From the game: the same call as "Quit to title" in the pause menu, without the confirmation; progress since the last save is lost. On the title screen it waits for "press any key" and calls what a key press calls, so it also opens the menu right after the game starts. It returns when the main menu is open. |
| `pause-menu.ps1` | `WIDGET_MainMenu_InGame_C.TrySetMainMenuEnabled` | Opens the menu of the current pawn: the station or pseudospace HUD, or the cyberspace UI. The title screen has no pause menu. |

`-Wait` on `load-save.ps1` waits for the loading screen to come and go.

The Steam install keeps its saves in `D:\Steam\userdata\<id>\482400\remote\`. Pass `-SaveDir`
for another install. The API port is 8899; pass `-Port` when the plugin took another one.

`UevrGameApi.ps1` holds the shared helpers. It is dot-sourced by the scripts, not run.
