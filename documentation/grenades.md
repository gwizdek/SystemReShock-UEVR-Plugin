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
from `MaxFuseBeepDuration` (0.4 s) down to `MinFuseBeepDuration` (0.1 s) as the fuse runs down:
each beep sets the next one after `Lerp(Max, Min, elapsed / DetonationTimer)`, where `elapsed` is
the time since `ArmTimestamp`. The `Lerp` is not clamped, so the interval reaches 0 at about
`1.33 × DetonationTimer` and the beep stops.

`TryDisarmExplosive` disarms. The game calls it when the weapon becomes unusable
(`OnBecomeUnactivatable`). The grenade manager's version clears `FuseBeepTimerHandle`, then calls
the base version. The base clears the fuse timer and, only while the ready idle is set and
`ArmTimestamp > 0`, sets `ArmTimestamp = -1`, clears the armed item and returns `Success`. It does
not clear the ready idle. The grenade stays in the inventory: it only leaves it in `ThrowExplosive`.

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
  `RightHandGunSocket`, offset (-1.7, -1, -2.8) with rotation X 1.1, Y -10, `OutHand = Right`, `OutUseHackerPawnWeaponAnims = true`,
  `OutIsHandheldConsumable = false`, `OutIsHandheldExplosive = true`, item category `HandheldGrenade`.
  The hand is fixed to the right hand. `ANIMBP_ProximityMine` returns `HandheldProximityMine`.
- `_BP_HandInteractionComponent.HandleEventWeaponDrawn` stores these values on the hand.
  `IsHandheldExplosive` is not stored.
- `physical_grenade_throw` and `physical_mine_throw` in `[explosives]` of
  `system_reshock_vr_config.ini` choose the throw (`VRSettings`). With `1` the kind has a
  throwable profile and uses the physical throw; with `0` it has none and uses the aimed throw.
  Grenades default to `1`, the proximity mine to `0`. Neither key has a row on the VR options
  page yet. The plugin reads the file at its first use and again on the UEVR custom event
  `system_reshock_vr.reload_settings` (see `vr-options-menu.md`); otherwise a change in the file
  takes effect after the game restarts.
- `_BP_VRBody` still declares two flags, `bPhysicalGrenadeThrow` and `bPhysicalMineThrow`. Nothing
  sets or reads them. They are left from an earlier design and are to be deleted from the
  Blueprint, followed by a run of `Generate.ps1`.
- With a throwable profile, `VRThrowable` mutes the right trigger and throws from the hand (see
  "VR throw: agreed behaviour"). Without one, the trigger runs the vanilla arm. A grenade is then
  thrown by the aimed throw (`grenade-path-visualizer.md`, "The aimed throw"), the proximity mine
  by the vanilla throw. Both go along `PlayerCamera`.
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
| Velocity = camera direction × 800 or 1200 | Velocity = the hand's velocity at the release (scaled), no spin |
| Contact damage from 800 / 1200 | Contact damage from the real release speed (`GetContactDamageFromSpeed`) |
| Grenade always in the right hand | Grenade in either hand |

## Release path tested in the game

These steps were run by hand with the UEVR MCP tools in the Steam build. They give a working physics
throw that keeps the game's fuse, inventory and damage:

1. `TryArmExplosive()` on the equipped `WEAPON_*GrenadeManager_C` arms the grenade without the arm
   montage. `ArmTimestamp` is set and the fuse runs.
2. `ThrowExplosive(0)` spawns the projectile and removes one grenade from the inventory. With speed 0
   the projectile gets no launch velocity and `ContactDamage` is 0. It already simulates physics.
3. `SetPhysicsLinearVelocity` and `SetPhysicsAngularVelocityInDegrees` on the projectile's `Capsule`
   launch it. A velocity of (700, -60, 300) carried it about 6.6 m; it bounced and rolled with its
   trail and bounce sound, and exploded on its own timer.
4. `EVENT_OnThrowFinished()` on the grenade manager must then be called by the plugin. Without it the
   manager stays in `IsWaitingToHolster`, the grenade mesh stays hidden, and no new grenade is drawn.
   After the call the next grenade is drawn into the hand.

Still to do in code: move the projectile to the hand before setting its velocity, and set
`ContactDamage` from the release speed and call `TryBindCollisionEvent`.

The new projectile is a `FragGrenadeProjectile_C` (or another class) in the streaming level of the
current map, for example `00_Reactor_Interacts.PersistentLevel.FragGrenadeProjectile_C_2147470913`,
not in `CitadelStation`.

**The 3 s fuse runs from the spawn even when the grenade is not armed.** During a test, a grenade that
waits for the next step explodes at the player's feet. Set `DetonationTimer` on
`Default__FragGrenadeProjectile_C` to 30 for slow tests, and back to 3 afterwards.

### What goes through ProcessEvent

Recorded during one vanilla throw. These can be hooked with UEVR's UFunction hook:

- `PAWN_Hacker_Simple_C.ReceiveAnimationMessage`: the pawn receives the notify messages
  (`armexplosive`, `throwexplosive`, `tossexplosive`) before they reach the weapon. It is the place to
  stop the vanilla throw.
- `PAWN_Hacker_Simple_C.InpActEvt_Gamepad_Real_PrimaryAttack_*`: fire pressed and released.
- `GrenadeProjectile_Base_C.ReceiveBeginPlay`: runs inside the spawn, before the launch velocity.
- `ITEM_HandheldExplosive_Base_C.EVENT_OnThrowFinished`: called by the action's `OnActionEnded`.
- `GrenadeProjectile_Base_C.EVENT_OnComponentHit`: fires on every bounce, not only the first.

`Activate`, `Deactivate`, `ThrowExplosive` and `LaunchExplosiveFromCamera` are not in the list. They
are called from Blueprint to Blueprint, so a hook on them does not fire. The plugin calls them itself.

### Hand position

The mod attaches `PlayerCamera` to the right hand or to the weapon barrel. So `MotionControllerRight`,
the VR body socket `RightHandGunSocket` and the weapon mesh all read within a few centimetres of the
camera, and the camera is no reference for the head or for the left hand. The throw takes the hand's
position, rotation and velocity from the VR body's motion controller components
(`MotionControllerLeft`, `MotionControllerRight`), which the held item is attached to.

`PropRoot` on the arms mesh, where a vanilla throw spawns, is not at the hand. The arms mesh hangs on
the capsule and plays the flat-screen animation (`grenade-path-visualizer.md`, "Why the game's throw
cannot be used").

### Either hand

The game equips one handheld with one armed item at a time, so one grenade in one hand at a time is
natural. The hand choice lives in the mod's anim Blueprint and VR body, which the mod owns and can
change. Two armed grenades at once would need more than the game's handheld logic.

## VR throw: agreed behaviour

This is the behaviour agreed for the VR physical throw. It applies to the frag, gas and EMP
grenades and to proximity mines. Each kind has a throwable profile in `vr_throwable_profiles.cpp`:

- **grenade:** matches `WEAPON_GrenadeManager` and its children, the frag, gas and EMP grenade
  managers, while `physical_grenade_throw` in `[explosives]` is `1`, the default. It stops the
  fuse beep of the hand and calls `InitializeGrenade`.
- **proximity mine:** matches `WEAPON_ProximityMineManager` while `physical_mine_throw` in
  `[explosives]` is `1`. The default is `0`: the mine then has no profile and the aimed throw
  throws it. The profile does what that manager's `LaunchExplosiveFromCamera` does: `InitializeProximityMine` (physics on, hit events, the tick
  that arms the mine when it lands) and a spin of (0, 0, 1080) degrees per second. The mine has
  no fuse beep. Its contact damage is fixed: `ContactDamage` 10 on the projectile, applied when
  it hits an actor. It spawns level, with only the hand's yaw (`spawn_level`), because its hover
  needs that (see "The proximity mine in flight" below).

The text below says "grenade" for both.

**Taking a grenade into a hand**

- From the item selector: always into the right hand.
- From the slot on the right hip, which shows the explosive in the lowest hotbar slot that holds
  one. An empty right hand takes it the game's way: the grip there equips it, as the item selector
  does. The left hand takes it with the grip into the offhand
  (`_BP_ExplosivesHandlerComponent`); nothing leaves the inventory.
- The grenade stays in the hand when the grip opens, in either hand.
- To put an unarmed grenade back, release the grip over the shoulder, in the backpack zone. The
  right hand holsters it (the holster gesture). The left hand puts it back into the slot
  (`TryReturnToBackpack` of the handler, called by the hand interaction's `TryRelease`).
- After a throw the left hand is empty; it takes the next grenade from the slot. The right hand
  draws the next one by itself while any are left.
- Opening the MFD or a menu empties the left hand. The grenade stays in the inventory.

**Arming and throwing**

- The trigger of the hand that holds the grenade arms it, while the grip is held. The vanilla arm
  animation plays. Without the grip held, the trigger does nothing.
- An armed grenade in the hand is hot but has no countdown. The fuse beep keeps its slowest rhythm
  (0.4 s) for as long as it is held. A mine has no beep.
- A second trigger press disarms it. The game has no disarm animation, so the vanilla arm
  animation plays again, and the grenade is disarmed (`TryDisarmExplosive`) when it ends. The arms
  then go back to their idle, and the grenade stays in the inventory. While the arm animation
  runs, a trigger press does nothing, and a grip release does not throw. The grenade in the
  offhand is disarmed at once, and the left hand plays its arm motion once more while the grenade
  is already disarmed (`_BP_ExplosivesHandlerComponent.bHeldExplosiveDisarming`).
- Releasing the grip with an armed grenade throws it. The grenade leaves the hand in the direction
  the hand moved at the release, at a launch speed that grows with the hand speed, so a faster arm
  movement throws further. See "How the release velocity is measured" below. The thrown grenade gets
  its full fuse (`DetonationTimer`, 3 s) from the throw, with the vanilla beep that speeds up. A
  thrown mine arms itself when it lands, as in the vanilla game.
- Releasing the grip while the grenade is still arming throws it as soon as it is armed, with the
  hand's velocity at the release.
- When the VR runtime reports the hand as not tracked at the release, the hand's pose is only an
  estimate that drifts. The grenade is then not thrown: it is disarmed, as with a second trigger
  press, and stays in the hand. The player arms and throws again. A release while still arming
  disarms as soon as the game has armed. Tracking is checked only at the release: losing it while
  holding does nothing, so it can come back before the throw. Without the runtime's state
  (unknown), the throw works as usual.
- Releasing the grip with an unarmed grenade does nothing; the grenade stays in the hand. In the
  backpack zone the release puts it back (see above).
- The vanilla throw and toss animations and their messages do not run for these grenades.
- A grenade's contact damage comes from the release speed, with the game's
  `GetContactDamageFromSpeed`.
- The explosion damage and effects are the game's: for the frag grenade the values from
  `DT_FragGrenade` with the vanilla falloff over the blast radius. The throw speed does not change
  them.

**How the hot grenade works** (`vr_throwable.cpp`)

When the game has armed the grenade, the plugin clears `FuseTimerHandle`, so the game never throws
it by itself. Every tick while it is held, the plugin sets `ArmTimestamp` to the current play time.
The beep then always measures 0 s since arming and keeps its slowest interval. At the throw,
`InitializeGrenade` gets that `ArmTimestamp`, so the projectile's fuse starts from the throw:
`max(ArmTimestamp + DetonationTimer - now, GetMinimumFuseTime())` is the full `DetonationTimer`.

**How the release velocity is measured** (`vr_controllers.cpp`)

Each engine tick, `VRControllers` reads the world location of each hand's motion controller
component on the VR body and of the pawn. The hand's velocity is its move since the tick before,
divided by the tick time. The hand's velocity relative to the pawn is that velocity minus the
pawn's move in the same tick, so walking, lifts and pushes are not in it. Snap and smooth turns
of the view still are: they turn the VR body around the pawn. A head turn is not, because the
measure takes out only the pawn's move, not its rotation, which follows the head.

When the grip opens, the plugin takes the hand's velocity relative to the pawn, and the pawn's
velocity from its movement component (`GetVelocity`).

Optionally the velocities are smoothed: they are then the average of the last 2 to 4 ticks'
velocities (`VRControllers::smoothed_velocity`). Ticks in which the runtime reported the controller as not
tracked, or its state is unknown, are left out. When no tick is left, the raw velocity of the
current tick is used. By default only the direction is smoothed: the result has the speed of the
current tick (`speed_from_last_tick`). In a throw the hand speeds up until the release, so an
average of the speeds is lower than the release speed, and more so for throws that speed up late,
such as an overhead or backhand throw. Smoothing is on by default, over 3 ticks; "Throw tuning" in
the plugin window turns it and the speed option off or on and sets the number of ticks.

The throw uses the hand's relative velocity with a held speed (`SpeedHold`,
`VRControllers::update_held_velocity`). A grip released late, when the hand already slows down,
would otherwise throw weakly; a real object keeps the speed of the swing. While the newest tick's
speed rises, the held speed follows it, and each new top is a peak. After a peak the held speed
is `current + (peak - current) * w(t)`, with t the seconds since the peak and
`w(t) = 1 / (1 + (t / hold)^steepness / 9)`. With the defaults (hold 0.2 s, steepness 8), w is
1.0 at 0.1 s, 0.9 at 0.2 s, 0.37 at 0.25 s and 0.03 at 0.4 s: the speed drops little for 0.2 s,
then follows the hand. Only tracked ticks set a peak. The direction stays the smoothed one.
"Throw tuning" turns it off or on and sets both values.

The launch speed comes from the hand speed `v` relative to the pawn, in one of two modes, set by
the throwable's profile (`speed_mode`):

- **Linear:** `speed_scale * v`. The proximity mine uses this mode with `speed_scale` 5.0, but
  its `min_speed` and `max_speed` are equal, so its speed is always 1500 (see below).
- **Quadratic:** `quadratic_a * v² + quadratic_b * v`. `quadratic_a` makes fast throws gain more
  than slow ones. The grenade profile uses this mode, with `quadratic_a` 0.0033 and `quadratic_b`
  2.0: slower than the linear mode for slow throws (233 at a hand speed of 100), 1200 at a hand
  speed of about 372.

The grenade flies in the direction of the hand's relative velocity at that speed, with
`launch_pitch_offset` degrees added to its pitch (the speed stays). At the release the hand still
moves up along the arc of the swing, so the launch is higher than where the player aims. Mines
thrown in the game left on average 25° above the head's pitch (12° to 32°); the vanilla mine flies
along the view. The mine's offset is -15°; the grenades' is 0, because they fall in a normal
arc. Then
`pawn_velocity_share` of the pawn's velocity is added, unscaled: 0.7 for both profiles, so
walking at about 275 units per second adds about 190. The result never goes above the profile's
`max_speed`, the vanilla `ThrowSpeed` of each: 1200 for the grenades, 1500 for the mine. A
result slower than the profile's `min_speed` is raised to it in the same direction: 0 for the
grenades, 1500 for the mine. The mine therefore always flies at its vanilla speed, with the full
hover, and the hand gives only the direction.

**The proximity mine in flight** (`ProximityMineProjectile.UpdateHoverMotion`)

The vanilla mine flies flatter than a grenade. Every tick while it simulates physics, the mine
turns its gravity off and pulls itself down with its own force instead:

- `HoverAmount = Ease(0, 1, SpeedFactor * |up.Z|, EaseIn, exponent 10)`, that is
  `(SpeedFactor * |up.Z|)^10`. `SpeedFactor` is the horizontal speed / 1500, at most 1 (1 on the
  first tick). `up.Z` is how level the mine mesh is.
- The down force is `lerp(980, 200, HoverAmount)` (`AddForce`, not an acceleration, so the
  mesh's mass scales it).
- A force of `25 * HoverAmount` at one edge makes it wobble.

Because of the exponent, the lift only counts near 1500 with the mine level: at a horizontal
speed of 1350 `HoverAmount` is 0.35, at 1200 only 0.11. A tilt of 25° cuts it to about a third.
When the mine hits something (`EVENT_OnProximityMineHit`), its gravity comes back, the spin and
physics stop, it attaches to what it hit and starts to arm.

**Controller tracking state** (`vr_controllers_tracking.cpp`, `openxr_runtime.cpp`)

OpenXR marks each located pose with `XR_SPACE_LOCATION_POSITION_TRACKED_BIT`. A runtime that has lost
a controller still reports a position but clears that bit. UEVR reads the bit for each grip space
but does not give it to plugins, and it builds the OpenXR loader into `UEVRBackend.dll`. So the
plugin hooks `xrLocateSpace` of the runtime itself, which works the same on every OpenXR runtime:

1. The runtime DLL is the loaded module that exports `xrNegotiateLoaderRuntimeInterface`. When there
   are several, it is the one the active runtime manifest names (`XR_RUNTIME_JSON`, else the
   `ActiveRuntime` registry value).
2. The plugin negotiates with it as the OpenXR loader does, and asks its `xrGetInstanceProcAddr` for
   `xrLocateSpace` with UEVR's `XrInstance`.
3. It hooks that function with UEVR's `register_inline_hook` and records the flags and position of
   each located space.
4. A hand's grip space is the space located against UEVR's stage space whose position equals UEVR's
   grip pose for that hand.

The plugin window shows the result under "Controller tracking", and the log has a
`[vr_controllers]` line for it. When any step fails, or under OpenVR, the state is unknown. The
log has a `[vr_controllers][set_tracking]` line each time a hand's state changes. The throw does
not use the state yet; the `[vr_throwable][use_grip_release]` line logs it with the release speed.

Each throwable's speed mode and its values are in the "Throw tuning" section of the plugin window,
with the tracking state. They are for testing and are not saved; the defaults are in the profiles.

## Open questions

- Do the VR body and `HandheldConsumableCollision` block the capsule when it spawns at the hand?
- What does the grenade hit on an enemy? The capsule ignores Pawn, so contact damage must come from
  the enemy's mesh or another channel.
