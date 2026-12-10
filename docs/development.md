## Runtime Requirements
- [F4SE/VR](https://f4se.silverlock.org/)
- [VR Address Library for F4SEVR Plugins](https://www.nexusmods.com/fallout4/mods/64879)

## Development Requirements
- [CMake](https://cmake.org/)
- [vcpkg](https://github.com/microsoft/vcpkg)
  - `git clone https://github.com/microsoft/vcpkg.git`
  - Run `bootstrap-vcpkg.bat`. Example: `C:\github\vcpkg\bootstrap-vcpkg.bat`
  - Set the `VCPKG_ROOT` environment variable. Example: `setx VCPKG_ROOT "C:\github\vcpkg"`
- [Visual Studio Community 2026](https://visualstudio.microsoft.com/)
  - Desktop development with C++

## Building
Clone the repo and set up the CommonLibF4 submodule:
```
git clone https://github.com/rollingrock/Fallout-4-VR-Body.git
cd Fallout-4-VR-Body
git submodule update --init --recursive
```

Create VS2026 solution:
```
cmake --preset default
```
- Open `.../Fallout-4-VR-Body/build/FRIK.slnx` in VS2026.
  - Build and debug in VS as usual.
  - Any project changes should be done in `CMakeLists.txt`.
- See `CMakeUserPresets.json.template` to customize presets by providing the path for the post-build event.
  - Use `cmake --preset custom`

Build and package:
```
cmake --preset default
cmake --build build --config Release --target package_mod
```
- The `package_mod` target builds the plugin if needed and creates a 7-Zip package of the mod in `build/package`. A plain build does not package.

Check the Mods Config page (pre-commit and CI run it too):
```
cmake -P cmake/check-config-spec.cmake
```
- It reads `data/mod/ModsConfigFO4/Config/FRIK/spec.json` as Mods Config FO4 VR does, against `data/config/FRIK.toml`, with FRIK's texts staged so the spec's `$frikText.config.*` tokens resolve.

## Texts
Every text the player sees, in the in-VR configs, the HUD messages and the Mods Config page, is a key of `data/strings/FRIK_en.txt`, with a translation per language beside it (`FRIK_<language>.txt`). The build installs them in `Interface\Translations`.
- A new text: add its `$frikText.<area>.<name>` line to `FRIK_en.txt` and show it with `common::text("frikText.<area>.<name>")` (or a `$frikText.config.*` token in the config spec).
- `ctest` checks the texts: every key the code and the spec show is in the English and the other way round, and each translation has the English's keys, `{}` and tags. A text added to the English fails it until every translation has it.
- Translating: [translating.md](translating.md).

Build for profiling with [Tracy](https://github.com/wolfpld/tracy):
```
cmake --build build --config Tracy
```
- The `Tracy` configuration (build preset `tracy`) is the Release build with the Tracy profiler client compiled in. Connect the Tracy viewer v0.14.1 to FRIK while the game runs to see every timed step of its frame on a timeline. See the framework's [perf README](../external/FO4-CommonFramework/src/core/perf/README.md#tracy).

---

## Tips

- Check these wikis:
  - [Skyrim CommonLib - Getting Started](https://github.com/Ryan-rsm-McKenzie/CommonLibSSE/wiki/Getting-Started) 
  - [Skyrim CommonLib - Query and Load](https://github.com/Ryan-rsm-McKenzie/CommonLibSSE/wiki/Query-and-Load)

- Logs are found in `%USERPROFILE%\Documents\My Games\Fallout4VR\F4SE`
  - `FRIK.log` for FRIK logs
  - `crash-<date time>.log` for crash logs
  - use `tail -f "%USERPROFILE%\Documents\My Games\Fallout4VR\F4SE\FRIK.log"` to tail the log

- To attach a debugger and use breakpoints, see [Modding Tip: Attaching a Debugger to a Steam Game](https://theartofdev.com/2025/08/04/modding-tip-attaching-a-debugger-to-a-steam-game/)
  - Get latest [Steamless](https://github.com/atom0s/Steamless/releases)
  - Unpack `Fallout4VR.exe` (use default settings)
  - Rename `Fallout4VR.exe.unpacked.exe` to `Fallout4VR.exe`
  - Add the `-ForceSteamLoader` argument when running the game via `f4sevr_loader.exe` (or you will get a "Buffout was loaded too late" error).

- Open the Windows environment variable editor with `rundll32.exe sysdm.cpl,EditEnvironmentVariables`.

- Don't keep more than one `.dll` file in the `...\F4SE\Plugins` folder. For example, if you're backing up `FRIK.dll`, avoid renaming it to `FRIK_org.dll` in the same folder. This is because `F4SEVR` loads all `.dll` files in the directory, which results in the plugin being loaded twice. It appears to load plugins in alphabetical order, so `FRIK_org.dll` will be loaded after `FRIK.dll`, potentially causing issues and making it unclear why your code isn't running.

## FRIK Config Folder
All FRIK configuration files are located in `%USERPROFILE%\Documents\My Games\Fallout4VR\FRIK_Config`.  
This folder is shared across all versions and instances of FRIK.
Using a shared location was necessary due to two constraints: configuration files cannot be included in the mod distributable (ZIP file), and Mod Organizer 2 (MO2) restricts write access to the mods folder ([details](https://stepmodifications.org/wiki/Guide:Mod_Organizer#Overwrite), [more details](https://stepmodifications.org/wiki/Guide:Mod_Organizer/Advanced)).  
We avoid including config files in the distributable to prevent user configuration from being overwritten during upgrades. Instead, FRIK.dll includes a default configuration, which is used if no existing config is found on disk. However, since MO2 does not allow writing to the mods folder and instead redirects all writes to its "[overwrite](https://stepmodifications.org/wiki/Guide:Mod_Organizer#Overwrite)" folder, this causes config files to be stored in an unexpected location. To avoid this confusion, we chose the standard `%USERPROFILE%\Documents\My Games\Fallout4VR\FRIK_Config` path, which is consistent and accessible outside MO2's virtual file system.
