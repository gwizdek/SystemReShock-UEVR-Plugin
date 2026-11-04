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
| Velocity = camera direction × 800 or 1200 | Velocity = the hand's throw vector (smoothed, scaled), no spin |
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

`PropRoot` on the arms mesh, where a vanilla throw spawns, is 10 to 25 cm below and behind the camera,
not at the hand.

### Either hand

The game equips one handheld with one armed item at a time, so one grenade in one hand at a time is
natural. The hand choice lives in the mod's anim Blueprint and VR body, which the mod owns and can
change. Two armed grenades at once would need more than the game's handheld logic.

## VR throw: agreed behaviour

This is the behaviour agreed for the VR physical throw. It applies to the frag grenade only. EMP and
gas grenades and proximity mines keep the vanilla throw.

**Taking a grenade into a hand**

- From the item selector: always into the right hand, as now.
- From the belly holster, in front of the body at the belly: reach there with an empty hand and press
  the grip. This works for either hand, and only while no weapon is equipped. When the other hand
  holds a gun, the holster does nothing.
- Release the grip at the holster with an unarmed grenade to put it back.

**Arming and throwing**

- The trigger of the hand that holds the grenade arms it, while the grip is held. The vanilla arm
  animation plays and the fuse starts, as in the game. Without the grip held, the trigger does nothing.
- Releasing the grip with an armed grenade throws it. The grenade leaves the hand with the hand's
  throw vector's direction at a launch speed that grows with the hand speed, so a faster arm
  movement throws further. See "How the throw
  vector is measured" below.
- Releasing the grip with an unarmed grenade does nothing; the grenade stays in the hand.
- The vanilla throw and toss animations and their messages do not run for the frag grenade.
- Contact damage comes from the release speed, with the game's `GetContactDamageFromSpeed`.
- The explosion damage is the game's: the values from `DT_FragGrenade` with the vanilla falloff over
  the blast radius. The throw speed does not change it.

**Holding too long**

- When the fuse runs out in the hand, the grenade explodes in the hand. The explosion damages the
  world as usual, but the player loses exactly 1/4 of the maximum health from it.
- The game's difficulty rule stays: on combat difficulty 0 the fuse does not run while the grenade is
  held, so it never explodes in the hand. After the throw it gets at least 0.4 s.

**How the throw vector is measured** (`vr_hand_motion.cpp`)

The throw vector is built from the time the trigger starts arming until the grip opens. Each engine
tick adds one sample: the world location of the hand's motion controller component on the VR body.

1. A sample the VR runtime reports as **not tracked** is invalid (see "Controller tracking state"
   below). Every other sample is checked against a prediction: the last valid location plus the last
   valid velocity times the tick time. The sample is invalid when it is a **jump** (too far from the
   prediction). Without the runtime's state it is also invalid when it is a **slowdown** (the speed
   drops too fast) or a **turn back** (the direction turns too far while the hand moves fast). With
   the runtime's state these two checks are off: they rejected the real end of a wind-up, where the
   hand turns round fast.
2. A valid sample moves the throw vector towards its velocity with `VInterpTo`. This is how
   `_BP_MeleeWeaponHandler.UpdateMotionVector` builds `GripVelocityVector`. The difference is that
   the throw divides by the tick time, so the vector is in units per second and does not depend on
   the frame rate.
3. An invalid sample is replaced by the prediction, and the vector moves towards the last valid
   velocity.
4. After 3 invalid samples in a row, tracking counts as lost. The vector built so far is kept when it
   has at least 3 valid samples. A new vector starts with the next tracked sample, so a hand that
   loses tracking while it waits, and is tracked again for the swing, is measured normally. Samples
   before the first tracked one are skipped.

Each valid sample also gives the controller's spin: its angular velocity from the change of its
orientation since the last valid sample. The spin is smoothed with the same `VInterpTo` speed as the
vector (`vr_hand_spin.cpp`).

The vector is an average over the last samples, about `1 / interp speed` seconds (40 ms at 20 and
90 frames per second). On the arc of a swing it therefore points where the hand was going that long
ago: too high and too far back in an overhand throw. At the release the vector is turned forward
about the spin axis by spin × that age × **spin lead** (0.5), at most 15 degrees. For an arm that
turns stiffly about the shoulder a spin lead of 1 is exact. A wrist flick turns the controller faster
than the hand's path, so the default is lower. The turn changes only the direction, not the speed.

At the release the new vector is used when it was built from at least 4 valid samples. Otherwise
the kept vector from before the last loss is used, if there is one and it is at least 100 units per
second. A slower kept vector measured the hand waiting before the swing, while the swing itself was
not tracked, so it gets the lost tracking toss. A new vector slower than 15 units per second drops
the grenade: the hand was held still.

The launch speed comes from the hand speed `v` with three values of the throwable's profile:

- up to `gain_start_speed` (150 for the frag grenade) it is `speed_scale * v` (3.0);
- above it, `speed_scale * (v + speed_gain * (v - gain_start_speed)² / gain_start_speed)`, with
  `speed_gain` 2.0.

The curve has no kink at the start speed. Slow throws keep the linear scale; a frag grenade reaches
its `ThrowSpeed` of 1200 at a hand speed of about 255 instead of 400. The launch speed never goes
above `ThrowSpeed`.

When the runtime's tracking state was not known for every sample, two more checks must pass:

- the controller travelled at least 60 units over the valid samples;
- the vector is at least 100 units per second.

These checks are needed because lost tracking on WMR does not look like a jump. The controller
moves slowly and smoothly towards the body, so every sample passes the checks in step 1.

When a condition fails, the grenade gets the lost tracking toss: the vanilla toss speed from the
throwing side's hip towards the point 500 units along the view, raised by 25 degrees. The thrown
grenade gets no spin.

**Controller tracking state** (`controller_tracking.cpp`, `openxr_locate_hook.cpp`)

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
`[controller_tracking]` line for it. When any step fails, or under OpenVR, the state is unknown and
the throw uses the travel and speed checks. The log has a `[controller_tracking][set_state]` line
each time a hand's state changes.

All of these values, the `VInterpTo` speed (20), each throwable's three launch speed values and a
switch to ignore
the runtime's tracking state are in the
"Throw tuning" section of the plugin window. They are for testing and are not saved; the defaults
are in `HandMotionSettings` and in the profiles.

## Open questions

- Do the VR body and `HandheldConsumableCollision` block the capsule when it spawns at the hand?
- What does the grenade hit on an enemy? The capsule ignores Pawn, so contact damage must come from
  the enemy's mesh or another channel.
