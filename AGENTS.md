# AGENTS.md

This file provides guidance to OpenAI Codex when working with code in this repository. It is kept byte-identical to [CLAUDE.md](CLAUDE.md) apart from this paragraph and the framework link below — nothing enforces that, so update both together.

## What This Is

FRIK (Fallout 4 VR Body) is a Fallout 4 VR mod that adds full-body IK, weapon repositioning, an in-VR Pipboy, and hand-pose / finger control. It builds as an F4SE plugin DLL (`FRIK.dll`).

The project is built on top of [FO4-CommonFramework](external/FO4-CommonFramework/CLAUDE.md), which is included as a git submodule and provides the plugin lifecycle (`ModBase`), config base (`ConfigBase`), VR controller input (`input`), VR UI panels (`vrui`), and game/skeleton helpers (`game`) on [FO4-CommonLib](external/FO4-CommonFramework/external/FO4-CommonLib/README.md), which holds every game address FRIK calls and hooks (`RE::VRHookSites`). Reading the framework's `CLAUDE.md` is the fastest way to understand the namespaces (`f4cf::`, `f4cf::game`, `f4cf::input`, `f4cf::vrui`, `f4cf::common`) and the `ModBase` lifecycle hooks.

## Build

**Prerequisites:**
- `VCPKG_ROOT` environment variable must point to a vcpkg installation
- Visual Studio 2022 (v143) or 2026 (v145), x64
- CMake 4.2+
- Init submodules: `git submodule update --init --recursive`

**Generate solution:**
```
cmake --preset default        # uses vs2026 by default
```
For local development, copy `CMakeUserPresets.json.template` → `CMakeUserPresets.json` and set:
- `POST_BUILD_COPY_PLUGIN: true` and `COPY_PLUGIN_BASE_PATH` to your MO2 mod folder(s) (semicolon-separated for multiple) — this auto-copies `FRIK.dll` + `.pdb` to `<path>/F4SE/Plugins/` after every build, and `data/mod`'s changed files to `<path>/`, and the texts of `data/strings/` to `<path>/Interface/Translations/`, on every build, even when the DLL is up to date (the framework's `f4cf_copy_to_game`).
- `COPY_PLUGIN_CONFIGURATIONS` to limit that copy to some build configurations: `all` (default) or a `;` list such as `Release` or `Debug;RelWithDebInfo` (case-insensitive, unknown names fail at configure). Resolved per configuration with `$<CONFIG:...>` in the framework's `cmake/copy-to-game.cmake`, so it holds for build presets, `cmake --build` and the VS IDE alike. Set it to `Release;Tracy` to keep a debugging build from landing on a test rig.
- `F4VR_COMMON_FRAMEWORK_PATH` to point to a sibling checkout of FO4-CommonFramework if you want to develop against it instead of the submodule.

**Build (and ALWAYS check the output before reporting done):**
```
cmake --build build --config Release 2>&1 | tee build_output.txt
```
Then read `build_output.txt`. The solution is multi-config, so without `--config Release` you get a Debug build, which is copied to the mod folder only if `COPY_PLUGIN_CONFIGURATIONS` includes Debug. A normal build does not package: build the `package_mod` target (`cmake --build build --config Release --target package_mod`, or a build preset with `"targets": ["package_mod"]`) to build the plugin if needed and write a versioned `.7z` to `build/package/`. A non-Release package has the configuration in its file name.

The `Tracy` configuration (build preset `tracy`, or `custom-tracy` from the user template) is the Release build plus the Tracy profiler client, copied to the mod folder like any other build. The framework adds it; anything `CMakeLists.txt` gives Release only it gives `$<CONFIG:Release,Tracy>`. See the framework's [perf README](external/FO4-CommonFramework/src/core/perf/README.md#tracy).

**Tests:** `ctest --test-dir build -C Release` after a build runs the Catch2 unit tests, which need no game: FRIK's own in [tests/](tests/) and the framework's in its `tests/`, which FRIK turns on (`F4CF_BUILD_TESTS`) so a normal build builds both. `-DFRIK_BUILD_TESTS=OFF` drops both. A test of framework code belongs in the framework. FRIK's are built of the framework's test pieces ([mod-tests.md](external/FO4-CommonFramework/docs/mod-tests.md)) as two executables: `FRIK_tests` compiles plain-std sources by themselves (the first choice: keep pure logic in such files), and `FRIK_linked_tests` (`tests/linked/`) links FRIK's sources with the framework and CommonLibF4, with no game in the process. Test files sit in a folder per `src/` area (`tests/weapon-position/`, `tests/linked/`), which starts each CTest name (`weapon-position: Grip mode: ...`); a file is named `*Tests.cpp`, unique across folders, and its tests `"Subject: ..."`. `tests/linked/TextsTests.cpp` checks FRIK's texts (see Texts below).

## Architecture

### Entry point and global

[src/FRIK.cpp](src/FRIK.cpp) defines `F4SEPlugin_Query`/`F4SEPlugin_Load`, which delegate to `f4cf::g_mod`. The mod itself is the `frik::FRIK` class in [src/FRIK.h](src/FRIK.h), instantiated as the global singleton `frik::g_frik`. It extends `f4cf::ModBase` and overrides:
- `onModLoaded` — installs game hooks via `frik::hook::patchAll()` / `hookMain()` ([src/GameHooks.h](src/GameHooks.h))
- `onGameLoaded` — registers Papyrus natives, detects Fallout London VR / BetterScopesVR, adds embedded flashlight keyword
- `onGameSessionLoaded` — fires on new game and every save load; releases skeleton and reconfigures game INI vars
- `onFrameUpdate` — drives the per-frame update of every subsystem

`FRIK` owns the lifetimes of `Skeleton`, `Pipboy`, `PipboyConfigMode`, and `WeaponPositionAdjuster` as `unique_ptr`s; every other holder keeps them as raw non-owning observers. They are created lazily in `initSkeleton()` once the game's player + camera + bone-tree nodes are all available (`isGameReadyForSkeletonInitialization`), and destroyed/recreated on power-armor change, root-node release, or loading-screen transitions (`releaseSkeleton`). `Skeleton::create()` returns `nullptr` rather than a half-built skeleton, and `releaseSkeleton()` destroys the dependents before the skeleton they observe and clears every external-mod registration.

### Frame update flow (every frame)

`FRIK::onFrameUpdate()` runs in this order — order matters because later subsystems read state set by earlier ones:
1. Validate root node and power-armor state (rebuild skeleton if either changed; a power-armor change must hold for 3 consecutive frames, since the game reports transient states)
2. `Skeleton::onFrameUpdate` — IK, body posture, walking, hand pose ([src/skeleton/Skeleton.cpp](src/skeleton/Skeleton.cpp))
3. `BoneSpheresHandler::onFrameUpdate` — interaction-sphere collision/events
4. `PlayerControlsHandler::onFrameUpdate` — enable/disable player movement based on UI state
5. `WeaponPositionAdjuster::onFrameUpdate` — weapon offsets, offhand grip, reposition mode
6. `Pipboy::onFrameUpdate` — wrist Pipboy logic, finger interaction, flashlight
7. `vrui::uiManager().onFrameUpdate` — VR UI widgets. FRIK calls it here, so the framework skips its own call after `onFrameUpdate`; in a frame with no skeleton the framework's call runs. The framework finds the pressing fingertip, and points the hand through the handler FRIK sets in `onGameLoaded` (`setHandPointingHandler` → `HandPose::setForceHandPointingPose`)
8. `MainConfigMode` + `PipboyConfigMode` — config UI rendering
9. `updateWorldFinal` — three engine-level scene-graph updates (`BSFadeNode::MergeWorldBounds`, `BSFlattenedBoneTree::UpdateBoneArray`, `BSFadeNode::UpdateGeomArray`) needed for cull geometry, finger position, and Pipboy interaction to work correctly

`FRIK::smoothMovement` is invoked from a separate hook (not from `onFrameUpdate`).

**Frame phases.** External mods run at fixed points of this sequence through `FramePhase` callbacks (`src/FramePhaseRegistry.h`, registry `g_framePhases` in `ApiCore.cpp`, invoked via `api::core::invokeFramePhase`): `NativeGraphOutput` fires from the detour at 0xF2F0A0 (`GameHooks.cpp`, earlier in the game frame), `BodyPlaced`/`LegsSolved`/`BeforeArmSolve`/`AfterArmSolve`/`AfterHandPose` from `Skeleton::onFrameUpdate`, `AfterWeaponPosition`/`BeforeWorldFinal`/`AfterWorldFinal` from `FRIK::onFrameUpdateInner`, and `FrameBegin`/`FrameEnd` from `FRIK::onFrameUpdate` around it, every frame, with or without a skeleton. Tracked hands are refreshed (`updateHandTarget`) before `BeforeArmSolve`, so a hand transform published there is solved in the same frame. `broadcastScopeEvents` runs before step 1. Each callback is timed as a perf site labelled `Phase:tag` (`AfterArmSolve:ROCK`), under the site open when its phase runs.

**Timing.** Every step of the frame is an [`f4cf::perf`](external/FO4-CommonFramework/src/core/perf/README.md) site, nested by where it runs. Read them with the devbench `frik` tool's `perf` action (`format: "text"` for a table), or without devbench through `[Debug] aDumpDataOnce`: `perf_reset` starts a window, `perf` logs the table to `FRIK.log`. Give new per-frame code `F4CF_PERF_FUNCTION()` or `F4CF_PERF_SCOPE("label")`. Code the engine calls outside FRIK's frame shows as a root of its own on the game thread: the `NativeGraphOutput` phase, and `Skeleton::repairEngineArmPlacementForCarry` (twice a frame while a left carry needs it). `hookUpdate1stPersonArm` itself has no site, since it has to stay a tail call. In the `Tracy` build every site is also a Tracy zone, so the Tracy viewer shows the same steps on a timeline, frame by frame and thread by thread, with FRIK's devbench events as messages.

### Subsystem map

| Subsystem | Location | Responsibility |
|-----------|----------|----------------|
| Skeleton/IK | [src/skeleton/](src/skeleton/) | Body IK, leg walking, head/neck posture, arm solver, fingers via `HandPose`, visual weapon recoil via `WeaponHandRecoil` |
| Hand pose | [src/skeleton/HandPose.cpp](src/skeleton/HandPose.cpp), [HandPoseData.cpp](src/skeleton/HandPoseData.cpp), [HandPoseMath.cpp](src/skeleton/HandPoseMath.cpp) | Tagged hand-pose override stack with priority; supports Dynamic, Override, and PrimaryWeaponPose sources. `HandPoseMath` is the pure pose geometry (authored data → bone transforms, mirroring) and never touches the live skeleton, so the API can resolve poses before one exists |
| Pipboy | [src/pipboy/](src/pipboy/) | Wrist & holo Pipboy, physical (finger-touch) interaction, flashlight |
| Weapon positioning | [src/weapon-position/](src/weapon-position/) | Per-weapon offsets, offhand-grip two-handed mode, in-game reposition tool |
| Smooth movement | [src/smooth-movement/](src/smooth-movement/) | Reduce VR motion sickness on locomotion |
| Config UI | [src/config-mode/](src/config-mode/) | In-VR config menus (`MainConfigMode`, `PipboyConfigMode`, `BodyAdjustmentSubConfigMode`) |
| Public API | [src/api/](src/api/) | Two C ABI majors (`FRIKApi` v1.\*, `FRIKApiV2`) over a shared `ApiCore`, loaded by other mods via `GetProcAddress` |
| External mod state | [src/ExternalAuthority.h](src/ExternalAuthority.h), [src/TagBlockSet.h](src/TagBlockSet.h) | Weapon node ownership, weapon pose blocks, tagged hand world transforms, external off-hand grips, weapon node parent-hand requests; `TagBlockSet` is the shared "blocked while any tag holds it" registry |
| Papyrus API | [src/PapyrusApi.h](src/PapyrusApi.h) | Native functions for in-game scripts |
| devbench tool | [src/devbench/](src/devbench/) | FRIK's part of the `frik` devbench tool, which the framework registers (`f4cf::devbench`): its state (a table of flags, `FrikDevBench.cpp`) with a `frik.<group>.<flag>` event per stable change, the skeleton ready/destroying events, and the `probe` action exercising the API from inside FRIK. Inside `namespace frik`, `devbench::` means `frik::devbench`; the framework's is `f4cf::devbench::` |

### Config

[src/Config.h](src/Config.h) / [src/Config.cpp](src/Config.cpp) extends `f4cf::ConfigBase`. Files live under `%USERPROFILE%\Documents\My Games\Fallout4VR\FRIK_Config\`:
- `FRIK.toml` — main settings (also embedded as RCDATA `IDR_FRIK_CONFIG` from `data/config/FRIK.toml`, extracted on first run). `Config::loadConfigInternal` reads each value as `config[section][key].value_or(default)`; the in-game configs keep their changes through `Config::saveMainValues` (the body adjustment's Save through `saveBodyAdjustment`), which hands them to Mods Config FO4 VR's menu as pending edits while an adjustment was opened from its page there (`Config::setEditingForModsConfig`), and otherwise writes them to the file and has the menu read FRIK's values again. FRIK sets a value in memory before it hands it over: the menu's preview of a handed-over value only records the override, without reloading the config. A value the menu refuses, as one past the end of its slider, is put back to the last one it took, so an adjustment stops at the slider's end; it is never written to the file instead. A player's `FRIK.ini` from before the move to TOML is imported by the framework on the first run, as version 0 of the TOML updated to the shipped version, and kept as `FRIK_backup_v<N>.ini`. Bump `[Debug] iVersion` when the shipped file changes; a value that changes type or name is moved in `updateConfigToLatestVersionCustom`, where FRIK moves an imported `FRIK.ini`'s three legacy grip flags (version 0) to `iTwoHandedGripMode`
- `FRIK_FOLVR.toml` — Fallout London VR settings. `Config::reloadForFalloutLondonVR()` **switches** the config to this file (`ConfigBase::switchConfigFile`); it is not merged over `FRIK.toml`, so any key absent from it falls back to the hardcoded default in `Config.cpp`, not to the user's `FRIK.toml` value. The file is not shipped in `data/` and is not an embedded resource: a first run creates it from FRIK's embedded default, or imports a `FRIK_FOLVR.ini` beside it
- `Mesh_Hide/face.ini`, `skins.ini`, `slots.ini` — geometry hide lists
- `Pipboy_Offsets/*.json` — per-Pipboy-style world offsets
- `Weapons_Offsets/*.json` — per-weapon offsets, by mode (`WeaponOffsetsMode`: Weapon / PrimaryHand / OffHand / Throwable / BackOfHandUI) with `_PA` and `_left` suffix variants

`g_config.fEqual()` and friends — see "Conventions" below for float comparisons. The base class auto-reloads on file change via the file watcher.

### Texts

Every text the player sees is translatable, through the framework's `common::Texts` ([common README](external/FO4-CommonFramework/src/core/common/README.md#a-mods-texts), [translations.md](external/FO4-CommonFramework/docs/translations.md)):
- [data/strings/FRIK_en.txt](data/strings/FRIK_en.txt) is the English: one `$key<TAB>text` a line, `{}` a value, `\n` a line break. Beside it, `FRIK_<language>.txt` per language (11, machine-translated). The build and the package write them into `Interface\Translations\`, the English followed by the framework's `f4cf.` keys; `FRIK::onGameLoaded` loads them in the game's language, or in Mods Config's menu language, which the framework follows.
- Keys start with `frikText.`: F4SE loads a UTF-16 `FRIK_<language>.txt` into the game's shared table for `FRIK.esp`, and `frik.` is taken by FRIK's hand pose and API tags, which the texts test would read as keys. Then the area: `main.` / `body.` / `pipboy.` / `weapon.` / `common.` / `footer.` / `selfie.` for the in-VR configs (capitals, short button lines), `notify.` for HUD messages, `config.` for the Mods Config page (a setting is `config.<its TOML key>`, with `.help` and `.<option>`; a label several rows share is `config.label.*`).
- Code shows a text with `common::text("frikText...")` / `common::formatText(...)`, the key written whole as a literal so the test sees it. The config spec and the quick launch entry use `$frikText.config.*` tokens, which Mods Config resolves from the same files. Spaces around a footer label stay in the code, not the file.
- `tests/linked/TextsTests.cpp` fails on an English key no code or spec shows, a key shown that the English lacks, and a translation missing a key, a `{}`, a `\n` or a tag. So a new text goes in `FRIK_en.txt` and in every translation, translated there too ([docs/translating.md](docs/translating.md) is the translators' guide).

### Public C API for other mods

FRIK publishes **two independent C ABI majors**. All are exported with `__declspec(dllexport)` — `DLLEXPORT` ([src/PCH.h](src/PCH.h)) and `FRIK_API` ([src/api/FRIKApiV2.h](src/api/FRIKApiV2.h)). [src/exports.def](src/exports.def) lists only `F4SEPlugin_Query`/`F4SEPlugin_Load` and is **not referenced by the build**. Other mods copy one header into their project as-is, call `initialize()`, and use `inst->...`. All majors sit on the same internal state, so clients of different majors arbitrate with each other by tag.

| Major | Header | Exports | Versioning rule |
|-------|--------|---------|-----------------|
| v1.\* | [src/api/FRIKApi.h](src/api/FRIKApi.h) | `FRIKAPI_GetApi` | Append-only. **Bump `FRIK_API_VERSION` whenever you change the struct layout** — clients check `>=`. Never reshape an existing entry or enum: a shipped client's header cannot gain enumerators, so new pose kinds must fold down to something v1.\* already knows. |
| v2 | [src/api/FRIKApiV2.h](src/api/FRIKApiV2.h) | `FRIKAPI_V2_GetApi`, `FRIKAPI_V2_GetApiStructSize` | Append-only since v2.2. Add entries at the **end** of the table, **bump `FRIK_API_V2_VERSION`**, extend `tableSizeForVersion`, and document the version that introduced each entry. A new major is only for a breaking change. |

Both are thin shims over [src/api/ApiCore.h](src/api/ApiCore.h), which owns the version-agnostic implementation and speaks FRIK's own vocabulary — it never includes a public API header. **Put new shared logic in `ApiCore`, not in a major.** Entries whose signatures mention no version-specific type are literally the same function pointer in both tables; the rest are shims that `static_assert` their enum parity with core.

Cross-mod state that must outlive the skeleton lives in [src/ExternalAuthority.h](src/ExternalAuthority.h) (`g_externalAuthority` — weapon node ownership, weapon pose blocks, tagged hand world transforms, external off-hand grips, weapon node parent-hand requests) and [src/api/RecoilControllerRuntime.h](src/api/RecoilControllerRuntime.h) (recoil controllers, which stay in the API layer because they hold C ABI callbacks). Tagged hand-pose overrides stay in `HandPose`, since FRIK pushes its own poses onto that same stack. Each registry clears itself from `FRIK::releaseSkeleton`, which then broadcasts `LifecycleEvent::kSkeletonReady` / `kSkeletonDestroying` (F4SE message types 100/101) so clients know to republish. Frame-phase callbacks and scope providers are not tied to the skeleton and survive rebuilds.

Hand poses, hand world transforms, and recoil controllers are all keyed by a string `tag` plus an `int priority`: highest wins, equal priorities break by newest registration, and re-setting a tag keeps its original place in that order.

Public docs are [docs/frik-api-v2.md](docs/frik-api-v2.md) and [docs/frik-api.md](docs/frik-api.md) — update them whenever you change a published table.

For mods that want a button in FRIK's main config menu: they call `registerOpenModSettingButtonToMainConfig`; FRIK dispatches an F4SE message back to them when the button is clicked. Sender name is `F4VRBody` (also exposed as `BETTER_SCOPES_VR_MOD_NAME`/`FRIK_F4SE_MOD_NAME`).

### External mod integrations

- **Scope providers** — `ScopeAuthority` (`src/ScopeAuthority.h`) holds the registered scope provider capabilities and the looking-through-scope state that every scope behaviour keys on (`FRIK::isLookingThroughScope`). **BetterScopesVR** is registered by FRIK as a legacy `PublishesLookingThrough` provider fed by its message type 15; True Scopes registers itself through API v2.2.
- **ROCK (two-handed grips, hand claims)** — publishes hand transforms from a `BeforeArmSolve` frame callback, reports its grips with `setOffHandGripping` (so `FRIK::isOffHandGrippingWeapon` and the Pip-Boy guards honour them), and parents the weapon under the left hand with `setWeaponNodeParentHand` (`FRIK::isWeaponInLeftHand` is what the skeleton, hand pose and recoil key on). While `blockPrimaryWeaponNodeOwnership` is held FRIK leaves the weapon node as the mod set it; the arm update presents FRIK's glue to the game and restores the node, so the hands still follow the controllers.
- **Fallout London VR** — detected via `isFalloutLondonVRModLoaded()`; loads `FRIK_FOLVR.ini` overrides and switches Pipboy to "Attaboy" mode. Can be force-disabled with `ignoreFalloutLondonVR`.
- **Immersive Flashlight VR** — if loaded, FRIK skips its embedded flashlight to avoid conflict.
- **Mods Config FO4 VR** — FRIK's pages in the menu are the config spec [data/mod/ModsConfigFO4/Config/FRIK/spec.json](data/mod/ModsConfigFO4/Config/FRIK/spec.json), its texts `$frikText.config.*` tokens (see Texts). `cmake -P cmake/check-config-spec.cmake` (pre-commit and CI) checks it as the menu reads it, against `data/config/FRIK.toml`, with the texts staged so the tokens resolve. Its settings are `live`: the framework previews each change as a session override of the file FRIK loaded, which the spec's file follows with `pathFromClientState: configFile` (so it edits `FRIK_FOLVR.toml` under Fallout London VR). `FRIK::registerModsConfigEntry` adds FRIK's part of the client: the quick launch entry and the functions of the spec's buttons, which open FRIK's configs at once (the menu calls on the game thread) with the menu minimized until the last of them closes (`restoreModsConfigMenuOnConfigClose`), an adjustment opened from its page handing its changes to the menu with `setPendingValue` so its Save writes them and its Discard takes them back (body adjustment and the Pip-Boy model scale have no Save then: they hand their values over as they change; see Config above), while FRIK's main config, opened from the quick launch entry, saves as it does without Mods Config, and the `pipboyPlacement` state, the game's own Pip-Boy location (FO4-CommonLib's `RE::VRSettings::GetPipboyPlacement`/`SetPipboyPlacement`), which a stepper sets and the wrist-only rows key on.

## Conventions

- **Build verification:** Always build via `cmake --build build 2>&1 | tee build_output.txt` and read `build_output.txt` before reporting a change as done. Don't skip this step.
- **Float comparisons:** Use `common::fEqual()` (from `FO4-CommonFramework`'s `core/common/CommonUtils.h`) instead of `==` / `!= 0.0f` against floats.
- **Code style:** clang-format enforced (LLVM-based, 180-col, 4-space indent, CRLF, pointer-left, namespace indentation). C++23, MSVC `/W4 /WX` (linker), `_UNICODE`, `/permissive-`, all common `/Zc:` conformance flags.
- **PCH:** [src/PCH.h](src/PCH.h) is precompiled — `F4SE/F4SE.h`, `RE/Fallout.h`, `REL/Relocation.h`, `Logger.h`, `Version.h`, and `using namespace f4cf` are implicit in every TU.
- **Logging:** Use `logger::trace/debug/info/warn/error` (spdlog wrappers). `logger::sample(ms, ...)` rate-limits noisy logs to once per `ms`.
- **No in-source builds:** CMake hard-fails if you try.
- **Player-visible text:** never a string literal in the code or the config spec: a `frikText.` key of `data/strings/FRIK_en.txt` (see Texts). Log messages stay English literals.
