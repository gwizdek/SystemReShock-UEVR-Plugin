# SystemReShock UEVR Plugin v2.0

> [!NOTE]
> Works with Steam and GOG full game versions (dosen't work with Steam demo version).  
> You can use the Installer / Launcher app (see Releases page). Point it to your UEVR Nightly folder (the app shows the download link).  
  
Omg, it's been a lot of work to get to this point. Enjoy!  
Watch the tutorial video to see what this mod has to offer [**YouTube**](https://youtu.be/Gke3bmS2L-U?si=RVIDS3npQqPzgr2q)  
<img width="534" height="298" alt="image" src="https://github.com/user-attachments/assets/82a33495-01d4-45ee-a61c-de95002c0628" />  

You can leave me a tip here: https://ko-fi.com/gwizdek

## Features
* 6DOF Full Body IK, full roomscale VR, physical crouch
* Physical interactions (grabbing items, pressing buttons, using consumabe items, holstering weapons, etc.)
* HL:A style item selector
* Inventory (MFD) interactions using a laser pointer
* Physical Access Card for unlocking doors
* UI elements attached to hands
* Interactable Hacker Hardware togglers on right arm
* Gestures (toggle MFD, toggle flashlight, etc.)
* Many more...

## Installation
> [!NOTE]
> Try using the new installer app to install or update the mod (see Releases page)  

### Manual installation   
1) Install latest UEVR Nightly [**HERE**](https://github.com/praydog/UEVR-nightly/releases).
2) Remove your current System Shock profile folder if exists `C:\Users\{username}\AppData\Roaming\UnrealVRMod\SystemReShock-Win64-Shipping`
3) Remove any .pak mods previously installed in `Steam\steamapps\common\System Shock Remake\SystemShock\Content\Paks` folder. This includes optional mods for 1.x versions of System Shock VR by Ashok (SystemShock-VRFixes_p.pak) and mods from Nexus.  
4) Download the 2.0-beta.1 release of the SystemReShock UEVR profile from Releases page.
5) Click "Import Config" in the UEVR Frontend App and select downloaded "SystemReShock-Win64-Shipping.zip". Accept the DLL warning.
6) Copy PAK files from `C:\Users\{username}\AppData\Roaming\UnrealVRMod\SystemReShock-Win64-Shipping\paks` folder into the game's `Steam\steamapps\common\System Shock Remake\SystemShock\Content\Paks` folder.
7) Add optional mod files (Index controllers support, Red Tint Remover) - described below
8) Launch System Shock and inject UEVR at MAIN MENU (this will allow the mod to set game options for VR play)
9) Reset controller bindings in game options to defaults
10) Optional (recommended) - Tick `Autoplay Media Logs` in Gameplay Options

## How To Update (if you already have 2.x version of the mod)
1) Remove your current System Shock profile folder if exists `C:\Users\{username}\AppData\Roaming\UnrealVRMod\SystemReShock-Win64-Shipping`
2) Download a new release of the SystemReShock UEVR profile from Releases page
3) Click "Import Config" in the UEVR Frontend App and select downloaded "SystemReShock-Win64-Shipping.zip". Accept the DLL warning.
4) Copy updated PAK files from `C:\Users\{username}\AppData\Roaming\UnrealVRMod\SystemReShock-Win64-Shipping\paks` folder into the game's `Steam\steamapps\common\System Shock Remake\SystemShock\Content\Paks` folder - overwrite files.

> [!WARNING]
> PAK files copied to the game's `Steam\steamapps\common\System Shock Remake\SystemShock\Content\Paks` folder must be in sync with `SystemReShockVR.dll` file  
> This means: copy PAK files over to game's folder after each update!


> [!NOTE]
> If you have an NVIDIA GPU, use DLSS Swapper to use newer, transformer model capable version. Set profile J or K (sharpest and not as heavy as L / M)

> [!WARNING]
> Save the game to new slots often (many things can go wrong)

## Gestures

| Gesture | How To |
|---------|-------------|
| Calibrate VR view | Press **Left Thumb** while holding the left motion controller close to your left ear |
| Use Item Selector | Assign a consumable item or weapon to a hotbar slot via the MFD. Press and hold **Right Thumb**, select an item, and release the button |
| Toggle headlamp | With an empty left hand close to your left ear, press and release **Left Grip** (the headlamp or the infrared unit must be installed). The lamp sits on the back of your left hand and lights where the left controller points. While your left hand holds a weapon's front grip, the light follows the barrel |
| Move the headlamp light between hand and head | With an empty left hand close to your left ear, press and hold **Left Grip** for 1 second until the controller vibrates. In head mode the light points where you look. Do it again to move it back to the hand |
| Put an item into backpack | Release **Left Grip** or **Right Grip** while holding a pickable item over your shoulder (works if there's enough space in the inventory) |
| Toggle MFD | Place your right motion controller over your inner left wrist and press **Right Grip** |
| Holster weapon | Press **Right Grip** over your shoulder |
| Take out holstered weapon | Press **Right Grip** over your shoulder, then move your hand forward |
| Hold a weapon with both hands | Move your left hand to the weapon's front grip. The hand snaps to it |
| Unlock doors | Press and hold **Left Grip** over the Access Card (located on your waist) to hold it. Swipe the card close to yellow door scanners to unlock them (provided you picked up the correct Access Card earlier). |
| Pull levers | Grip a lever with either hand using the **Grip** button, then move your hand |
| Use consumable item | Equip a consumable item via the item selector, then use a pointing hand pose and touch the consumable with your finger |
| Quick medipatch / battery | Move your left hand to the medipatch on your right upper arm or to the battery on your left chest. Press **Left Grip** and keep holding it for 1 second: one item is used and the controller vibrates. Release and hold again for the next one. They show only while you carry them. The **Preferred Battery** option picks the battery kind when you carry both |
| Take a grenade or mine with the left hand | Press **Left Grip** on the slot at your right hip. It offers the first grenade or mine in your hotbar. Release **Left Grip** over your shoulder or at the slot to put it back |
| Throw a grenade or mine (physical throw) | Hold **Grip**, press **Trigger** to arm, swing your arm and open the hand to throw. Press **Trigger** again to disarm. Default for grenades |
| Throw a grenade or mine (aimed throw) | Press and hold **Trigger** to arm and see the throw path, release it to throw along the controller. Default for mines. Choose the throw in the **Explosives** group of the VR options |
| Toggle Hacker Hardware | Use a pointing hand pose and touch one of the Hardware Icons attached to your right forearm (hardware needs to be installed first) |
| Toggle Energy Shield | Place your left hand over your inner right wrist and press **Left Grip** (the energy shield needs to be installed first) |
| Toggle Sensaround | Place your right hand on the wrist minimap and press **Right Grip** (the Sensaround needs to be installed first) |
| Use Power Station | Hold your left hand close to the Power Station |
| Open Game Menu (not in Cyberspace) | Place your right motion controller over your inner left wrist and press **Right Thumb**  - similar gesture to: Toggle MFD |

> [!NOTE]
> If you're having problems with interactions, you can use laser pointer and press game's interaction button (B by default).  
> Laser pointer is active when you're holding a ranged weapon or you can activate it with **Right Trigger** if your hand is empty

## Controls
### General
| Button | Description |
|--------|-------------|
| A | Jump |
| B | Interact (when the Laser Pointer's dot is green) / Reload weapon |
| X | Crouch / Exit menus and interactions |
| Y | Switch weapon mode |
| Right Trigger | Fire weapon / Arm and throw a grenade or mine in the right hand / Enable laser pointer (empty hand) |
| Right Thumb (hold / release) | Select hotbar item |
| Right Stick Left / Right | Turn (smooth, or snap turn when **Snap Turn** is on in the VR options) |
| Right Stick Up | Jump |
| Right Grip | Pick up highlighted item / Pointing pose |
| Left Trigger (hold) | Show the large minimap: twice the size, showing a wider area. With a grenade or mine in the left hand: arm and throw it |
| Left Grip | Pick up highlighted item / Loot corpse / Take a grenade or mine from the hip slot / Use a quick medipatch or battery / Pointing pose |
| Left Thumb (hold) | Run |
| Left Thumb (press while holding the left motion controller close to your left ear) | Calibrate VR view |
| MENU — left hamburger button | Open game menu |
| MENU — left hamburger button (hold 1s) | Toggle MFD (this binding depends on the VR runtime used and can differ). It can conflict with the Virtual Desktop binding (rebind in VR). Use the MFD gesture instead. |

> [!NOTE]
> Player height and the other VR settings are on the **VR** page of the game's Options (title menu or pause menu). They are saved.

### MFD
| Button | Description |
|--------|-------------|
| **Right Trigger** | Select |
| **Right Grip** | Open MFD context menu |
| **Right Stick Up / Down** | Scroll: zoom the map on the Map tab, scroll the list on the Media tab |
| **Left Grip** | Take all loot (when looting enemies/bodies/containers) |
| **X** | Exit / Back |
| **Left Trigger (hold)** | Show item description |

### Cyberspace
| Button | Description |
|--------|-------------|
| **Left Stick** | Fly. Forward flies where you look |
| **Right Stick Left / Right** | Turn |
| **Right Stick Up / Down** | Pitch up / down (in steps when **Pitch Snap Turn** is on in the VR options) |
| **A** | Ascend |
| **X** | Descend |
| **Y** | Recall |
| **B** | Decoy |
| **Right Grip** | Roll right |
| **Left Grip** | Roll left |
| **Left Thumb** | Turbo dash |
| **Right Trigger** | Pulser |
| **Left Trigger** | I.C.E. Drill |
| **Right Thumb** | Open Game Menu |

## Limitations
* Mods that modify crosshair, hotbar slots, MFD and other game logic can have negative impact on the plugin and can cause it to break.

## Optional Mods
* Remove red tint:  https://www.nexusmods.com/systemshock2023/mods/33
* Markmon's support mod for Index Knuckles

## Troubleshooting
* My view starts shaking and loosing sync between eyes - This happens to me after level change, player death, or going to Main Menu. Open UEVR overlay and toggle Native Stereo Fix off and on
* My MFD is to wide - You can try to change the game resolution to match 16:9 aspect ratio, set `Window Mode` in game options to `Windowed Fullscreen`, then press Alt+Enter so it no longer takes the whole screen. Lastly, reload a save game.

## Known Bugs
* Wake-up from cryosleep animation not aligned (other animations like climbing ladders are buggy too)
* You can steal from cabinets by physically grabbing items
* Using wire connectors in wire puzzle can be tricky/too sensitive (helper: use right hand)
* You can stand up and see through the level geometry when traversing low tunnels
* You can stick your gun through a door and shoot enemies on the other side
* Some of the two handed weapon poses are not aligned
* Missing parts or reload animations for Railgun(cooldown), Plasma Rifle (plasma core ammo)
* Sparq weapon - mode dial is not pointing at correct energy power setting (the lights work ok though)
* It's hard to open the X + shaped glass doors using hands - hold grip button and touch the corner outside of circular button area or point the laser at it and use interact button. You can also use the Access Card to interact with these doors (as suggested by Bloodshot12)  
<img width="308" height="298" alt="image" src="https://github.com/user-attachments/assets/9c9e2d65-d847-4f3f-b292-175cc5bbfed1" />


### Widescreen monitors
* My MFD is to wide - You can try to change the game resolution to match 16:9 aspect ratio, set `Window Mode` in game options to `Windowed Fullscreen`, then press Alt+Enter so it no longer takes the whole screen. Lastly, reload a save game.

## Credits
Many thanks to praydog, creator of UEVR, members of the modding community and content creators for covering this mod.
