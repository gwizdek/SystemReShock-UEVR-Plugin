# The grenade in the left hand does not glow

> **Status: open.** Found while testing the offhand explosives (branch
> `feature/offhand-explosives`, `documentation/pr/offhand-explosives-bp-plan-handler.md`). The cause
> is not known yet.

## What happens

A frag grenade held in the right hand shows two red lights: a glowing band around its middle and a
light on its top. The same grenade taken from the hip slot into the left hand shows neither. The
band is at most a dim red, and the top stays dark. Neither grenade is armed.

The left grenade is `_BP_VRBody.HeldExplosiveMeshLeft`, filled by
`_BP_ExplosivesHandlerComponent.ShowHeldExplosiveMesh`. The right grenade is the pawn's
`WeaponMesh`, attached to the VR body's `RightHandGunSocket`.

## How to see it

1. Load a save in Citadel Station with frag grenades on the hotbar.
2. Equip a frag grenade in the right hand through the game.
3. Take a frag grenade from the hip slot with the left grip.
4. Look at both: only the right one glows.

## What is the same on both grenades

These were read from the running game while both hands held a frag grenade:

| What | Both grenades |
|---|---|
| Mesh | `Grenades_Frag_Rig`, one LOD, one material slot (`Grenades_Frag_Mat`) |
| Material | `Grenades_Mat`, the base material. Neither mesh has a material instance or an override. |
| Anim BP | `ANIMBP_FragGrenade`, the mod's version, with a source mesh set and `bCanUseSourceMesh` true |
| Bone transforms | Equal for all 18 bones (`PropRoot`, `CoreTop`, `CoreBottom`, `Top`, `Bottom`, `Button`, `Fin1` to `Fin12`) |
| Animation curve | The grenade skeleton's only curve, `GrenadePop`, is 0 on both |
| Custom primitive data, custom depth | Empty and off on both |

No light component is attached near either hand. The only point lights in the level belong to the
elevators.

Turning the left grenade to the other rotation candidate (X 90, Y 0, Z 0 instead of X 90, Y 0,
Z 180) shows its band as a dim red but does not light it. So the glow is off, not just facing
away from the camera.

## What drives the glow

`Grenades_Mat` has three scalar parameters for its lights: `CoreBrightness` (the band),
`ButtonBrightness` (the top light) and `EmissiveStrength`. No Blueprint in the game's cooked
assets (`dumps\assets`) sets them by name. So either native game code sets them, or the values
come in a way the checks above did not see.

In UE 4.27, `SetScalarParameterValueOnMaterials` and material curves from animation both create a
`MaterialInstanceDynamic` on the mesh (`UMeshComponent::SetScalarParameterValueOnMaterials`). The
right grenade has none, which does not fit either way.

## Next steps

1. With both grenades in view, set `CoreBrightness` and `ButtonBrightness` on
   `HeldExplosiveMeshLeft` through the MCP tools (`SetScalarParameterValueOnMaterials`) and take a
   screenshot. If the left grenade then glows like the right one, `ShowHeldExplosiveMesh` can set
   the same values. A value of 10 was tried, but the screenshot missed the hands.
2. If it does not glow, compare how the two components are rendered (for example their render
   passes and lighting channels), and look for native code in the game that touches the weapon
   mesh's materials.

Restart the game after such a test: the material instance it creates stays on the left mesh.

## Related finding: the grenade's parts never move

The grenade mesh has no `Prop1` to `Prop8` bones; its moving parts are `CoreTop`, `Button` and
`Fin1` to `Fin12`. `ANIMBP_FragGrenade` copies bones by name from its source mesh, so the
recorded `Prop1` to `Prop8` motion of `CHA_Hand_GrenadeArm_Left` reaches neither grenade. The
right-hand grenade's parts stay at rest too, so this is not new with the offhand work. Showing the
grenade opening would need the anim BP to move the grenade's own bones.
