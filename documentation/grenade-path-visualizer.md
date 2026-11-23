# Grenade Path Visualizer

This document describes the predicted grenade path: a Niagara trail that shows where a thrown
grenade will fly and where it will first hit. It also describes the aimed throw, the grenade
throw the path belongs to.

The trail is drawn by `_BP_VRBody` (Niagara component `ExplosiveProjectileTrace`, system
`NS_ProjectileTrace`, functions `StartProjectileTrace`, `ProjectileTrace(StartPosition,
ForwardVector)` and `StopProjectileTrace`). `ProjectileTrace` passes `ForwardVector` as the
launch velocity to `Predict Projectile Path By TraceChannel`, and the path points to
`User.PointArray`.

The ribbon's material is `/Game/Mods/VFX/M_ProjectileTrace`, made by the AssetGen generator
`ProjectileTrace` (`tools\AssetGen\GenerateAssets.ps1 -Only ProjectileTrace`). It copies the
look of the game's laser beam (`M_HoloSimple`): additive, unlit and two-sided, with a bright core
that fades to the ribbon's edges (`Sharpness`, default 3), moving noise, and a fade-in over the
first 1/40 of the ribbon, at the hand. Its colour is `Particles.Color` × its alpha.

The noise is the laser's own 3D noise texture, `VT_VolumetricNoise`. The generator makes a
stand-in at the game's path (`/Game/Art/Materials/LayeredMaterials/Volumetrics/`, chunk 0, never
shipped), and in the game the material reads the real texture. The laser's emitter writes a
constant pan speed (`TexturePan`, a dynamic material parameter) once per particle, and
`M_HoloSimple` moves the noise with time. The laser's own speed is not known: the module input
names are trimmed from the cooked game, and the spawn script's constants are 1, 0.5, 5, 0.1, 256
and 1.5.

The trace reads its noise settings from the dynamic material parameter (index 0), which the
emitter fills from its user parameters: `NoiseTiling`, `NoisePan`, `NoiseStrength` and
`NoiseContrast`. It samples the texture at (U × tiling − Time × pan, V, Time × pan × 0.2), so
the noise flows from the hand towards the hit and changes as it flows. The ribbon's brightness
is multiplied by lerp(1, noise ^ contrast, strength). The contrast makes dark gaps, which stay
visible when the bright line clips; a plain 0.4..1 range did not show in a test, because the line
clipped at the laser's colour. Where no particle data is bound, the material uses 23.7, 0.23, 1
and 0.63, the look tuned in the headset next to the sparq's laser.

`NS_ProjectileTrace` has one emitter, named `TeleportColor` after the effect it was copied from.
Its Emitter State follows the system's life cycle. Spawn Burst Instantaneous spawns the beam's
100 particles once, at Spawn Time 0, and they live as long as the system (lifetime 100000).
Spawn Beam gives each particle its place along the beam (`RibbonLinkOrder` = 1 − normalized
execution index). The Scratch Pad module `PositionFromArray` then moves the particle to point
Round(`RibbonLinkOrder` × last index) of `User.PointArray` every frame. All particles share one
ribbon: `RibbonID` comes from `Emitter.BeamID`, which does not change.

So every start must make exactly one set of particles. `_BP_VRBody` does this:

- `StartProjectileTrace` shows the component and calls `ReinitializeSystem`. That throws the old
  system instance away with its particles and makes a new one.
- `StopProjectileTrace` hides the component and calls `Deactivate`. The System State's Inactive
  Response is Kill, so the system and its particles are gone at once, and nothing runs while the
  path is hidden.

`ResetSystem` does not work for the start. On an active component it restarts the emitter
without killing its particles (UE 4.27, `ResetSimulation(bKillExisting = false)`), so the burst
adds another 100 particles to the same ribbon. With several sets on one ribbon, the beam near the
hand was missing or flickered from frame to frame, and it got worse with every throw.

Particle Update writes `Particles.Color` from `User.TraceColor` every frame. `TraceColor` is a
default in `NS_ProjectileTrace`, (0.06, 0, 0). The laser's own `LaserColour` is (0.2, 0, 0), but
`M_HoloSimple` dims it far more than `M_ProjectileTrace` dims the trace, so the trace needs a much
smaller value.

The plugin sets only `ViewPosition`, to the VR body's `HMDComponent`, every tick.

Everything else about the look is set by the user parameters' defaults in `NS_ProjectileTrace`,
in the editor:

- `NoiseTiling`, `NoisePan`, `NoiseStrength`, `NoiseContrast`: a Dynamic Material Parameters
  module in Particle Update passes them to the material.
- `BaseWidth`, `WidthPerDistance`: a Scratch Pad module, last in Particle Update, makes each
  point's `Particles.RibbonWidth` max(BaseWidth, distance to ViewPosition × WidthPerDistance) and
  sets `Particles.Color` to `TraceColor` with its alpha multiplied by BaseWidth / width, so a
  widened part keeps its brightness. Far away a ribbon thinner than a pixel covers it in one frame
  and misses it in the next, so it breaks up and flickers, worse under DLSS, which renders at a
  lower resolution. About two render pixels of the G2 with DLSS is a `WidthPerDistance` of 0.003
  (0.0008 rad per pixel at about 60 % render resolution). The material also has Responsive AA on,
  which keeps TAA and DLSS from smearing the line.

The plugin decides when the trail shows and what it gets, in
`SystemShockVR\vr_projectile_trace.cpp`:

- It shows while the aimed throw has a hot grenade: `physical_grenade_throw` is `0`, the
  equipped weapon is a `WEAPON_GrenadeManager` (or a child), and the trigger armed it
  (`ArmTimestamp` > 0). The throw and a second trigger press both set `ArmTimestamp` to -1, so
  the trail then stops. It also stops when play stops for a menu.
- Every tick the plugin calls `ProjectileTrace` with the aimed throw's start point and, as
  `ForwardVector`, its launch velocity × 0.99 (see "How well `PredictProjectilePath` matches the
  flight").

The facts come from the vanilla Blueprints (read with the bytecode exporter), the game's
`DefaultEngine.ini` collision settings and the UE 4.27 engine source. How the game throws
grenades in general is described in `grenades.md`.

## When the path is shown

The path is used only when `physical_grenade_throw` in `[explosives]` of
`system_reshock_vr_config.ini` is `0`: Physical Grenade Throw is off on the VR options page.
The default is `1`. A held grenade then has no throwable
profile, and the aimed throw (below) throws it (`grenades.md`, "How the VR mod handles grenades
now"). The player points the hand where the grenade should go. The path replaces the laser
pointer and the crosshair as the aiming aid.

With the physical throw on, the launch velocity comes from the hand's swing at the moment the
grip opens. A path drawn before that would follow the hand every frame and tell the player
little, so it is not planned for that mode.

## What the game throws

### Classes

Each grenade manager names one consumable item, and each item names one projectile class:

| Manager (handheld) | Item (`ConsumableItemClass`) | Projectile (`ProjectileClass`) |
|---|---|---|
| `WEAPON_FragGrenadeManager` | `ITEM_FragGrenade` | `FragGrenadeProjectile_C` |
| `WEAPON_GasGrenadeManager` | `ITEM_GasGrenade` | `GasGrenadeProjectile_C` |
| `WEAPON_EMPGrenadeManager` | `ITEM_EMPGrenade` | `EMPGrenadeProjectile_C` |

The three managers are children of `WEAPON_GrenadeManager`. The three projectiles are children of
`GrenadeProjectile_Base_C` → `ExplosiveProjectile_Base_C` → `AActor`. No projectile overrides the
capsule; the gas and EMP projectiles only use another mesh asset.

### Physics body

The body that flies is the `Capsule` of `GrenadeProjectile_Base`, not the mesh:

| Component | Settings |
|---|---|
| `Capsule` (`UCapsuleComponent`, child of `DefaultSceneRoot`) | Radius 5, half height 7 (the half height includes the round ends). Profile `PickupPhysicsActor`, object type `ECC_GameTraceChannel2` (named `PickupPhysicsBody`), `QueryAndPhysics`, `bUseCCD` true, `AngularDamping` 0.1, physical material override. Response overrides: Pawn Ignore, Camera Ignore, TileGeometry Ignore, RangedWeapons Block. |
| `GrenadeMesh` (static mesh, child of the capsule) | `NoCollision`, no overlap events. Visual only. |

The template does not set `LinearDamping`, `bEnableGravity` or a mass, so they keep the engine
defaults: linear damping 0.01, gravity on.

What changes at run time:

- `ExplosiveProjectile_Base.InitializeExplosive` calls `SetSimulatePhysics(true)` on the capsule.
  It changes collision responses only when the instigator is **not** player-controlled
  (`IsPlayerControlled`). A player's grenade keeps the settings above.
- `MarkHasBeenDetonated` turns physics and collision off after the explosion.
- `GrenadeProjectile_Base.TryDamageShields` reflects the velocity when the grenade hits an enemy
  shield (`SetPhysicsLinearVelocity`).
- Nothing in the grenade Blueprints adds a force or changes gravity, damping or mass in flight.

### Gravity

The game's `DefaultEngine.ini` does not set `DefaultGravityZ`, so it is the engine default,
-980 uu/s². A level can still override it in its World Settings; this has not been checked in
the game. To check, read `GetWorld().GetGravityZ()` in a few levels.

### The proximity mine is different

`ProximityMineProjectile` has no capsule; its body is `ProximityMineMesh`. Every tick in flight,
`UpdateHoverMotion` turns the mesh's gravity off and calls `AddForce` (a force, not an
acceleration) with `Ease(-980, -200, HoverAmount)` downwards (`grenades.md`, "The proximity mine
in flight"). How fast it falls depends on the mesh's mass, which has not been read, and on
`HoverAmount`, which changes during the flight. A path with constant gravity is only a rough
guide for the mine.

## The aimed throw

`SystemShockVR\vr_aimed_throw.cpp` throws the grenade while `physical_grenade_throw` is `0`. The
game's input runs as in the flat-screen game: the trigger arms, the release starts the throw
montage. The plugin does the throw itself:

- **When:** when the right trigger is released, in the plugin's input callback, before the
  game sees the release. The game's `Deactivate` only queues the throw montage
  (`TryQueueAction`), and the montage's notify can fire in the same engine tick the montage
  starts, so watching for the montage (`IsThrowingExplosive()`) comes too late. That check stays
  as a fallback, for a throw that the release did not start.
- After the plugin's throw, the game handles the release with no armed grenade. In tests it
  started no throw or toss montage then, so the hand plays no throw animation.
- **From where:** the hand's motion controller, moved out of walls
  (`VRThrowableLaunch::hand_spawn_location`), the same point as the physical throw.
- **How fast:** `PlayerCamera` forward × `ThrowSpeed` (1200). The mod attaches `PlayerCamera` to
  the right hand, so this is where the hand points.
- The rest is the physical throw's code (`VRThrowableLaunch::throw_item` with the grenade
  profile): the item leaves the inventory, and the damage, fuse and contact damage are set as
  in the game.
- The throw clears the armed item. The montage's `throwexplosive` notify then does nothing,
  because `ReceiveAnimationMessage` calls `ThrowExplosive` only for a valid armed item.
- When `IsThrowingExplosive()` has been true and turns false (at most 3 s later), or when it
  has not turned true within 0.5 s (the game often queues no montage after this throw), the
  plugin calls
  `EVENT_OnThrowFinished`, which the game's throw binds to the end of the montage. It shows the
  grenade in the hand again and draws the next one.

A release while the arm animation still runs throws nothing at once. The tick fallback throws the
grenade from the hand at `ThrowSpeed` if a throw montage starts later.

A hot grenade has no countdown in the hand, as in the physical throw: the plugin stops the game's
fuse timer once and moves `ArmTimestamp` to now every tick (`VRThrowable::stop_game_fuse`,
`VRThrowable::keep_hot`). Without that the game's fuse threw the grenade after 3 s with no fuse
left, and it exploded at once.

### Why the game's throw cannot be used

The game spawns the grenade at `ITEM_ExplosiveBase.GetIdealSpawnTransform`: the `PropRoot` socket
of the pawn's arms mesh (`CharacterMesh0`), moved back towards `GetHeadTransform` when a wall is
in between. In VR, `CharacterMesh0` is attached to the pawn's capsule and plays the flat-screen
arm animation, so `PropRoot` follows only the body's yaw. Measured in the idle pose, it is about
38 units in front of the capsule centre, 12 units to the right and 45 units above it, wherever
the VR hand is. The throw montage moves it further. `GetHeadTransform` returns `PlayerCamera`,
which is on the hand.

### The game's launch

These are the game's own values. The aimed throw keeps the ones that still fit.

**When.** Fire released after the grenade is armed and held longer than `ThrowChargeDuration`
(0.1 s) plays `CH_Hacker_Grenade_ThrowHigh_Montage`. Its `throwexplosive` notify calls
`ThrowExplosive(ThrowSpeed)`. An earlier release plays the short toss montage and its
`tossexplosive` notify calls `ThrowExplosive(TossSpeed)`. The projectile therefore spawns at the
notify, some time after the release. The notify time in the montage has not been measured.

**Speed.** `ITEM_ExplosiveBase.ThrowSpeed` = 1200, `TossSpeed` = 800 uu/s. Show the 1200 path
while the grenade is armed.

**Direction.** `ITEM_HandheldExplosive_Base.LaunchExplosiveFromCamera`:

```
target    = PlayerCamera.location + PlayerCamera.forward * 2000
yaw       = yaw of (target - start)
pitch     = pitch of PlayerCamera.forward
direction = forward vector of Rotator(pitch, yaw, 0)
velocity  = direction * Speed     (AddImpulse with bVelChange = true, so mass does not matter)
```

The grenade gets no part of the player's velocity and no spin. The aimed throw leaves out the
yaw step: it starts at the hand, which is where the camera is, so the step would change nothing.

## How well `PredictProjectilePath` matches the flight

### Integration

In UE 4.27, `UGameplayStatics::PredictProjectilePath` (`GameplayStatics.cpp`) steps with the
average of the old and new velocity. For constant gravity this is exact. It has no drag.

PhysX steps the grenade once per frame with semi-implicit Euler and applies the 0.01 linear
damping, so the real grenade lands slightly short. Simulated landing errors, 150 units below the
start point:

| Launch | Exact distance | 90 fps | 72 fps | 45 fps |
|---|---|---|---|---|
| 1200 uu/s, 30° up | 1494 uu | -22 | -25 | -32 |
| 1200 uu/s, 10° up | 952 uu | -12 | -15 | -21 |
| 800 uu/s, 20° up | 676 uu | -9 | -10 | -15 |
| 400 uu/s, 30° up | 275 uu | -4 | -4 | -6 |

The error stays under about 2 %, which is enough for a visual. Multiplying the launch velocity by
about 0.99 makes it smaller.

### Collision: use the trace channel, not object types

**`Predict Projectile Path By ObjectType` does not fit.** An object-type sweep hits every
component of the listed types that has queries enabled, whatever that component's responses are.
The path would stop on volumes the grenade flies through:

- trigger volumes (profile `Trigger`, WorldDynamic, query only);
- scan volumes (profile `Scannable`, WorldDynamic, query only);
- `MotionSensor` volumes, including the sensor spheres of proximity mines.

**Use `Predict Projectile Path (Advanced)`** with `bTraceWithChannel` true and `TraceChannel`
`ECC_GameTraceChannel2`. The struct's `TraceChannel` is a plain `ECollisionChannel`, so an object
channel works there, also in a Blueprint. The sweep then hits what blocks the grenade's own
object type. Triggers and motion sensors overlap `PickupPhysicsBody` and scan volumes ignore it,
so they do not stop the path.

The channel sweep still differs from the grenade in two ways:

- **Pawns.** The `Pawn` and `CharacterMesh` profiles block `PickupPhysicsBody` (the channel's
  default response is Block), but the grenade ignores Pawn and flies through characters. Put the
  player pawn and the VR body in `ActorsToIgnore`. When the hit actor is an enemy, add it to the
  list and run the prediction again, at most 2 or 3 times.
- **TileGeometry.** The grenade ignores the `TileGeometry` object type, but the sweep would hit
  such an object if it blocks `PickupPhysicsBody`. No profile in the game's ini uses TileGeometry
  as its object type, so this probably does not happen.

### Parameter values

| Parameter | Value | Why |
|---|---|---|
| `StartLocation` | hand spawn location | The aimed throw's spawn point. |
| `LaunchVelocity` | `PlayerCamera` forward × `ThrowSpeed` × 0.99 | The aimed throw's launch, slowed for the damping. |
| `ProjectileRadius` | 5 | Capsule radius. |
| `bTraceWithCollision` / `bTraceWithChannel` | true / true | See above. |
| `TraceChannel` | `ECC_GameTraceChannel2` | The grenade's object type. |
| `bTraceComplex` | false | PhysX collides with simple collision. |
| `ActorsToIgnore` | pawn, VR body | They block the channel but not the flight. |
| `MaxSimTime` | 3.0 | `DetonationTimer`: the path ends where the grenade explodes. |
| `SimFrequency` | 15 | Enough for the shape; the hit time is interpolated inside a step. |
| `OverrideGravityZ` | 0 | Uses the world's gravity. |

## What the path does not show

- **Bounces.** The prediction stops at the first contact. The grenade then bounces and rolls
  (metal physical material) until the fuse ends, so the impact point is where it first hits, not
  where it explodes.
- **Shield bounces.** A grenade that hits an enemy shield is reflected by `TryDamageShields`. The
  path ignores pawns and passes through.
- **The proximity mine's hover.** See "The proximity mine is different" above.

## Still to check in the game

- `GetWorld().GetGravityZ()` in a few levels.
- The notify time of `throwexplosive` in `CH_Hacker_Grenade_ThrowHigh_Montage`, to know how long
  the hand must stay still after the release.
- `GetMass()` on `ProximityMineMesh`, if the mine's path should be predicted.
