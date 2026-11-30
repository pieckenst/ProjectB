# ProjectB native frontend (UE 5.8)

This change adds a C++/UMG frontend via UPBMenuSubsystem, an automatically instantiated LocalPlayer subsystem. It does not depend on map names or the selected PlayerController class. It does not replace the gameplay framework, PBCharacterMovement, RPG template, or any map assets.

## Build and launch

1. Close the editor, regenerate project files if needed, build ProjectBEditor Win64 Development using the local UE 5.8 installation (Launcher or compatible source build). Only project modules need rebuilding on an installed engine; see LabAutomation.md for auto-detection and -BuildOnly. Do not copy binaries between different engine builds.
2. Launch Standalone or a packaged build from any game map. The frontend is a startup overlay on the first playable map, not a separate empty menu level. Play/Resume dismisses it; travel does not reopen it.
3. PIE skips automatic startup menu; F10 opens it manually (Esc may be intercepted by the editor). Use -PBNoMenu to skip automatic startup in standalone. Use -PBLaptop to apply the laptop preset once per process before normal gameplay; this does not automatically save unless settings are applied in the menu.
4. The primary local player gets the menu regardless of the controller or GameMode. Use F10 from gameplay or an RPG UI; Esc opens from viewport gameplay and remains available to other focused modal UI. Existing ProjectB controller Blueprint calls forward to the subsystem. Any Blueprint can obtain it with FromController (or Get Local Player Subsystem) and call OpenMenu, CloseMenu, ToggleMenu.
5. The frontend is primary-local-player only (shared graphics/display preferences). In standalone it pauses only if the world was not already paused. In network play it blocks local input without pausing the server. No independent split-screen menu, session/save-game features, or per-controller UI stack are implemented.

## Level transitions and UI ownership

The subsystem survives map travel, releases widget ownership on old-world cleanup, restores captured viewport input flags, and avoids retaining old controllers. Closing normally restores previous Slate focus and approximates the previous input mode from viewport/cursor flags; arbitrary third-party UI input policies may require their own reactivation hook. F10 is reserved for ProjectB. In embedded PIE the hotkey is scoped to the game viewport, its game-layer ancestor and menu focus to avoid editor-wide interception. The first Slate user/primary local player owns the shortcut; other local players do not get independent menus. The first map may be an RPG main menu; use -PBNoMenu or set bOpenAtStartup=False in [/Script/ProjectB.PBMenuSubsystem] in DefaultGame.ini to disable the one-time overlay without disabling the hotkeys.

## Graphics

Preferences are saved in the normal machine-local GameUserSettings.ini, not the shared project config. The project still compiles Lumen, Virtual Shadow Maps, Substrate, hardware ray tracing and DX12 SM6. Presets change scalability, internal resolution and FPS limit. Low/Medium use UE scalability to disable Lumen GI/reflections; High/Epic retain them on supported hardware. Project-wide feature toggles which require a restart are not offered as fake live controls.

Laptop uses Low, 55% TAAU, 30 FPS. Balanced uses Medium, 67% TSR, 60 FPS. Desktop uses High, 80% TSR, 60 FPS. Ultra uses Epic, 100% TSR, 60 FPS. Presets apply immediately. Individual options are staged until Apply. Borderless uses the desktop resolution. Display mode changes revert after 15 real-time seconds unless confirmed; in PIE output resolution/mode is intentionally unchanged.

Dynamic resolution uses operation mode 1 (follow GameUserSettings), not mode 2 (force enabled), and r.DynamicRes.* with a target frame time and min/max resolution. Actual availability depends on the RHI/platform; fixed scaling remains available. Native is 100% with TAA; FSR owns its own quality scale, so dynamic resolution is disabled with either Native or FSR. No automatic changes to shadow/texture quality during gameplay.

## Optional AMD FSR

Install AMD's compatible UE 5.8 FSR Upscaling plugin following https://gpuopen.com/learn/ue-fsr/ and enable it in the editor. Restart and rebuild if required by the source-engine version. The code checks for the current plugin's r.FidelityFX.FSR.Enabled and QualityMode CVars; it exposes FSR only when present and falls back to TSR for saved FSR preferences when absent. Detection means plugin CVars exist, not a guarantee of GPU/driver support. The plugin decides its actual provider. Frame generation is explicitly disabled, not implemented. Do not simultaneously enable other third-party temporal upscalers. The legacy FSR3-prefixed plugin API is not integrated.

## Manual acceptance checks (not executed in the authoring environment)

- Build/UHT on UE 5.8; open Lvl_FirstPerson with its current Blueprint game mode/controller.
- Standalone: launch FirstPerson, Horror, Shooter, RPG world/battle/menu and a new test map with a stock APlayerController. Verify startup overlay once, Play/Resume, F10 and return to existing UI. PIE: no automatic overlay; test viewport focus and F10.
- Travel between maps while menu is open or a display preview is pending. Check cleanup, rollback, restored cursor/capture and no duplicate frontend. Check RPG modal screen keeps focus on close and standalone pause ownership; test local input in a network client separately.
- Display: change window size; wait 15 seconds without clicking, check rollback; repeat and confirm. Restart and verify saved values.
- Graphics: apply Laptop then Desktop; inspect GPU stats and actual Lumen/AA CVars; verify persistence after restart.
- Try native, TAAU, TSR, dynamic resolution; validate on both RTX 3050 and Vega 7 and check RHI support.
- With FSR plugin absent, ensure no FSR option; with matching plugin installed, test all modes and actual provider; remove plugin and verify fallback.
- Verify no changes to project-wide rendering settings beyond the default TSR/temporal upsampling and GameUserSettings class.
- Check keyboard focus, 1280x720 window, 1920x1200 and mouse navigation. Controller-only navigation and localized strings need further testing/translation.

Native UI strings use LOCTEXT for later localization; combo values are English in this initial version. This is a functional foundation, not final game art or a dedicated menu map.
