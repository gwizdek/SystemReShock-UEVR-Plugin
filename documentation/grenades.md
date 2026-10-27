# Grenades

This document describes how the game throws grenades and proximity mines. It is the base for the
VR physical throw: a grenade thrown by either hand, with the hand's speed and direction, that flies,
bounces and collides as a physics object.

The facts come from the SDK headers in `SystemShockVR\SDK\` and from the bytecode of the vanilla
Blueprints, read with the bytecode exporter. The mod's Core pak overrides only the grenade anim
Blueprints (`ANIMBP_FragGrenade`, `ANIMBP_ProximityMine`), their skeletons and
`WEAPON_GrenadeLauncher`. All other classes below are vanilla.

> `dumps\assets\` also holds the mod's own assets. Its `ANIMBP_FragGrenade` is the mod's version, not
> the game's. Take vanilla anim Blueprints from the game pak.

## Summary

- **The thrown grenade is already a physics object.** It is a new actor of class
  `AGrenadeProjectile_Base_C`, spawned at the moment of the throw. Its capsule simulates physics,
  uses CCD and has a metal physical material. Gravity, bounces and collisions are done by PhysX.
- **Only the launch works like a ranged weapon.** The direction comes from the player camera, the
  speed is a fixed number (800 or 1200), and the spawn point is the `PropRoot` socket of the
  first-person arms mesh.
- **The throw is one Blueprint function:** `ThrowExplosive(Speed)` on the handheld item. It takes the
  grenade out of the inventory, spawns the projectile, sets its damage and calls
  `LaunchExplosiveFromCamera`, which adds the launch velocity.
- **Animation notifies decide when the throw happens**, not the button. Releasing fire starts a throw
  montage; a notify in that montage calls `ThrowExplosive`.
- For VR, the fuse, the beeps, the inventory, the damage and the projectile physics can stay as they
  are. Only the moment of release, the spawn transform and the launch velocity must change.

## Classes

| Class | Kind | Role |
|---|---|---|
| `UITEM_HandheldExplosive_Base_C` | handheld item (`UITEM_HandheldConsumable_Base_C` → `UITEM_WeaponBase_C`) | The equipped "grenade weapon". Arms, runs the fuse in the hand, throws. |
| `UWEAPON_GrenadeManager_C` | child of the above | Adds the fuse beep in the hand and passes the fuse state to the projectile. |
| `UWEAPON_FragGrenadeManager_C`, `..._EMP...`, `..._Gas...` | children of `WEAPON_GrenadeManager` | Data only: montages, meshes, `ConsumableItemClass`, `WeaponDataTable`. |
| `UWEAPON_ProximityMineManager_C` | child of `ITEM_HandheldExplosive_Base` | Overrides `LaunchExplosiveFromCamera`: spins the mine and calls `InitializeProximityMine`. |
| `UITEM_ExplosiveBase_C` | consumable inventory item (`UITEM_ConsumableBase_C`) | One grenade in the bag. Holds `ProjectileClass`, `TossSpeed`, `ThrowSpeed`, spawn helpers. |
| `UITEM_FragGrenade_C` etc. | children | Data only. `ProjectileClass` = `FragGrenadeProjectile_C`, `HandheldClass` = `WEAPON_FragGrenadeManager_C`. |
| `AExplosiveProjectile_Base_C` | actor | Damage settings, blast, effects, trail, save support. |
| `AGrenadeProjectile_Base_C` | child | Capsule physics body, detonation timer, fuse beep, contact damage, shield bounce. |
| `AFragGrenadeProjectile_C`, `AGasGrenadeProjectile_C`, `AEMPGrenadeProjectile_C` | children | Blast effects and damage behaviour. |
| `AProximityMineProjectile_C` | child of `AExplosiveProjectile_Base_C` | Mine. Stops simulating physics when it lands and arms. |
| `APICKUP_Explosive_Base_C` | pickup actor | A grenade lying in the world. Explodes when damaged. Not the thrown actor. |
| `UCOMP_PhysicsImpactHandler_C` | component | Impact sounds and optional throw damage for physics objects. |

## The throw from the equipped grenade

### Input to montages

1. Fire pressed: `COMP_HackerInventory.HandlePrimaryAttack(true)` calls
   `CurrentEquippedWeapon.Activate(HackerPawn)`. It does nothing while the weapon is obstructed
   (`IsWeaponObstructed`), the MFD is open, or the player is channelling an interactable.
2. `ITEM_HandheldExplosive_Base.Activate` queues `ArmExplosiveMontage`
   (`CH_Hacker_Grenade_ArmToReadyHigh`) on `COMP_ActionManager` when at least one grenade is left and
   no arm or throw is running.
3. That montage has an `AnimNotify_ActorMessage` with the message `armexplosive`. The handheld's
   `ReceiveAnimationMessage` then calls `TryArmExplosive`.
4. Fire released: `HandlePrimaryAttack(false)` calls `Deactivate`. When the grenade is armed and was
   held longer than `ThrowChargeDuration` (0.1 s), it queues `ThrowHighMontage`. Otherwise it queues
   `TossInterruptMontage` (`CH_Hacker_Grenade_ShortToss_Montage`).
5. The throw montages send a message from a notify:

   | Montage | Message | Call |
   |---|---|---|
   | `CH_Hacker_Grenade_ThrowHigh_Montage` | `throwexplosive` | `ThrowExplosive(ThrowSpeed)` = 1200 |
   | `CH_Hacker_Grenade_ShortToss_Montage` | `tossexplosive` | `ThrowExplosive(TossSpeed)` = 800 |

   Both calls happen only when an armed item exists (`GetArmedExplosiveItem` is valid).

So the projectile spawns at the notify time inside the throw montage, some time after the button is
released.

### Arming and the fuse in the hand

`TryArmExplosive`:

- picks the grenade with `GetBestSlottedItemToConsume` and stores it with `SetActiveConsumableItem`
  (this is the "armed item");
- sets `ArmTimestamp` to the play time (`GetPlayTimeInSeconds`);
- calls `TryStartFuseTimer` and sets the ready idle pose (`SetOverrideIdleSequence(ReadyOverrideIdle)`).

`TryStartFuseTimer` (base) starts `FuseTimerHandle` for `DetonationTimer - elapsed` seconds, at least
0.01 s. `DetonationTimer` is read from the projectile class default (3.0 s for grenades). It does this
only when the combat difficulty (`GetDifficultyByType(0)`) is not 0. On difficulty 0 the fuse does
not run in the hand.

When the fuse timer ends, `EVENT_OnFuseTimeExpired` calls `Deactivate`. **The grenade does not
explode in the hand. It is thrown automatically.** When the owner is dead, `Deactivate` calls
`ThrowExplosive(0)` instead, which drops the grenade.

`WEAPON_GrenadeManager` adds the beep: `TryStartFuseTimer` sets `LastFuseBeepTimestamp` and starts
`FuseBeepTimerHandle`. Each tick plays `FuseBeepSoundCue` on the weapon mesh. The beep interval goes
from `MaxFuseBeepDuration` (0.4 s) down to `MinFuseBeepDuration` (0.1 s) as the fuse runs down.

`TryDisarmExplosive` clears the fuse timer and the armed item when the weapon becomes unusable
(`OnBecomeUnactivatable`).

### `ThrowExplosive(Speed)`

`ITEM_HandheldExplosive_Base.ThrowExplosive`, in order:

1. Clears `FuseTimerHandle`. (`WEAPON_GrenadeManager` first clears `FuseBeepTimerHandle`.)
2. Clears the override idle pose, hides the display mesh (`GetDisplayMeshComponent().SetVisibility(false)`)
   and calls `BeginWaitingToHolster`.
3. If this is the last grenade and the weapon is equipped, it calls `CycleEquippedWeapon` first.
4. `SetActiveConsumableItem(null)`, then `GetBag().RemoveItemCount(item, 1)` gives `RemovedExplosiveItem`.
5. `RemovedExplosiveItem.GetIdealSpawnTransform(HackerPawn)` → spawn transform (see below).
6. `RemovedExplosiveItem.SpawnExplosive(transform, HackerPawn)` → the projectile actor.
7. Reads the current weapon mode row and calls
   `SpawnedExplosive.InitializeDamageSettings(DamageType, DamageValue, ArmorPenetration, prop 2, prop 7)`.
   The last two values are the blast radius and blast impulse, read with
   `GetWeaponPropertyValueByType` from the weapon's data table (`DT_FragGrenade` for frags).
8. `LaunchExplosiveFromCamera(HackerPawn.PlayerCamera, SpawnedExplosive, RemovedExplosiveItem, Speed)`.
9. `ArmTimestamp = -1`.
10. If an action is running (the throw montage), binds its `OnActionEnded` to `EVENT_OnThrowFinished`.
    That event shows the display mesh again and draws the next grenade (`GetDrawMontage`), or holsters
    when none is left. **When no action is running, nothing is bound, and the next grenade is not drawn.**

`ThrowExplosive` is public and `BlueprintCallable`, so the plugin can call it.

### Spawn transform: `ITEM_ExplosiveBase.GetIdealSpawnTransform`

- Takes the socket `PropRoot` of `CharacterOwner.Mesh` (the first-person arms), rotated by pitch -90.
- Traces a line from the head (`GetHeadTransform`) to that point, ignoring the pawn. When something is
  in the way, it moves the point back to the hit location plus 2 units towards the head.

### Spawn: `ITEM_ExplosiveBase.SpawnExplosive`

Spawns `ProjectileClass` with `CoreGameFunctionLibrary::SpawnActorInLevel` into the primary streaming
level of `GI_SinglePlayer` (so the save system owns it), with the pawn as instigator. When there is no
streaming level it uses `BeginDeferredActorSpawnFromClass` and sets `Instigator` by name.

### Launch: `LaunchExplosiveFromCamera`

Base version (`ITEM_HandheldExplosive_Base`):

```
target    = camera.location + camera.forward * 2000
yaw       = yaw of (target - projectile.location)
pitch     = pitch of camera.forward
direction = forward vector of Rotator(pitch, yaw, 0)
GetExplosivePhysicsComponent().AddImpulse(direction * Speed, None, bVelChange = true)
```

`bVelChange = true` means the impulse is a velocity change, so the mass does not matter. The
grenade does not get the player's own velocity and gets no spin.

`WEAPON_GrenadeManager` override, before calling the base version:

- `ContactDamage = RemovedExplosiveItem.GetContactDamageFromSpeed(Speed)`, which is
  `round(MapRangeClamped(Speed, 0..2000 → 0..10))`. 800 gives 4, 1200 gives 6, 0 gives 0.
- `projectile.InitializeGrenade(ArmTimestamp, LastFuseBeepTimestamp, ContactDetonation = false, ContactDamage)`.

`WEAPON_ProximityMineManager` override: calls `InitializeProximityMine`, then the base version, then
sets the angular velocity to (0, 0, 1080) degrees per second.

## The projectile

### Components and physics (`GrenadeProjectile_Base`)

| Component | Settings |
|---|---|
| `DefaultSceneRoot` | scene component, root |
| `Capsule` (child of root) | radius 5, half height 7. Profile `PickupPhysicsActor`, object type `PickupPhysicsBody` (`ECC_GameTraceChannel2`), `QueryAndPhysics`, `bUseCCD = true`, angular damping 0.1, physical material `Metal_Grenade`. Overrides: Pawn ignore, Camera ignore, TileGeometry ignore, RangedWeapons block. |
| `GrenadeMesh` (child of capsule) | static mesh `Frag_Open`, no collision |

`GetExplosivePhysicsComponent` returns `Capsule`. With `PickupPhysicsActor` the capsule blocks
WorldStatic, WorldDynamic, Visibility, PhysicsBody, Vehicle, Destructible, Scanner, PickupPhysicsBody
and RangedWeapons. It ignores Pawn, so it passes through character capsules, including the player's.

`AExplosiveProjectile_Base` also has `COMP_PhysicsImpactHandler` (bounce sound
`Physics_Grenade_Bounce_Cue`), `AttribManager` (the grenade has health and explodes when damaged) and
`COMP_Descriptor`.

### Start-up

- `ReceiveBeginPlay` (base): `InitializeAttributes`, `StreamExplosiveAssets`, gives the capsule to the
  impact handler, spawns the trail effect.
- `ReceiveBeginPlay` (grenade): `TryStartDetonationTimer`, `TryBindCollisionEvent`, starts the beep
  when armed.
- `InitializeGrenade(InArmTimestamp, InLastBeepTimestamp, InContactDetonation, InContactDamage)`:
  - stores `ContactDetonation` and `ContactDamage`;
  - time until detonation = `max(InArmTimestamp + DetonationTimer - now, GetMinimumFuseTime())`.
    The minimum is 0.4 s on difficulty 0 and 0.01 s otherwise. `ArmTimestamp` is moved so that this
    time is kept. A grenade that was not armed (`InArmTimestamp <= 0`) gets the full `DetonationTimer`;
  - calls `InitializeExplosive`, `TryStartDetonationTimer`, `TryBindCollisionEvent` and starts the beep.
- `InitializeExplosive` (base): **`GetExplosivePhysicsComponent().SetSimulatePhysics(true)`**, plays the
  launch effects. For a non-player instigator it ignores PhysicsBody for 0.1 s and then blocks
  PhysicsBody and Pawn (`EVENT_UpdateEnemyExplosiveCollisionResponse`). Player grenades keep ignoring Pawn.

### During the flight

- `TryBindCollisionEvent`: when `ContactDetonation` or `ContactDamage > 0`, binds the capsule's
  `OnComponentHit` to `EVENT_OnComponentHit`, turns on hit notify, and turns on tick when there is
  contact damage.
- `EVENT_OnComponentHit`: ignores the instigator. On the first hit it applies `ContactDamage` as kinetic
  damage to the hit actor's `AttribManager` (armour penetration 30, or 50 when the damage is above 20),
  then sets `ContactDamage = 0` and stops the tick. With `ContactDetonation` it detonates.
- `ReceiveTick` → `TryDamageShields`: traces along the velocity and calls
  `FUNCLIB_Combat.DamageCharacterShieldsAlongRay`. When it hits a shield, the grenade bounces off with
  `velocity reflected × PhysMat.Restitution` (`SetPhysicsLinearVelocity`).
- `COMP_PhysicsImpactHandler.EVENT_OnComponentHit` plays the bounce sound when the impact speed is
  above 100. Its volume grows up to a speed of 1000.

### Detonation

`EVENT_OnDetonationTimerExpired` → `DetonateExplosive`: stops the beep, `MarkHasBeenDetonated`,
`ApplyExplosionDamage` (`FUNCLIB_Combat.ApplyRadialDamageAndImpulse` with `BlastRadius`,
`BlastImpulse`, `DamageValue`, `MinRadialDamagePercentage`), `ApplyCameraShake`,
`PlayExplosionEffects`. Damage to the grenade's own health also detonates it.

`ShouldSaveActor` saves the transform, the component transforms and the physics state until the
grenade has detonated.

## Default values

| Owner | Property | Value |
|---|---|---|
| `ITEM_ExplosiveBase` | `TossSpeed` / `ThrowSpeed` / `MaxThrowDistance` | 800 / 1200 / 3000 |
| `ITEM_HandheldExplosive_Base` | `ThrowChargeDuration` | 0.1 s |
| `ITEM_HandheldExplosive_Base` | messages | `armexplosive`, `tossexplosive`, `throwexplosive` |
| `GrenadeProjectile_Base` | `DetonationTimer` | 3.0 s |
| `GrenadeProjectile_Base` | `MinFuseBeepDuration` / `MaxFuseBeepDuration` | 0.1 / 0.4 s |
| `ExplosiveProjectile_Base` | `MaxCameraShakeMagnitude` | 0.5 |
| `COMP_PhysicsImpactHandler` | `ImpactSpeedThreshold` / `MaxSoundImpactSpeed` | 100 / 1000 |
| `WEAPON_FragGrenadeManager` | montages | arm `CH_Hacker_Grenade_ArmToReadyHigh`, throw `CH_Hacker_Grenade_ThrowHigh_Montage`, toss `CH_Hacker_Grenade_ShortToss_Montage`, ready idle `CH_Hacker_Grenade_ReadyHigh_Idle` |

## The throw from the inventory

An explosive can also be used from the inventory without equipping it.
`ITEM_ExplosiveBase.Activate` aims at the mouse cursor (when the cursor is shown) or along the camera,
traces up to `MaxThrowDistance` and computes a speed between `TossSpeed × 0.8` and `ThrowSpeed` with
`SuggestProjectileVelocity_CustomArc`. It then plays `TossMontage`
(`CH_Hacker_Grenade_TossFromIdle_Montage`), whose notify `consume` calls `UseConsumable`.

`UseConsumable` spawns the projectile at `GetIdealSpawnTransform`, sets the damage from the first weapon
mode, and calls `InitializeGrenade(now - 1, now, false, contact damage)`, so the grenade is treated as
armed one second ago. It aims with `BlueprintSuggestProjectileVelocity` at the stored target. The target
is limited to 40 degrees from the view direction. A proximity mine gets `ThrowSpeed` along the camera
and the same spin as above.

## How the VR mod handles grenades now

- The mod's `ANIMBP_FragGrenade` implements `_BI_VRWeapon`. Its `GetDefaultParams` returns socket
  `RightHandGunSocket`, offset (-2, -1, -2.8), `OutHand = Right`, `OutUseHackerPawnWeaponAnims = true`,
  `OutIsHandheldConsumable = false`, `OutIsHandheldExplosive = true`, item category 3. The hand is fixed
  to the right hand.
- `_BP_HandInteractionComponent.HandleEventWeaponDrawn` stores these values on the hand.
  `IsHandheldExplosive` is not stored.
- `plugin.cpp` mutes the right trigger only when `IsHoldingHandheldConsumable` is true. That is false
  for grenades, so the trigger runs the vanilla arm and throw. The throw goes along `PlayerCamera`, the
  headset view.
- World objects tagged `VRGrabbable` get a VR Template `GrabComponent` from `_BP_GrabEnablingComponent`.
  On release, `GrabComponent.TryRelease` only turns physics back on. The hand's velocity is not passed
  on, so a released object drops.

## What this means for the physical throw

The parts that already work and can be kept:

- arming, the fuse in the hand, the auto throw when the fuse runs out, the beeps;
- removing the grenade from the inventory and drawing the next one;
- damage settings from the data table, contact damage, detonation;
- the projectile actor with its physics body, CCD, bounces, sounds, shield bounce and saving.

The parts that must change:

| Vanilla | VR physical throw |
|---|---|
| Release time = notify inside the throw montage | Release time = the frame the player opens the hand |
| Spawn at `PropRoot` of the arms mesh | Spawn at the grenade in the hand, with a head-to-hand trace against walls |
| Velocity = camera direction × 800 or 1200 | Velocity = tracked hand velocity (scaled, smoothed), plus angular velocity |
| Contact damage from 800 / 1200 | Contact damage from the real release speed (`GetContactDamageFromSpeed`) |
| Grenade always in the right hand | Grenade in either hand |

Ideas for the release, to check in the next step:

- **Call `ThrowExplosive(0)` at release.** This is the path the game uses when the owner dies. With
  speed 0, `LaunchExplosiveFromCamera` adds no velocity and contact damage is 0. Right after the call,
  the plugin moves the new projectile to the hand, sets its linear and angular velocity, and sets
  `ContactDamage` plus `TryBindCollisionEvent`. Two things to handle: no throw montage is running, so
  `EVENT_OnThrowFinished` is not bound and must be called by the plugin; and the projectile must be
  found (it is the newest `AGrenadeProjectile_Base_C` with the pawn as instigator).
- **Arm with `TryArmExplosive`** when the grip or trigger is pressed, with or without the arm montage.
- **Hooks**: UEVR's UFunction hook only fires for calls through ProcessEvent. `LaunchExplosiveFromCamera`
  and `ThrowExplosive` are called from Blueprint to Blueprint, so a hook on them does not fire.
  The plugin must call the functions itself, or use bytecode patches (the plugin already patches
  `ShouldFocusOnInteract`).
- **Either hand**: the game equips one handheld with one armed item at a time, so one grenade in one
  hand at a time is natural. The hand choice lives in the mod's anim Blueprint and VR body, which the
  mod owns and can change. Two armed grenades at once would need more than the game's handheld logic.

## Open questions to check in the game

- Does `ReceiveAnimationMessage` go through ProcessEvent, so that it can be hooked?
- Where is the `PropRoot` socket in VR, that is, where does a vanilla throw spawn today?
- Do the VR body and `HandheldConsumableCollision` block the capsule at spawn?
- What does the grenade hit on an enemy? The capsule ignores Pawn, so contact damage must come from
  the enemy's mesh or another channel.
- Is hand velocity from UEVR's controller poses smooth enough, or does it need a short history
  (about 50–100 ms) and a speed scale?
