# Automatic tests

Tests that drive the running game in VR through the simulated Windows Mixed Reality headset and
check the result through the UEVR MCP plugin.

- `features\` holds one folder per feature with its test scripts.
- `test-scripts\` holds the reusable modules the tests are built from.

How to write, speed up and run a test: `.claude\rules\automatic-tests.md`.

```powershell
python tests\features\mfd-virtual-mouse\test_mfd_virtual_mouse.py
python tests\features\mfd-virtual-mouse\test_mfd_virtual_mouse.py --config windowed-1920x1080
```
