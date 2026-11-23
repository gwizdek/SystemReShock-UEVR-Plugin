# The grenade in the left hand does not glow

> **Status: fixed.** Found while testing the offhand explosives (branch
> `feature/offhand-explosives`, `documentation/pr/offhand-explosives-bp-plan-handler.md`). The
> regenerated handler sets the missing value, and in the game the left grenade's band and top
> light now glow like the right grenade's. Still open: the left grenade does not dim during the
> Disable effect (see "Fix"), and the grenade's parts never move (see the last section).

## What happens

A frag grenade held in the right hand shows its red lights: a glowing band around its middle and a
light on its top. The same grenade taken from the hip slot into the left hand shows neither. The
band is only a plain red, and the top stays dark.

The left grenade is `_BP_VRBody.HeldExplosiveMeshLeft`, filled by
`_BP_ExplosivesHandlerComponent.ShowHeldExplosiveMesh`. The right grenade is the pawn's
`WeaponMesh`, attached to the VR body's `RightHandGunSocket`.

## How to see it

1. Load `test-save_offhand-explosives` (Save 45: Citadel Station, frag grenade equipped).
2. Take a frag grenade from the hip slot with the left grip.
3. Look at both grenades and compare their lights.

In a simulator session, `tests\features\offhand-explosives\hold_grenades.py` does these steps and
holds both hands in front of the face (`--pose tops` turns the top lights toward the camera).

## Cause

The lights of `Grenades_Mat` take their strength from **custom primitive data index 5**. The
material's `CoreBrightness` (the band) and `ButtonBrightness` (the top light) both default to 10,
and its `EmissiveStrength` defaults to 0. Without a value at index 5 the lights are dark.

The game writes `1 - Disable` (the player's Disable attribute) to index 5 of every mesh that shows
the player's gear or an explosive:

| Where | What it sets |
|---|---|
| `PAWN_Hacker_Simple.SetEmissiveStrength` | `WeaponMesh`, the static meshes attached to it, the arms and the body |
| `PAWN_Hacker_Implant.SetEmissiveStrength` | `BioScannerMesh`, `MediaReaderMesh` |
| `ExplosiveProjectile_Base.EVENT_OnDisableAttribChanged` | every mesh of a thrown grenade or mine |

So the lights are on whenever a grenade is shown, armed or not, and only dim during the Disable
effect. Nothing in the game changes `CoreBrightness` or `ButtonBrightness`.

The VR body's `HeldExplosiveMeshLeft` gets nothing from the game, so its index 5 stays 0. Read
from the running game with both grenades held: `CustomPrimitiveDataInternal` of the right mesh was
`[0,0,0,0,0,1,0,1,0,0,0.5]`, the left mesh's was empty. With only index 5 set to 1 on the left
mesh, its band and its top light both glowed like the right grenade's.

Indices 6 to 11 hold gun state that the gun Blueprints write to the shared `WeaponMesh` (ammo,
fire mode, low ammo, Sparq beam mode, Magnum laser), so they are left over from the last gun. No
grenade asset writes them, and `WEAPON_GrenadeLauncher` copies only index 5 to the grenade mesh it
shows.

## Fix

`ShowHeldExplosiveMesh` calls `HeldExplosiveMesh.SetCustomPrimitiveDataFloat(5, 1.0)` before it
shows the mesh (`ExplosivesHandlerHeld.cpp`, `SetEmissiveStrength`).

It uses 1.0 instead of the pawn's value, because the editor project has no `CoreGame` module:
`CoreGameFunctionLibrary::GetCustomPrimitiveDataFloat`, which the game uses to read the value, does
not exist there. So the left grenade does not dim during the Disable effect. If that matters, the
plugin can copy index 5 from `WeaponMesh` to `HeldExplosiveMeshLeft`.

## Related finding: the grenade's parts never move

The grenade mesh has no `Prop1` to `Prop8` bones; its moving parts are `CoreTop`, `Button` and
`Fin1` to `Fin12`. `ANIMBP_FragGrenade` copies bones by name from its source mesh, so the
recorded `Prop1` to `Prop8` motion of `CHA_Hand_GrenadeArm_Left` reaches neither grenade. The
right-hand grenade's parts stay at rest too, so this is not new with the offhand work. Showing the
grenade opening would need the anim BP to move the grenade's own bones.
