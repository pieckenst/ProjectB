# Lab automation — BRU Computer Graphics (2021), UE5.8 adaptation

This is a new isolated lab pack. The original Pulsar_BP, game maps, RPG template, PB movement, graphics settings and player class are not replaced.

## Generate real assets without the graphical editor

Close Unreal Editor before building. A normal Epic Games Launcher UE 5.8 installation is intended to work; a GitHub engine checkout and engine recompilation are not prerequisites. Install a supported MSVC C++ toolchain and Windows SDK for UE 5.8. The editor-only module must compile/link against the selected engine; API/export compatibility with installed builds has not yet been verified.

On the laptop, auto-detect UE 5.8 and limit parallel project compilation (optional):

    powershell -ExecutionPolicy Bypass -File .\Scripts\Generate-LabAssets.ps1 -MaxParallelActions 2

On any PC, select an engine explicitly if auto-detection fails or multiple installs exist:

    powershell -ExecutionPolicy Bypass -File .\Scripts\Generate-LabAssets.ps1 -EngineRoot 'C:\path\to\UE_5.8'

The script checks UE_ENGINE_ROOT, registered custom engines, the Launcher registry/manifest and standard Program Files directories. It validates Engine/Build/Build.version and refuses another major/minor version. Use -BuildOnly to isolate compilation, -SkipBuild for an already compiled project on the selected engine, or -UseRendering to omit NullRHI. Build ProjectB locally on each machine; do not copy source-build DLLs to a Launcher engine. UnrealEditor-Cmd runs a native editor-only commandlet with NullRHI, so there is no viewport rendering. The Unreal installation is still required: .uasset packages are serialized by the engine, not invented as text files. If NullRHI is incompatible with the installed engine's shader/material compile, rerun with -UseRendering (and -SkipBuild if the local build is current); the windowed editor is not required. The generator is additive, refuses to overwrite on-disk assets, reports errors through its exit code and checks the presence of all 26 expected packages. Existing assets are checked for compatible types and generated Blueprint classes, and agent animation/tree dependencies are checked before reporting success. Invalid or conflicting packages are reported without overwriting them. A successful save is required before generating dependent assets. Presence is not a runtime test. Generated packages are deliberately not committed here: this environment cannot run UE.

All paths below are under /Game/ProjectB/Labs/Generated. No existing content is edited.

## Method-book coverage and manual steps

| Lab | Native / generated assets | Remaining manual demonstration |
|---|---|---|
| 1 | APBLabPulsar: cone, Point Light, sphere; generated BP_LabPulsarTimeline and other child assets | Drag actor onto map, duplicate, modify Details, Apply Instance Changes to Blueprint, save map. |
| 2 | BeginPlay and custom event nodes, literal Print String, real Blueprint Timeline for 0→5000 over 10 s; three separate variant BPs with native FTimeline curves | BP_LabTickExample contains literal Event Tick → Print String (separate actor to avoid log spam). Variant graphs call the native implementation. |
| 3 | StartLabEffect/RandomizeLabColor custom event nodes, native pure AddColors, SetLabColor, SetRandomColor, player sphere overlap and name output | Native overlap is on Pulsar rather than player Capsule; if required, create player Blueprint Cast To/OnComponentBeginOverlap nodes manually. |
| 4 | M_LabMaster with BaseColor, Metallic, Roughness expression nodes; MI_LabCone; BP_LabMaterialDemo uses MID black→white→black | Apply MI to cone in Details. M_LabPBR, three generated procedural texture maps and BP_LabPBRDemo cover the other variant. The displacement input is connected; visible geometry displacement needs compatible Nanite tessellation/material settings and a supported mesh, not enabled globally. |
| 5 | ABP_LabLocomotion generator creates native Anim_Velocity (hysteresis 0.2/0.1) and editable Idle/Running state machine using existing UE4 mannequin clips | Assign to compatible UE4 mannequin only. Not compatible with Manny/MetaHuman without retargeting. |
| 6 | BP_LabChest, BP_LabChestChild, BP_LabInteractionHub; native Blueprint-exposed interface ActivateObject, dynamic multicast OnInteract/OnOpened, inheritance and smoothly rotating hinge | BP_LabChestTimeline additionally generates a literal Blueprint Timeline (Play/Reverse, update, completion) and implements the standalone BPI_LabActivateObject. Native dispatcher/interface work on both chest variants. The BPI event calls Open; the native interface toggles. Placeholder meshes can be replaced with separate chest/lid assets. |
| 7 | BB_LabAI, BT_LabPatrol (select point → MoveTo → Wait), BT_LabChase (MoveTo → Wait), four agent BPs; native AI controller/direct-move fallback | Place NavMeshBoundsVolume, Build Paths, press P; assign TargetPoints to patrol agent's PatrolPoints. |

## Map-independent runtime

All generated Blueprint classes, materials and trees can be placed or spawned in any compatible game world. No FirstPerson GameMode, Level Blueprint, or map package references are required. The world interaction subsystem automatically exists per game world and uses an explicit instigator; Pulsar and Chest subscribe/unsubscribe during BeginPlay/EndPlay, including streamed or dynamically spawned actors. Existing input systems may use GetLabInteraction (world context is inferred by Blueprint) → DispatchInteraction with the current Pawn as instigator directly; the optional InteractionHub is a teaching adapter for E in standalone only. It follows controller changes and suppresses duplicate dispatches from multiple hubs in the same frame. Disable bBindKeyboard on maps that already use E, and route the existing interaction action explicitly instead. The subsystem is world-scoped, not a replicated multiplayer interaction protocol. An RPG controller may call it from an existing Enhanced Input action, or trigger the native ActivateObject interface on a specific actor. Third-party interactables can bind OnInteract and filter range or implement their own interaction logic; this avoids scanning every actor on each key press. Do not bind a second dispatcher to an already subscribed lab actor for the same action.

AI resolves a valid explicit target or nearest possessed player pawn in the current world, refreshes the chase Blackboard or replans direct movement after a target change, and accepts level-specific patrol points OR configurable offsets from initial spawn transform. Both require valid navigation; no automatic NavMesh generation on arbitrary levels. Existing patrol point references are instance-level optional overrides. AnimBlueprint still requires its compatible skeleton.

## A lightweight test scene (optional)

Use any existing compatible level, or optionally create /Game/ProjectB/Labs/Maps/Lab_Showcase to isolate screenshots. A floor, lighting and any GameMode with a playable Pawn are sufficient for the interaction exercises; do not replace the map's own GameMode. Place one Pulsar variant of each kind with enough space between them, the material demo, a chest and interaction hub, and one or two AI agents. Put BP_LabTickExample on a separate temporary map or remove after demonstrating Tick; otherwise it intentionally prints every frame. Add a NavMeshBoundsVolume over the walkable floor, two or three TargetPoints, and assign PatrolPoints on patrol agents if you want authored routes; otherwise use their local patrol offsets. Use direct-chase and BT-chase agents separately initially. E toggles nearby chest through the native multicast dispatcher. In PIE, the main menu does not auto-open; use F10 if desired. Set editor scalability Low on the Lenovo.

The generated chest Timeline has a fixed one-second duration; the native chest uses its editable Duration. The PBR procedural assets are original simple test textures, not imported commercial assets.

Lab 2 timings: FourWaves starts after 5 s, four peaks of 10000 over 10 s; RandomLoop 1000→10000→1000 over 6 s, changes color on each cycle; RedBlue 0→20000 over 3 s, blue during decay to zero by 6 s, repeats. Overlap randomizes color, but RedBlue mode owns color during its timeline.

Validation on Lenovo / installed UE 5.8.4 (2026-11-30, commit 12f50eb): both project DLLs compiled and linked; NullRHI commandlet saved 24/26 expected packages. The two missing Timeline Blueprints had graph connection errors; the following revision registers float tracks in the Timeline display order before allocating pins and reports precise graph/pin diagnostics. This correction still needs a rerun; asset presence is not PIE/runtime validation. Existing 24 packages can be retained. Validate generator exit code, generated BP compiler status, state graph links, BT WaitTime, and AI NavMesh behavior on the actual engine. If a generator stage fails, fix the code and review any reported package conflicts and back up hand-edited content before removing or moving only the failing generated package(s); rerun without overwriting hand-edited assets. A previously generated agent with missing/wrong animation or tree is reported as a conflict, not silently repaired. Do not delete the original lab content.

## Manual acceptance

- Build editor and execute commandlet. Verify exit code and open asset folder.
- Inspect generated graph nodes, play each Pulsar mode and compare the timings to the method book.
- Approach Pulsar and chest. Confirm random color and one open per entry; E toggles chest.
- Change MI base color, metallic and roughness; verify animated material uses BaseColor.
- Inspect Idle/Running transitions; test actual mannequin movement, never apply incompatible skeleton.
- Inspect BB keys and BT sequence; place valid patrol points and verify agent waits at each point, then cycles; check chase follows the player.
- Repeat on FirstPerson, Horror, Shooter and an RPG world with a different controller; spawn/stream a chest after the hub and vice versa, switch possessed pawn, and verify interaction. Check two hubs only trigger one dispatch per frame. Check patrol offsets without TargetPoints on a valid NavMesh. Existing menu, graphics profiles, RPG/movement and maps should remain unchanged.
