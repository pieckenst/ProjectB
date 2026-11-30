# ProjectB native frontend (UE 5.8)

This change adds a C++/UMG frontend to the existing first-person controller. It does not replace the gameplay framework, PBCharacterMovement, RPG template, or any map assets.

## Build and launch

1. Close the editor, regenerate project files if needed, build ProjectBEditor Win64 Development using the same UE 5.8 installation as the project.
2. Launch Standalone or a packaged build of the existing Lvl_FirstPerson map. The frontend is a startup overlay on that map, not a separate empty menu level. Play/Resume dismisses it.
3. PIE skips automatic startup menu; F10 opens it manually (Esc may be intercepted by the editor). Use -PBNoMenu to skip automatic startup in standalone. Use -PBLaptop to apply the laptop preset once per process before normal gameplay; this does not automatically save unless settings are applied in the menu.
4. The integration uses AProjectBPlayerController; game modes with unrelated controllers are not covered. The future dedicated main-menu map can use this widget/controller or a dedicated menu game mode.
5. The menu is intentionally single-player only. No session/save-game features are implemented.

## Graphics

Preferences are saved in the normal machine-local GameUserSettings.ini, not the shared project config. The project still compiles Lumen, Virtual Shadow Maps, Substrate, hardware ray tracing and DX12 SM6. Presets change scalability, internal resolution and FPS limit. Low/Medium use UE scalability to disable Lumen GI/reflections; High/Epic retain them on supported hardware. Project-wide feature toggles which require a restart are not offered as fake live controls.

Laptop uses Low, 55% TAAU, 30 FPS. Balanced uses Medium, 67% TSR, 60 FPS. Desktop uses High, 80% TSR, 60 FPS. Ultra uses Epic, 100% TSR, 60 FPS. Presets apply immediately. Individual options are staged until Apply. Borderless uses the desktop resolution. Display mode changes revert after 15 real-time seconds unless confirmed; in PIE output resolution/mode is intentionally unchanged.

Dynamic resolution uses UE GameUserSettings and r.DynamicRes.* with a target frame time and min/max resolution. Actual availability depends on the RHI/platform; fixed scaling remains available. Native is 100% with TAA; FSR owns its own quality scale, so dynamic resolution is disabled with either Native or FSR. No automatic changes to shadow/texture quality during gameplay.

## Optional AMD FSR

Install AMD's compatible UE 5.8 FSR Upscaling plugin following https://gpuopen.com/learn/ue-fsr/ and enable it in the editor. Restart and rebuild if required by the source-engine version. The code checks for the current plugin's r.FidelityFX.FSR.Enabled and QualityMode CVars; it exposes FSR only when present and falls back to TSR for saved FSR preferences when absent. Detection means plugin CVars exist, not a guarantee of GPU/driver support. The plugin decides its actual provider. Frame generation is explicitly disabled, not implemented. Do not simultaneously enable other third-party temporal upscalers. The legacy FSR3-prefixed plugin API is not integrated.

## Manual acceptance checks (not executed in the authoring environment)

- Build/UHT on UE 5.8; open Lvl_FirstPerson with its current Blueprint game mode/controller.
- Standalone: startup overlay, Play, movement, F10, return to gameplay; PIE: no automatic overlay.
- Display: change window size; wait 15 seconds without clicking, check rollback; repeat and confirm. Restart and verify saved values.
- Graphics: apply Laptop then Desktop; inspect GPU stats and actual Lumen/AA CVars; verify persistence after restart.
- Try native, TAAU, TSR, dynamic resolution; validate on both RTX 3050 and Vega 7 and check RHI support.
- With FSR plugin absent, ensure no FSR option; with matching plugin installed, test all modes and actual provider; remove plugin and verify fallback.
- Verify no changes to project-wide rendering settings beyond the default TSR/temporal upsampling and GameUserSettings class.
- Check keyboard focus, 1280x720 window, 1920x1200 and mouse navigation. Controller-only navigation and localized strings need further testing/translation.

Native UI strings use LOCTEXT for later localization; combo values are English in this initial version. This is a functional foundation, not final game art or a dedicated menu map.
