# Rare Rides 2.3.0 verification

The compiled addon passed the simulated host and garage tests. A quick save with one attached vehicle and one loose vehicle reloaded from disk with both vehicles and the trailer. The simulation excluded a nearby car, rejected an invalid position, restored with the toggle off, kept the prior combination after a failed hitch and replaced it after a successful solo spawn. The storage tests passed with 10,000 records. The hard-link check was unavailable.

## Trailer checks in Darner

1. Check the log for 2.3.0. On level ground, hitch a compatible trailer and load a vehicle. Park another car beside it.
2. Save under separate names with **Save Trailer and Cargo** off and on. Expect **Vehicle only** and then a trailer with one cargo vehicle. Check quick save as well.
3. Restart and verify the setting persisted. Turn it off and spawn the combination in an open area. Check the hitch, cargo orientation, paint, steering through a turn and the absence of the parked car. Verify the solo save spawns alone.
4. Repeat with an empty trailer and multiple loads. Check that a failed connection leaves the original setup intact.

# Historical 2.0.1 verification

## Live checks still needed

1. Start Darner in offline free roam. In `%LOCALAPPDATA%\darner\mods\ViceHook.log` check for `local.rare-rides 2.0.1` and four pages. Check that Steal and Remove Trackers retained your choices. Manage Mode starts off.
2. In an open area, select **Garage Manager → Favorites → BRG Comet '88 Widebody**. Check driver entry, clean bodywork, green paint, wide arches, wheels, splitter and trim. Compare against the original visually. Check **Last Result** for gaps.
3. Save a spare modified vehicle with a distinctive paint, wheels and one empty slot. Spawn it from a search result. Confirm the search and selection remain. Change a part, then use **Apply to Current Vehicle** on the same model. Check the restored part, the empty slot, and tracker behavior after 5.5 seconds.
4. Star, rename, move and copy a test build. Update the original and check Favorites follows it. Recycle the copy, refresh and restart. Confirm persistence and check recovery in Explorer.
5. Try consecutive spawns with replacement on and off. Verify an unrelated car survives. Check Vehicle Presets, normal entry assistance, lock cleanup, Take Driver Seat and traffic mode. Compare new tick warnings with the baseline under similar traffic.
6. With replacement on, spawn a build that previously reported one unverified part. After the new driver seat is confirmed, check the prior empty vehicle disappears. In a spare stopped street car with no passengers, test **Garage Manager → Delete Current Vehicle**. Cancel once, then confirm. Verify the player exits, only that car is removed and saved builds are unchanged.

No game was launched during development. All new behavior below was verified with isolated files, simulated natives or a test host. The physical fit, rendering, collision probes, controller text entry, real streaming latency and in-game frame times remain unverified.

## Local compatibility evidence

- The installed ViceHook log from December 25 identified release 0.29.2, Xbox Series build 1794606036 running as Darner, Kerosene 0.14.5-alpha and the previous Rare Rides 1.3.0. The installed Kerosene binary matched the customized checkout's build by SHA-256. Settings reported 128 items per page, 32 pages, 64 live spawns, eight pending jobs and a 5 ms slow-callback threshold.
- The installed ViceHook DLL exports the four part functions. Its log at 22:00:21 showed the part list, and the Kerosene log at 22:00:31 showed 191 items before the successful `0x9BBFB64C` change through ViceHook's add. The available log does not independently prove that removal or fit classification succeeds on this installation.
- ABI 1.2 is the first version exposing supported spawning and model-key lookup. The addon uses no private menu structures, hotkeys or 1.3-only runtime calls. It exports the optional manifest, info, initialization and shutdown. The old preference names stay on **Rare Rides**. Only the new **Garage Options** replacement toggle adds a persisted key.
- Version 2.0.1 SHA-256 is `0429499A9E8941684D1EC92A425800E0B65EAAC425D0A3909AB733F8DBA96364`. The verified 2.0.0 backup has SHA-256 `45EE0AAE7A322D5F9A120EF962DFF21D030009E6390A916F289171375FD322D2`.
- The December 26 log showed an unverified loose part blocking cleanup on 2.0.0. The simulation now reproduces that case and verifies removal after driver entry. Tests also cover ownership refusal, transient and persistent deletion errors, explicit cleanup of owned and ordinary vehicles, changed models, switching vehicles, timeouts, movement, passenger arrival and cancellation.

## Measured results

The old log recorded 217 Rare Rides tick warnings during the session. Warnings are rate-limited and do not identify the slow feature. The comparison below instruments calls to the simulated native dispatcher. It is not a GPU or frame-rate measurement.

| 600 ticks at simulated 60 Hz | 1.3.0 | 2.0.0 |
|---|---:|---:|
| Seated, unrelated Kerosene menu open, native calls | 8,421 | 4,200 |
| Same test, build-specific reader inspections | 26 | 0 |
| Walking, 90 vehicles, native calls | 15,116 | 14,273 |
| Walking, peak native calls in one tick | 182 | 86 |
| Walking, vehicle enumerations | 32 | 32 |

The main tick shares the player and vehicle lookup. A drawn live preset row requests refresh on the next tick, with an explicit Refresh action for rescans. Tracker checks retain all six original sample times and prefer a successful public parts list. Entry scans slice 16 candidates at most with a 1.2 ms time check between candidates. The immediate entry target remains independent of pool scanning. Traffic uses squared distances, admits candidates in batches of 48 and validates the retained shortlist every frame. Newly encountered cars can take several frames to reach the shortlist in dense areas. The collision requests still run each frame in both directions for the nearest 16 eligible pairs.

| Synthetic workload, 2.0.1 test run | Result |
|---|---:|
| Index 10,000 files of 3,572 bytes each | 1,905.41 ms |
| Open indexed folder and sort 10,000 names | 4.83 ms |
| Search matching all 10,000 names and sort | 3.61 ms |
| Cached page selection, mean of 2,500 | 0.0078 ms |
| 1,000 simulated menu rebuilds with 40 cars and 40 folders | 24.20 ms total |
| Peak rows across stress tests, including 500 preset choices | 103 per page |
| Addon menus | 4 |

These are local wall-clock measurements after writing synthetic files. The OS file cache can affect scanning. The storage benchmark measures index work and page copies. The menu test measures callbacks into a test double. Neither includes Kerosene drawing or the wait for a worker completion on the following game tick. Browsing has no model streaming. A Windows thread-pool callback handles indexing, mutations and selected-record reads. There is no file poll or periodic scan. The binary test observed no menu growth over 10,000 idle ticks per start.

## Tests and maintenance

Run `.\build.cmd test` with the bundled dependencies and tools described in the [README](README.md). All test data is generated beneath `build` in unique temporary directories. Test executables use simulated interfaces or a process-local data override.

- **Passed** — the [binary smoke test](tests/BinarySmoke.cpp) loaded the actual release ASI with an inert test DLL missing every optional part export. It checked build refusal, the shorter ABI table, persisted keys, two starts, seed deletion, idle ticks and shutdown.
- **Passed** — [feature tests](tests.cpp) and [integration tests](tests/Integration.h) exercised preset selection and filtering, delayed trackers, entry and lock restoration, seat assistance, driver-only traffic, page limits, stale callbacks, search, rename, copy, Favorites, save, update, apply, explicit removal, queue failure, limits, occupied spawn space, partial restoration, passenger protection, seat verification and cancellation on shutdown.
- **Passed** — [storage tests](tests/StorageTests.cpp) covered schema round trips, missing and empty slots, hash widths, seed composition, user removal, invalid names, Unicode, depth, collisions, moves, folder counts, malformed payloads, missing and changed files, interrupted and locked writes, recovery, restart, all sort orders and pagination. The sandbox blocks hard-link creation. A separate unrestricted run of the same test executable passed the hard-link check and full benchmark.

The read-only inspection boundary lives in [VehicleReader.h](adapters/VehicleReader.h) and [Capture.h](adapters/Capture.h). The build links [vehmods.cpp](vendor/Kerosene/src/vehmods.cpp) for kit, slot enumeration, explicit empty values and a fallback parts read. This reader verifies build, image layout and Darner entry points. The addon never calls its internal part-writing routines. The garage filesystem, JSON and index modules do not include it. A future build requires validating the SDK, guarded reader, preset array layout and catalog resources before changing the build gate.

Public ViceHook calls are resolved at runtime. A refusal from the fit classifier prevents adding a part. An unknown result allows a same-model attempt, followed by verification. Missing or unsuccessful add/remove calls can fall back to the documented game native IDs used by the local mod shop. Unknown slot data cannot authorize removing a part. Explicit slot changes precede loose additions. The addon allows settling time and one correction pass for displaced slots. Missing parts or unverified slots produce one summary. Damage repair happens before new-spawn restoration so it cannot undo the fitted build.

Kerosene has no public getter for the exact applied preset. Rare Rides remembers its own recent preset requests by full vehicle handle and model. Otherwise it records zero and relies on observed kit, slots and parts. For a different live kit it can use the first safe catalog preset for the requested kit. A matching kit and hashes do not prove a specific livery, every hidden dependency or visual equality. Apply can leave unrelated loose parts in place, especially for a partial source.

The supported spawner runs inside `post_job` and may yield. The addon checks the job generation, full 16-byte handle, player and model before continuing. Automatic replacement uses only `delete_spawned` on the tracked, empty prior vehicle after driver entry. A part verification warning does not block cleanup. Transient errors get up to five attempts. A canceled in-flight host spawn can leave a vehicle in the world. Rare Rides forgets its previous handle on shutdown.

Manual deletion binds confirmation to the player, vehicle, model and request generation. After a normal exit it waits for an empty stationary car. If Kerosene reports the confirmed vehicle is outside the addon's spawn list, only this manual path can use the vehicle and entity deletion natives. Neither path modifies garage records.

The standalone JSON implementation is adapted from the MIT-licensed Kerosene reader and writer. [resources.py](resources.py) derives metadata from the [bundled model and kit catalogs](vendor/Kerosene/data/) and embeds the sanitized seed. The MIT notices are [Kerosene](Kerosene-LICENSE.txt) and [ViceHook](ViceHook-LICENSE.txt).
