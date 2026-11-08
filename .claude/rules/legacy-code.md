# Legacy Plugin Code

> These rules apply to `SystemShockVR\old_dllmain.cpp`.

`SystemShockVR\old_dllmain.cpp` is the plugin before the current `plugin.cpp`. It is kept for
reference only: it shows what was tried earlier, for example the first pseudospace handling
(see `documentation\pseudospace.md`). It is not in the project file and is not compiled.

- **Do not modify it.** Do not fix, format, update or extend it, also not when a change
  elsewhere would make it stale or when it no longer compiles. Its value is that it shows the
  old code as it was.
- **Do not add it to the build** and do not include it from another file.
- **Do not copy code from it without checking.** It was written for an older game version and
  an older plugin design. Some of it does things the plugin must no longer do, for example
  sending Windows input with `SendInput`. Read it to understand an idea, then write the code new
  against the current plugin and the current game.
- **Ignore it when you search for usages.** A match in `old_dllmain.cpp` is not a user of
  anything in the plugin, so it does not keep a define, a function or a member alive.
- Deleting the file is a decision for the user. Do not delete it without being asked.
