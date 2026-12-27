# Rare Rides 2.3.0 for Darner

Open **Kerosene → Addons → Rare Rides → Garage Manager** in offline story mode. The addon targets Xbox Series 1.0.2.1, build 1794606036. It uses the Kerosene 1.2 addon API with the installed customized Kerosene 0.14.5-alpha and ViceHook 0.29.2. All controls live in Kerosene.

## Garage Manager

**Garage Options → Save Trailer and Cargo** defaults to off. Turn it on before a named save, quick save or update to include the hitched trailer and up to 16 cargo vehicles. Park on level ground and check the cargo count. Vehicles directly attached to the trailer qualify. Loose vehicles must touch it with their center above it and within 1.55 m of its centerline. This estimate can miss loose loads or include a touching vehicle. A missing hitch gives a solo save. Updating with the option off replaces the entire saved combination with the towing vehicle alone.

Spawn restores the saved combination even when the option is off. Leave room alongside you. Cargo is secured to the trailer on restore, including loose loads. Apply to Current Vehicle only changes the towing vehicle. Each member uses a Kerosene spawn slot. Trailer support is experimental and needs in-game verification.


With the menu closed, press **R3 + D-pad Left** together in a vehicle to save a new copy in the garage root. The file uses the vehicle display name and adds (2), (3) and so on for duplicates. A partial capture is labeled in the notification. Change the shortcut under **Garage Options** or **Settings > Hotkeys > Addon Hotkeys > Save Car to Garage Root** on Kerosene API 1.3 or later.

- **Save Current Vehicle** captures the occupied vehicle at the moment you select it. Edit **Vehicle Name** or keep the suggested display name, then choose **Save**. Name collisions in the same folder require confirmation. A partial capture needs a new name and confirmation. If no parts can be read, saving stops.
- **Delete Current Vehicle** removes the car you are driving from the world. Stop, make sure there are no passengers, select the action and confirm the model. Rare Rides asks you to exit automatically and waits for the vehicle to be empty. You can use this on a leftover spawn or a street car. Avoid vehicles needed by a mission. Saved garage builds are unaffected.
- **Browse** by choosing a folder. **Parent Folder** goes up a level. Choose a car to spawn it and enter the driver seat. Stay in open space while the build settles. The browser keeps its page and search. Check **Last Result** for failures or incomplete restoration.
- **Search** matches a substring of a custom name, model code or display name. After entering text, **Search In** selects the entire garage, the current folder or the current folder and its descendants. Results show the original folder in their descriptions. **Clear Search** returns to browsing.
- **Manage Mode** starts off each session. Turn it on to open vehicle or folder actions. **Back to Garage**, **Parent Folder** and **Cancel** navigate the reusable views. Kerosene's own Back button leaves the physical menu. Keyboard and controller use Kerosene's usual navigation and text prompt.
- **Update Saved Vehicle** replaces the selected record with the occupied car after confirmation. It keeps the name, creation date, ID and favorite state. **Save As** captures the occupied car under another name in the browsed folder. **Copy To** duplicates a saved build in a different folder with a new ID. **Move To** preserves identity.
- **Apply to Current Vehicle** changes the occupied vehicle after confirmation and requires the same model. Save its existing customization first. A refused part can leave a partial result. There is no automatic undo.
- **Favorites** shows originals saved directly there and starred vehicles from other folders. Starring edits a flag on the original. Unstarring an original stored directly in Favorites moves it to the root, subject to name collisions. **Delete** recycles the original even when selected from search or Favorites.
- **Garage Options → Replace Previous Spawn** defaults on. Turn it off for photos and collections. After Rare Rides confirms you are driving the new vehicle, it removes its last empty spawn if the model, handle and ownership match. Missing parts on the new car still produce a warning. **Last Result** reports the cleanup outcome separately. Failed spawns, occupied cars and unrelated vehicles are left alone.
- **Garage Options → Refresh Garage** picks up Explorer changes. A session starts with a background scan. Ordinary browsing uses the in-memory index. Folders appear first, then vehicles in pages of 40. Use **Sort By** for name, addition date, modification date or model.

### Where the cars live

The **authoritative vehicle list** is the collection of `.rrcar` files under `%LOCALAPPDATA%\RareRides\Garage`. Paste that path into Explorer to browse it. Old Kerosene INIs, XML cars and import plans are historical records. Personal garages and backups stay outside the repository.

A fresh garage gets **Favorites → BRG Comet '88 Widebody** once. The hidden `.rr-initialized` marker prevents reseeding after edits or deletion. Retain it when moving your collection.

To back up, close Darner and copy the entire `%LOCALAPPDATA%\RareRides` directory, including hidden files. To recover a deletion, locate the file or folder under `%LOCALAPPDATA%\RareRides\Recycle\<time>-<ID>`, move it back to a free location within the two-level depth limit and refresh. Recovery directories are never purged automatically. See [vehicle format and storage](FORMAT.md) for details.

## Existing controls

**Vehicle Presets** shows the current model's entries from Leonida v0.7 (3,879 named presets across 327 models) plus unique live discoveries. **Refresh** scans the fitted kit and keeps earlier discoveries on the same car. Names are as stored, including any abbreviations. The ID distinguishes identical labels. Sit in the driver seat and save your build first. Presets can replace parts and paint. A request message confirms dispatch only.

Each manual preset application also requests the standard Nitrous Boost part. Rare Rides checks the fitted parts for about a second and retries if needed while you remain in the driver seat. Unsupported vehicles can reject the part. This does not enable unlimited nitrous or change saved garage restoration.

**[Bodyless]** marks two Stockade presets and Tempesta Style 16. Choose **Cancel** or **Apply anyway**. These can remove the vehicle body. Automatic garage restoration still skips these IDs.

The compiled catalog needs no Leonida installation. To regenerate versions.inc after building, run python -B import_presets.py with the path to Leonida-v0.7-VODKA.zip, then rebuild. The importer checks the database digest and maps 304 models by shared hashes and 23 by vehicle labels and model order.

**Steal Unstealable Cars** starts off and remembers its saved value. On foot, stand by a slow or stopped vehicle within 4.5 m, pause near the door and use normal entry. Rare Rides also checks the game's entry target and starts the engine after assisted entry. When you move away or disable it, recognized locks on unclaimed cars are restored if unchanged. The two entry permissions have no reliable getters and may persist until despawn. Scripted cars may still refuse.

**Take Driver Seat** is a manual fallback on foot within 6 m of the nearest stopped vehicle. It requests an NPC exit, then tries an empty driver seat for up to four seconds. It never ejects another player.

**Remove Trackers on Entry** starts on. It checks each occupied vehicle through 5.5 seconds, including delayed initialization. Turn it off for missions that require a tracker. With it on, restoration also skips known tracker parts.

**Drive Through Traffic** requires the driver seat and switches off on exit or vehicle change. It requests frame-only collision suppression for up to the 16 nearest shortlisted vehicles within 28 m. Get clear before turning it off.

The existing Steal and tracker preferences retain their exact Kerosene keys. Kerosene's **Save Addon Values** also controls replacement persistence. Manage Mode and traffic mode are session controls.

## Installation and rollback

1. [Build the addon](#build-and-verification) and close Darner. If you are upgrading, back up the existing `RareRides.asi` outside the mods directory.
2. Copy only `build\RareRides.asi` into `%LOCALAPPDATA%\darner\mods`. The seed is embedded. Never install the test DLL under `build\simulation`.
3. Launch Darner and check **Kerosene → Addons → Rare Rides**. If Kerosene saves addon preferences, they live in `%LOCALAPPDATA%\darner\mods\Kerosene\addons\local.rare-rides\values.ini`.

To roll back, close Darner and restore your previous binary. To uninstall, move the active file out of mods. Both operations preserve garage data.

The optional [PowerShell 7 upgrade script](Install.ps1) is specific to the verified 2.2.0 installation. It requires an existing `backup-2.2.0\RareRides.asi` matching the hash in the script. This backup is local. Use `.\Install.ps1` to upgrade that installation or `.\Install.ps1 -Rollback` to restore 2.2.0 while the matching 2.3.0 build remains available.

## Build and verification

Use Visual Studio x64 C++ Build Tools, the Windows SDK and Python 3. From this directory run `.\build.cmd` to build, `.\build.cmd test` for the full suite, or `.\build.cmd test quick` to omit the 10,000-car benchmark. The scripts use the bundled [Kerosene files](vendor/Kerosene/) and project seed to regenerate resources. They do not install the addon or read either live garage.

The bundled files include the locally modified `src\vehmods.cpp`, headers, catalogs and ViceHook SDK from Kerosene 0.14.5-alpha (commit `b7c8893` plus local changes). Keep the supplied [Kerosene](Kerosene-LICENSE.txt) and [ViceHook](ViceHook-LICENSE.txt) notices when distributing the addon.

See [verification and maintenance](VERIFICATION.md) for measurements, compatibility limits and the short live checklist.
