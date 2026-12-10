## v0.80.4

- Translations: FRIK speaks your language. Every text it shows is translatable: the in-VR configs (main, body adjustment, Pip-Boy and weapon adjustment), its HUD messages, and its pages, help lines and quick launch entry in Mods Config FO4 VR. FRIK ships in English, German, French, Spanish, Italian, Polish, Brazilian Portuguese, Russian, Japanese, Korean and Chinese (Simplified and Traditional); every language but English is a machine translation, and corrections are welcome.
- Translations: FRIK uses the game's language, or the menu language picked in Mods Config FO4 VR, and switches as soon as it changes there. A text missing from a translation shows in English.
- Translations: The texts are plain files in `Interface\Translations` (`FRIK_<language>.txt`), so a language can be fixed or added without a new FRIK build. See [Translating FRIK](translating.md).
- Config menu: Another mod's button in FRIK's main config shows that mod's name, since the config panels can't draw the icon it registers.
- Dev: Built on FO4-CommonFramework 0.8, now at `external/FO4-CommonFramework`. A build copies `data/mod` and the texts into the mod folder along with the DLL.
- Dev: Tests check that every text the code and the config spec show is in the English file, that every English text is used, and that each translation has every text with the same placeholders, line breaks and tags. Pre-commit and the CI build check the Mods Config spec against `FRIK.toml`, with its texts resolved.

## v0.80.2

- Config: A setting another mod overrides, as ROCK sets the Pip-Boy button, is marked in Mods Config FO4 VR, with the mod and the value in effect. A change of it is saved, and applies once the override ends.
- API: `setConfigValueOverride`'s `caller` is shown to the player in Mods Config FO4 VR as who overrides the setting.
- API: **FRIK API v2.5**. `isWeaponRepositionModeOpen` tells a mod that owns the weapon when FRIK's weapon adjustment is open, so it can hand the weapon back, and `getWeaponOffset` reads FRIK's offset for a weapon, built-in or saved.

## v0.80.0

- Config: All of FRIK's settings can be changed in the Mods Config FO4 VR menu, previewed live, including controller bindings and the game's Pip-Boy location, with a quick launch entry and buttons that open FRIK's in-game configs.
- Config: `FRIK.toml` replaces `FRIK.ini`. Your `FRIK.ini` (and `FRIK_FOLVR.ini`) is moved into it on the first run and kept as a backup.
- Config: Removed the move of config files from the pre-v0.73 location.
- Config menu: The in-game config screens are rebuilt on the framework's VR UI, with footers showing the bound controls, the height values shown while adjusting body height, and buttons pressed only from their front while you look at them.
- Pip-Boy: Removed the long-press of the primary thumbstick (`kEnterPipboyConfigButton`) that opened the Pip-Boy config. Open it from the main config menu.
- Pip-Boy: Fixed the screen missing after swapping the Pip-Boy model while it is open.
- Pip-Boy: After moving the Pip-Boy off the wrist, the game's model no longer shows in front while it is closed.
- Fallout London VR: The Attaboy grab zone shows the hand icon instead of a sphere.
- Scopes: BetterScopesVR is detected by its F4SE plugin, so the scope integration no longer needs `3dscopes-replacer.esp`.
- API: A config override is owned by the mod that set it.
- API: `setConfigValueOverride` refuses a value of the wrong type; `getConfigValue` returns TOML text (`71.0`, `false`).

## v0.79.2

- Scopes: A new game session forgets what every scope provider published about looking through a scope, keeping the registrations. A provider that missed its own exit edge used to leave FRIK scoped for the rest of the run - damping on the in-scope pair, the Pip-Boy's gesture paths gated, and a mode-1 two-handed grip that could not be let go by moving the hand away - and reloading was the one thing that could not clear it.
- API: Documented that a scope provider owns its own stand-down: the looking-through state is merged across providers, survives skeleton rebuilds, and is never timed out, so a provider that misses its exit edge leaves FRIK scoped until the next session load - the damping pair, the Pip-Boy's gesture paths and grip mode 1's release-by-moving-away all stay in their scoped form. Re-registering the provider resets its published state and is the way back.
- Body: The body node's local and world are written with the same camera value by FRIK and by the player-update hook, instead of FRIK zeroing the local the hook then overwrote.
- Body: The arm no longer drops out for a frame while the elbow's roll is near zero, as when aiming forward: a rounding case in the upper arm's roll gave NaN to every bone from the upper arm down to the hand.
- Body: A recoil kick that pushes the hand target out of reach no longer leaves the arm unsolved for the frame; the arm solves to the target without the kick.
- Papyrus: Bone spheres survive a skeleton rebuild (power armor, load screen): the bone is re-resolved by name instead of keeping a stale pointer, and the debug sphere is re-created.
- Papyrus: `setDynamicCameraHeight` is no longer reset by a skeleton rebuild.
- Config: `bIgnoreFalloutLondonVR` is honoured before the Fallout London INI swap, so ignoring the mod keeps FRIK on its own INI.
- API: `getArmChain` returns `false` when no bone of the chain exists instead of `true` with an empty mask.
- API: `kSkeletonDestroying` is broadcast for every skeleton FRIK created, even one released before its ready event.
- Papyrus: A debug bone sphere a skeleton rebuild left on its bone is taken off when the sphere is drawn again, so `toggleDebugBoneSpheres(false)` and `DestroyBoneSphere` no longer leave one behind.
- Config: `setScale` now does what its comment says: `fVrScale` is applied to the game only when it is true (default true).
- Weapons: Offsets saved or reset in the reposition tool for the rifle version of the Plasma, Pipe, Pipe Bolt-Action, Laser and Institute weapons are stored as that rifle again ("Laser Rifle"), where FRIK loads them from. Since 0.78.2 they were stored under the base name, so a re-saved rifle kept its old position and the save moved the pistol version instead; re-save those rifles once. Resetting a throwable's position now removes its saved offset.
- Weapons: A left-handed player whose weapon has no left-handed offsets gets its right-handed weapon offset mirrored to the left hand instead of none, so switching handedness no longer resets every weapon. The hand-pose offsets still fall back to none.
- Weapons: With hand damping on, the hands and the weapon in them no longer hold still and then step while the controller turns slowly, which made aiming, a red dot most of all, feel locked to points. The rotation smoothing stood still whenever the hand was within about 0.36 degrees of the controller, at any damping strength; it now moves the whole way. The Pip-Boy screen damping, the recoil smoothing and the finger-pose blending had the same hold and are fixed too.
- Pip-Boy: Physical button haptics fire on the hand that touches the Pip-Boy in the right-arm (left-handed) mode.
- Body: The hide pass re-shows only the geometries FRIK hid, instead of every geometry, so another mod's hidden geometry stays hidden.
- Dev: Dead code removed: the commented-out gun reload feature, the unused renderer and patch-offset helpers in the hooks, and a stray log line in smooth movement.
- Dev: The devbench `frik` tool is now the framework's per-mod tool: `action` is required; `health` also reports the framework version, the devbench build and the snapshot's liveness; `perf` resets with `reset: true`; a new `overrides` action lists the session overrides; `state` waits for the first snapshot instead of failing. The tool arms (perf recording, the state snapshot and its events) as soon as devbench is installed, a Tracy viewer connects or `perf_reset` is used, rather than on the first call, so a trace sees every event from the start. FRIK also publishes devbench events: `frik.skeleton.ready` / `frik.skeleton.destroying`, and `frik.<group>.<flag>` whenever a state flag changes and holds for 3 frames.
- Dev: Frame timing moved to the framework's perf sites. Every part of FRIK's frame is timed, nested under where it runs, with its self time and its share of the frame budget, and each frame phase callback by phase and tag, so another mod's cost inside FRIK's frame shows. Each read also carries the frame interval and the VR compositor's GPU time and reprojected frames. Read it with the devbench `frik` tool's `perf` action (`format: "text"` for a table), or without devbench by adding `perf_reset` to `sDumpDataOnceNames` to start a window and `perf` to log the table to FRIK.log.
- Dev: A `Tracy` build configuration (build preset `tracy`): a Release build the [Tracy](https://github.com/wolfpld/tracy) profiler v0.14.1 connects to, showing every timed step of FRIK's frame on a timeline per frame and thread, with the frame interval and the VR compositor's GPU time and reprojection as plots and FRIK's devbench events as messages.

## v0.79.1

- API: Documented when a client may capture a relation from a first-person hand or arm bone. The engine resets those arms to an unplaced pose every frame and FRIK places them back within it, so a capture must happen at or after `AfterArmSolve`, and a client should refuse an implausible one rather than cache it.
- API: **FRIK API v2.4**. Scope providers may register `PlacesScopeWidget`: FRIK then hangs `ScopeParent` under the carrying hand's wand node while another mod carries the weapon in the other hand and moves only the scope camera with the weapon node, because the engine does not draw the scope widget under the first-person skeleton. With True Scopes registering it, the lens renders while the rifle is carried left.
- Scopes: While another mod carries the weapon in the other hand, the engine's own per-frame first-person arm placement no longer crosses the arms (left hand on the right controller and vice versa), so a carried scope sits at the eye instead of at arm's length.
- Scopes: FRIK's own scope camera offset is dropped while another mod owns the weapon node, so the scope view sits where that mod placed the weapon.
- Scopes: Hand damping resumes from the current pose on leaving a scope instead of catching up in one frame.
- Scopes: The scope camera and the scope widget parent follow the weapon while another mod carries it in the other hand, so the scope view and a scope mod's lens no longer stay in the hand that let go.
- Scopes: The looking-through-scope state is kept per provider and merged, so a provider leaving or flipping can no longer strand another provider's published state.
- Dev: The post-build plugin copy runs for Release builds only, so a Debug build can no longer land in the MO2 folder by accident.
- Dev: The devbench `frik` tool gained a `perf` action reporting per-site frame timings, including the Pip-Boy sub-steps, accumulated between resets.
- Body: The elbow keeps a minimum bend at full reach (`fArmElbowMinFlexionDeg`, default 10), so a straight arm no longer makes the elbow spin or shake while aiming.
- Body: A hand brought close to the shoulder bends the elbow to a ceiling (`fArmElbowMaxFlexionDeg`, default 145) and shortens the upper arm smoothly instead of the arm flipping between frames (visible in power armor).
- Body: The elbow twist window never closes (`fArmTwistWindowMinDeg`, default 15) and the elbow heuristics blend smoothly across their switch points (`bArmSmoothBlends`), so the elbow no longer locks in a low-ready or steps when crossing a threshold.
- Body: An out-of-reach hand target now leaves the arm untouched instead of a rotated collarbone on a rest-pose arm, and the 180-degree case of the aim rotation is handled instead of picking a random axis.
- Body: Hand damping and elbow smoothing are frame-rate independent (`bArmFrameRateIndependentSmoothing`), keeping the 90 Hz feel under reprojection instead of doubling the lag.
- Body: Hand damping now starts from the hand's own pose on a fresh skeleton, so after a save load the hands and the weapon are placed correctly on the first frame instead of easing in over ten to twenty-five frames; a mod that places a weapon when FRIK reports the skeleton ready no longer binds against a weapon still in flight (a rifle missing or misplaced until an unequip and re-equip).
- Body: Added shoulder reach and twist-distribution settings (`fArmShoulderReachFraction`, `fArmShoulderDownwardDamp`, `fArmUpperTwistSplit`, `fArmForearmTwistWeight1..3`); the shoulder now reaches a little further at full extension and dips less (defaults 0.15 and 0.4, the old look is 0.08 and 1.0), the rest default to the previous look; the UpperTwist1 bones are now reset every frame like the rest of the arm.
- Dev: Per-step perf sites for the skeleton pass (reset, body, posture, legs, arms, hide/cull, hand pose).

## v0.79

- Scopes: True Scopes support. A scope mod registers as a scope provider and FRIK keeps the body visible and fully posed while looking through the scope.
- Config: Opening the config menu with a missing UI asset now logs an error instead of crashing.
- Scopes: Every scope behavior (body hiding, hand and recoil dampening, Pip-Boy interaction, two-handed grip release) now keys on one looking-through-scope state, published by the scope mod or taken from the vanilla scope menu.
- Scopes: The scope camera now follows the two-handed aim in every case, fixing the scope view drifting off the barrel while gripping with both hands.
- Scopes: Two-handed grip keeps the weapon pivot and primary hand correct while scoped instead of skipping them.
- Config: Added `HideBodyInVanillaScope` to keep the body visible in the vanilla scope view.
- Scopes: Hiding the body in the vanilla scope now culls its geometry instead of collapsing the skeleton root, so bone and hand positions stay valid for other mods while scoped.
- API: **FRIK API v2.2**. The v2 table is append-only from now on; `initialize()` accepts any newer FRIK. Mods built against the v2.1 header must recopy `FRIKApiV2.h` once.
- API: Skeleton lifecycle events carry the skeleton generation, power armor flag and root node; added `getSkeletonGeneration` and `isInPowerArmor`.
- API: Added the scope provider API (`setScopeProvider`, `setLookingThroughScope`) and `kScopeEnter` / `kScopeExit` events, broadcast at the start of FRIK's frame.
- API: **FRIK API v2.3**. Frame phases: a mod registers callbacks at named points of FRIK's frame (`registerFrameCallback`); a hand transform published in `BeforeArmSolve` is solved in the same frame, and one published in `AfterArmSolve` is re-solved before the frame continues; `FrameBegin` and `FrameEnd` run every frame even without a skeleton.
- API: Added `getTrackedHandTransform`, `getBoneWorldTransform` and `getArmChain` so mods read the tracked inputs and solved bones FRIK uses instead of engine nodes.
- API: Added `getHandSolveResult` reporting whether a published hand transform was solved or out of reach, with the rendered wrist.
- Body: The elbow twist smoothing is committed once per frame, so solving an arm twice in a frame (unreachable fallback) no longer double-steps it.
- API: Added `setOffHandGripping` so a mod running its own two-handed grip is honoured by FRIK's grip consumers (Pip-Boy guards, `isOffHandGrippingWeapon`).
- Weapon: The two-handed grip survives the weapon being hidden (Pip-Boy, holster, cell load) and is re-checked when it returns; it only drops on a real weapon change. Fixes #142.
- Weapon: The two-handed grip cone has an exit margin and a range cap, and letting go by button in mode 2 no longer re-grips on the next frame.
- API: Switching which hand the weapon node is parented under keeps the node's world transform, so an externally placed weapon does not jump on the switch frame.
- Weapon: The primary hand now follows the two-handed re-aim by the weapon's exact rotation delta, replacing the hardcoded 6 and 7 degree correction.
- API: Per-bone finger transforms (`setHandPoseCustomLocalTransforms`) now survive later pose updates of the same tag; re-publishing a hand transform keeps its place among equal priorities; hand transform publishes are logged only when a claim starts or ends.
- API: While a mod owns the primary weapon node FRIK leaves it where the mod put it (no per-frame offsets or re-glue to the hand), and the first-person hands still follow the controllers; the muzzle flash fix keeps running. Added `setWeaponNodeParentHand` / `clearWeaponNodeParentHand` for an explicit left-carry; `blockPrimaryWeaponNodeOwnership` no longer flips the parent hand as a side effect.
- Stability: Every game patch now verifies the original bytes before writing and is skipped with a log line on a mismatch.
- API: The body-pose reset patch is now a call detour that exposes the `NativeGraphOutput` frame phase; mods that chained on FRIK's NOP bytes there must register for the phase instead.
- Dev: Added a unit-test target run by CI, and a devbench `frik` tool exposing live state and config overrides.

## v0.78

- Support for ROCK mod.
- Hands: Fingers now curl dynamically from controller touch and the trigger/grip analog axis, with pointing and thumbs-up gestures.
- Hands: Added smoothly blended palm pitch/yaw offsets for authored hand poses.
- Hands: Fixed the left-handed unarmed fist pose and improved open-hand accuracy.
- Hands: Made the left and right hand poses match by mirroring the bone data (open/close differed slightly per hand).
- Weapon: Fixed the offhand getting stuck in a curled grip/fist pose after switching weapons.
- Body: Fixed player input and weapon visibility staying stuck in some scenarios. Like save created while operating Pipboy.
- Body: Smooth movement state is reset on save load, body rebuild, and teleport, so a leftover offset can't carry into the new location.
- Body: A player restraint persisted in a save is force-cleared on session load, so movement can't stay locked after loading.
- Pip-Boy: No longer opens with the button while gripping a weapon two-handed, plus a new `PipBoyOpenWithButtonOnlyWhenLookingAt` option.
- Pip-Boy: Fixed a crash when the player skeleton has no Pip-Boy bone. Happened when PA core drained. Thanks gumby187.
- Pip-Boy: Reworked Pip-Boy in-VR config UI.
- Pip-Boy: Reworked the Fallout London VR Attaboy belt-grab into a configurable activation sphere with configurable visible sphere indicator and haptics.
- Config: Added FRIK.ini options for customizing input binding button, hand, and press style.
- Config: Added an **Advanced config** button that opens FRIK.ini in Notepad for settings not exposed in the VR menu.
- Config: Added a help button that opens the FRIK docs in your browser.
- Config: Save/Reset are now disabled until a body adjustment target is selected, and the selection can be cleared.
- Config: Main config buttons now wrap into balanced rows (max 5 each) as more mods register their own buttons.
- Config: Fixed the Pip-Boy config opening when just holding the primary thumbstick without the wrist Pip-Boy.
- Config: All buttons use auto-packed sprite atlases for easy development.
- Config: Button bindings from a pre-v18 config are migrated automatically on upgrade.
- Config: An open config UI is now closed when a save is loaded.
- Config: The body adjustment target stays selected after a reset.
- API: Added functions to read any FRIK config value and override it for the session without writing to disk.
- API: Added an API for mods to disable FRIK subsystems they replace (Flashlight, Weapon Positioning, Pip-Boy, Smooth Movement).
- API: Expanded the hand-pose API with a tagged override stack, full custom poses, finger splay, and priority.
- API: Added **FRIK API v2** (`FRIKAPI_V2_GetApi`) mostly with features for ROCK mod.
- API: Added external hand control - a mod can place a hand in world space and FRIK solves the skeleton to it.
- API: Added weapon authority - a mod can take ownership of the primary weapon node and block FRIK's primary-hand weapon pose.
- API: Added a weapon recoil controller so a mod can drive full recoil (position and rotation) on either or both hands.
- API: FRIK broadcasts skeleton-ready / skeleton-destroying lifecycle events; all API registrations are dropped when the body is released and must be republished afterwards.

## v0.77

- Added configurable value for how long to hold thumbsticks to open configuration mode.
- Fixed potential unable to run/use flashlight on first load after starting a game.
- Fixed sometimes not being able to save weapon offsets if names contain non-ASCII characters like Chinese (may require players to redo some offsets).
- Fixed some weapon attachment effects like [laser pointers](https://www.nexusmods.com/fallout4/mods/12363) not being rotated correctly in two-handed use.
- Fixed some weapons (without offsets config) becoming invisible when changing cells, loading, and others (broken in v76).
- Fixed not being able to reposition throwable weapon (broken in v76).
- Fixed weapon offsets not saved for weapons that have invalid path characters in name.
- Fixed being unable to interact with Pip-Boy config if not using the on-wrist Pip-Boy game setting.
- Added API for mods to open their config via FRIK main config UI.
- Added compatibility support for "Immersive Flashlight VR" mod.
- Use Pip-Boy instead of Attaboy in Fallout London VR.
- Added an API for Virtual Reloads to enable/disable the offhand weapon gripping feature.
- Fixed body adjustment issues to make it easier and resolve knee bending.
- Fixed not respecting fComfortSneakHeight ini setting to control how much to offset the camera.

## v0.76

- Support Fallout London VR Attaboy replacement for the Pip-Boy.
- Support C++ dev FRIK API.
- Body: Added support for **Seated Mode** to adjust the player body when seated, with sane defaults.
- Body: Fixed incorrect HMD, body height, and body position when using comfort sneak.
- Body: Fixed issue where looking down moved the body forward and obstructed the view.
- Body: Fixed incorrect body pitch calculation due to not respecting HMD height offset.
- Body: Move only the head back to prevent clipping with player view without hiding the head affecting shadow.
- Body: Removed **ArmsOnlyMode** as it significantly reduced the player hit box.
- Config: Added new main configuration menu to simplify body adjustments and provide more help information.
- Weapon: Added support for adjusting weapon scale (size) in the weapon adjustment config.
- Weapon: Added support for primary-hand adjustment on weapons to handle rifle-type weapons much better (all embedded offsets updated).
- Pip-Boy: Improved Pip-Boy screen position adjustments and added full 3-axis rotation support (heading, roll, attitude).
- Pip-Boy: Added support for using the primary wand thumbstick to open Pip-Boy submenus.
- Pip-Boy: Fixed Pip-Boy operation via the primary wand not working for some players.
- Pip-Boy: Fixed issues when switching the Pip-Boy game setting to **In Front** from **Wrist** / **Projected**.
- Pip-Boy: Fixed the Pip-Boy auto-opening/closing when toggled with the power button.
- Pip-Boy: Fixed being able to open the Pip-Boy while the game pause menu is open.
- Pip-Boy: Fixed the Pip-Boy remaining open after running a holotape.
- Pip-Boy: Fixed weapon unequipping when opening the Pip-Boy. Smoother handling of hiding weapons when operating the Pip-Boy with a finger.
- Pip-Boy: Fixed activation by looking or with a finger if the offhand is gripping a weapon in two-handed mode.
- Pip-Boy: Reintroduced support for automatic weapon holstering to operate the Pip-Boy with a finger (behind the `bHolsterWeaponForOperation` INI config flag).
- Left-handed: Fixed hand pose for weapon holding using either gun or melee pose (improved, but not perfect).
- Left-handed: Fixed 15 more weapon offsets to match the new hand pose.
- Left-handed: Fixed the primary hand sitting off the gun stock during two-handed handling.
- Left-handed: Fixed Pip-Boy config UI position.
- Left-handed: Fixed “look at screen” activation not working.
- Left-handed: Fixed Pip-Boy screen shaking when moving the right hand.
- Left-handed: Fixed Pip-Boy operation using the right-hand finger and haptics.
- Left-handed: Fixed fast auto-closing of the Pip-Boy when not looking at it and moving.
- Left-handed: Allowed operating the Pip-Boy with a finger while holding a weapon.

## v0.75

- Migrated from F4SEVR to CommonLibF4 infrastructure!!!
- Support moving flashlight to either left or right arm/hand depending on the hand used to "grab" the flashlight from the head.
- Support removing embedded FRIK flashlight using FRIK.ini to easily use other flashlight mods.
- Support separate pistol/rifle weapon offsets for Pipe, Laser, and Plasma weapons.
- Support new Pip-Boy dampening Hold-In-Place mode where the screen remains where it was opened and moves only if grip is held.
- Improve Pip-Boy dampening: reduce lag on big swings and fix screen fly-in on opening.
- Improve Pip-Boy physical operation by requiring a free hand (no weapon) and not forcing the player to look directly at the Pip-Boy.
- Make the holo Pip-Boy background darker for easier use (optional darker and lighter textures available).
- Stop running a bunch of code for non-on-wrist Pip-Boy settings.
- Fixed Laser Musket "loaded" beam not aligned correctly with the weapon.
- Fixed not being able to open the main menu after exiting power armor only with on-wrist Pip-Boy.
- Fixed in-front pipboy was invisible if switched from on-wrist or projected in game.
- Fixed in-front pipboy double paging and operating with controller issues.
- Fixed always drawing the weapon when closing the Pip-Boy.
- Fixed Pip-Boy staying open after fast travel.
- Fixed rare Pip-Boy flashlight game crash.

## v0.74

- Fixed two-handed weapon rotation around the adjusted position to keep stock near primary hand pivot.
- Fixed in two-handed mode primary hand not rotating with the weapon to keep primary hand fully on stock.
- Fixed two-handed aim direction vector calculation, fixing jarred aiming for weapons with large offsets.
- Fixed two-handed offhand grip trigger area calculation resulting in hard grip triggering for weapons with large offsets.
- Fixed laser weapons and minigun muzzle flash shown in incorrect location especially when using two-handed.
- Fixed entering/exiting power armor delay in camera height adjustment causing jarred movement.
- Fixed jarred movement on jump landing and in areas where there is a small gap in the ground, like the exit platform of Vault 111.
- Fixed weapon not disabling when interacting with on-wrist Pip-Boy (broken in v72).
- Fixed need to have the game window in focus for Pip-Boy primary controller interactions.
- Improve Pip-Boy close interaction by adding look-away flag and look-away threshold.
- Improve Pip-Boy map primary controller interaction: switch world/local map by grip+trigger and zoom by grip+thumbstick.
- Fixed rare body invalid position after loading a save not from main menu.
- Fixed being unable to navigate the pause menu if opened while doing weapon adjustment or Pip-Boy interaction.
- Fixed (probably) equipped weapon becomes invisible sometime ([#97](https://github.com/rollingrock/Fallout-4-VR-Body/issues/97)).
- Live FRIK.ini reload using file-watch, removing the need for setting reload interval and having override issues.
- Remove dependency on "[Fallout4 VR Tools](https://www.nexusmods.com/fallout4/mods/45167)" mod allowing the use of [OpenComposite](https://gitlab.com/znixian/OpenOVR).
- Changed log file to `FRIK.log` and support rolling last 6 logs (FRIK.log, FRIK_1.log, ..., FRIK_6.log).

## v0.73

- Rewrite Weapon Position Adjustment UX with new friendly UI.
- Improve adjustment accuracy by using controllers thumbsticks.
- Create default adjustments for most game weapons (mostly right-handed).
- Support throwable weapons position adjustment.
- Create default adjustments for all throwable weapons (right-handed).
- Support "Back of Hand UI" position adjustment globally and per weapon.
- Support putting the torch (flashlight) on the right arm when the Pip-Boy is on the left.
- Fixed vanilla scope misalignment with weapon after adjustment.
- Fixed offhand gripping position adjustment misc issues.
- Fixed "Back of Hand UI" moving around and get hidden for some weapons.
- Fixed left-handed weapon adjustment and separate saved files from right-handed.
- Fixed left-handed main and Pip-Boy config UI being inverted.
- Fixed left-handed melee weapon position and rotation.
- Fixed rare crash in smooth movement (thx FOLON VR team)

## v0.72

- Update FRIK Configuration holotape to use new config modes + readme
- Move all ini and json config file into `.\Data\FRIK_Config`
- Fixed selfie ignore hide geometries and distance
- Support FRIK.ini live reloading while game is running
- Improve FRIK.ini configuration layout and documentation
- Fixed Pip-Boy position JSON files being overwritten on update.
- Fixed FRIK.ini file overwritten on update by stopping distributing it with the mod
- Fixed left handed mode having right hand incorrect positioning when a throwable weapon is equipped.
- Fixed not being able to operate the in-front or projected Pip-Boy when in weapon reposition mode.
- Fixed blurry 3D object rendering on specific screens (Pip-Boy, crafting, transfer).
- Fixed PipBot scale not saved when save button is pressed.

## v0.71

- Fixed Thumb pose issues introduced last version
- Added better logic around look-at Pip-Boy detection.
- Fixed issue with dampened Pip-Boy that caused the screen to move from the last position where it was opened, leading to strange behavior.
- Added Pip-Boy Config UI options for glance and dampening settings.
- Fixed sheathed weapons from being drawn on Pip-Boy exit.
- Added function to autofocus window

## v0.70

- Fixed Pip-Boy crash in power armor.
- Added function to open Pip-Boy while looking at it.
- Added function to dampen Pip-Boy screen movement frame by frame for easier reading on the wrist.
- Added function to tune or toggle hand dampening while in vanilla scope

## v0.69

- New Pip-Boy controls and major improvements to immersion (see main page for details).
- New config menu for adjusting body and weapon position
- Improved IK function

## v0.68

- Hotfix to handle null pointer crash with missing nodes in the cull geometry function

## v0.67

- Fixed workshop crash
- Added new method to hide head geometry based on Biped position in the `TESObjectARMO` form
- Added substring matching for the mesh and skin INIs (thanks @alandtse)
- Added clamp on the leg IK code to prevent mesh from overextending ("no more stretchy boy")

## v0.66

- Fixed SmoothMovement again
- Fixed finger grip issue when equipped with weapon
- Updated Native `GetBoneIndex` function

## v0.65

- Fixed save-while-in-power-armor bug
- Fixed engine bug with skeleton switching between power armor and human
- Fixed power armor leg rotation issues and improved skeleton pose data
- Refactored hand UI placement function
- Fixed SmoothMovement to behave like version 0.58
- Adjusted update hooks for more stability

## v0.64

- Hotfix to fix crash with face and skin hiding

## v0.63

- Better left-handed mode support
- Fixed crash with Amazing Follower Tweaks
- Fixed issue with two-handed aiming
- Minor pose improvements (crouch issues still pending)
- Hotfix to fix crash with face and skin hiding

## v0.58

- Added master mode toggle for weapon repositioning (configurable via holotape or INI)

## v0.57

- Fix for workbench inventory crash when moving items

## v0.56

- Forgot to add relocation to previous crash fix

## v0.55

- Fixed crash when unequipping items with bad equip data

## v0.54

- Added function to dampen excessive hand jitter
- Possible crash fix in `setNodes`

## v0.52

- Reimplemented pipe gun crash fix without breaking shadows

## v0.51

- Reverted pipe gun patch due to shadow artifacts (new fix coming later)

## v0.50

- Fixed crash with some weapons and mods

## v0.49

- Fixes for weapon reposition mode
- Added PDB
- Prevented reticle movement when not repositioning
- Adjusted analog stick controls (Y/Z) in weapon reposition mode

## v0.48

- Fixed muzzle flashes to match weapon repositioning

## v0.47

- Added weapon and reticle repositioning system
  > Fixes many issues with weapon placements (see sticky post)
- Fixed pipe gun crashes with certain scopes
- Fixed rare weapon name crash
- Misc. polish

## v0.45

- Added INI option: hold grip to grab; let go to release two-handed weapons

## v0.44

- Added grip button release for two-handed mode
- Improved Pip-Boy interaction reliability.

## v0.43

- Added toggle option for magnetic vs. push-to-grip method
- Fixed bug when letting go of weapon while moving
- Updated INI

## v0.42

- New two-handed weapon feature: control barrel with off hand
- Added Pip-Boy button activation (configurable in INI).
- Reorganized and commented INI

## v0.39

- New mesh for power armor that aligns PA parts and body
- Hands hidden when looking through scope
- Hand UI position configurable via holotape
- Head can now be hidden via holotape
- Re-enabled dynamic weapon gripping (toggle to static in holotape)
- Misc. bug fixes

## v0.38

- Fixed body pretzel and corruption issues with some armors

## v0.37

- Fixed save/load issue

## v0.36

- Added Papyrus support to control finger poses

## v0.35

- Fixed issue with saving INI to wrong filename
- Improved usability for high grip angle weapons
- Fixed scope alignment — crosshairs now accurate

## v0.34

- Fixed glove compatibility for finger poses
- Crash fix for out-of-bounds position references

## v0.33

- Added Finger Tracking
- More dynamic grip positioning
- Crash fixes

## v0.32

- Crash fix for searching child nodes
- Switch to move Pip-Boy to the right hand.
- Calibration and posture updates

## v0.30

- Improved bonesphere code robustness
- Fixed SmoothMovement bug where jumping caused flying
- INI option to disable SmoothMovement
- Fixed leg stretch/crazy movement during flight/jump/fall
- Function to detect grounded status

## v0.28

- Added left-handed mode support
- Added Papyrus function for left-handed mode detection
- Hid UI for Pip-Boy interaction in projected mode.

## v0.10

- Initial general release
