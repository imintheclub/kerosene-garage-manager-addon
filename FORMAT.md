# Rare Rides vehicle formats v1 and v2

Each `.rrcar` is a UTF-8 JSON object. [SeedVehicle.rrcar](resources/SeedVehicle.rrcar) is a complete example of a record with partial slot information. The addon never reads or writes `vehicles_saved.ini`. No external car library or sidecar is required.

| Field | Meaning |
|---|---|
| `formatVersion` | Integer 1 for solo vehicles or 2 for combinations. Unsupported versions are skipped. |
| `id` | Hyphenated GUID. Save and Copy allocate a new ID. Rename, Update and Move preserve it. |
| `name` | Custom vehicle name. Used for new filenames. The browser reads this field even if Explorer changed the filename. |
| `model`, `display` | Internal model code and optional display label. If the build catalog has no name, the fixed-width model key is the fallback. |
| `modelKey` | Nonzero unsigned 64-bit hash as a string with `0x` followed by exactly 16 hex digits. |
| `gameBuild` | Numeric source build. Only 1794606036 can currently be captured, spawned, applied or updated. |
| `created`, `modified` | UTC Unix milliseconds. Renaming and updating change modification time. Moving and starring preserve it. |
| `favorite` | Boolean on the original file. Records stored directly in Favorites always appear there. |
| `complete` | Whether capture obtained the kit, slot list, slot values and fitted parts. This measures observations, not visual fidelity. |
| `rig` | Required for v2 only. The first record is the trailer followed by up to 16 cargo vehicles. Each uses v1 fields plus a six-number `pose` array with local XYZ in meters and relative Euler angles in radians. The trailer references the towing vehicle and cargo references the trailer. Children can have zero parts. No nesting. |
| `partCount` | Count of nonzero slot values plus distinct loose parts. Checked on full load. |
| `kit`, `preset` | Fixed-width 32-bit hashes. Zero means unknown or no recorded preset. |
| `slots` | Optional object of slot hash to part hash. The absence of a slot means leave it unspecified. An explicit `"0x00000000"` requests removal of a live item from that slot. |
| `looseParts` | Ordered array of additional, distinct nonzero part hashes, excluding parts already in slots. |
| `metadata` | Optional JSON object preserved through management operations. Store precise identifiers as strings. |

All 32-bit hashes have the prefix `0x` and eight hex digits. Never store model keys as floating point numbers. A partial record can omit `slots` entirely or describe only known slots. Complete records require a nonzero kit and a nonempty map. No damage state, dirt level, screenshots or live game pointers are stored. Capture filters the Dirt and Damage Scale slots and known catalog IDs for those fields.

## Files and recovery

The data directory is `%LOCALAPPDATA%\RareRides`. It contains the authoritative `Garage` tree and a sibling `Recycle` created on first deletion. A car can live at the root or in one or two real directory levels. The protected first-level Favorites directory is also a view of flagged records elsewhere. It never copies them. The root's hidden initialization marker belongs with the collection. A new empty garage is seeded once. A populated tree brought in from Explorer is adopted without adding the sample.

A folder may contain identically named cars only if they are in different subfolders. Names are compared case-insensitively with invariant Windows Unicode mapping. Names must be valid Windows path components of at most 128 UTF-16 units. Control characters, separators, reserved device names and trailing spaces or dots are refused. Menu labels are limited by Kerosene to 96 characters. Prefer short names. Use **Copy To** to create independent IDs. Copying a file in Explorer preserves its original ID and favorite flag. The browser distinguishes files by their actual paths.

The memory index is disposable. Scanning reads the header first and avoids decoding the normal slot and loose-part payload. Reordered JSON can require reading the full object. A damaged body with an intact header may still appear in the browser. The full record must validate before any vehicle operation or rewrite. Repair unreadable files in Explorer or restore a backup, then refresh. Unknown versions, links, unsafe names and folders beyond depth two are skipped. A folder containing unexpected files or subfolders is protected from bulk relocation or recycling until inspected.

The file size ceiling is 1 MiB per record. The current reader supplies up to 512 slots and 1,024 fitted parts. The record bounds reflect these capacities. There is no collection-size quota. The build-specific reader is not needed to search, sort, browse, organize or rebuild the index.

Writes validate the encoded record, use a unique sibling staging file, flush it and commit with a same-volume move. Replacement checks the selected record's identity, size and timestamp. Keep Explorer changes separate from in-game edits and refresh after external changes. Rename moves the original without overwriting another path, then commits the changed name, attempting to move the original back if the write fails. A crash in between can leave the original JSON at its new path. Uncommitted `.tmp` files are ignored when browsing. Recycle moves the original file or directory into a unique timestamped recovery folder. Nothing automatically empties Recycle.

## Bundled Comet

The only source vehicles examined for the seed were entries 19 and 152. Entry 19 supplied all 174 base parts. It lacked a slot map and had zero kit and preset fields. The catalog identifies `0x58B554BC` as Dirt 13, so the seed keeps 173 base items as loose parts. No other base item had a catalog label identifying a competing body kit. Some base items have no label. Their compatibility remains a visual check.

The donor and the build catalog agree on `cometretro`, key `0xD13C87879EDBAE35`, kit `0x2F249BB7`. Only slot `0x9BBFB64C` and part `0x6840FEC1` (Body Kit Widearch 1) were transferred. This makes 174 requested parts in total. The preset stays zero. No other donor parts, empty slots, paint, plate metadata, garage names or source paths were imported. The one-time extraction is absent from the runtime and build scripts.
