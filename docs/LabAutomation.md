# Lab automation — BRU Computer Graphics (2021), UE5.8 adaptation

This is a new isolated lab pack. The original Pulsar_BP, game maps, RPG template, PB movement, graphics settings and player class are not replaced.

## Generate real assets without the graphical editor

Close Unreal Editor before building. Run on a PC with the same UE5.8 source build and C++ toolchain:

    powershell -ExecutionPolicy Bypass -File .\Scripts\Generate-LabAssets.ps1 -EngineRoot E:\unrealengine58\UE_5.8

For an already compiled editor use -SkipBuild. UnrealEditor-Cmd runs a native editor-only commandlet with NullRHI, so there is no viewport rendering. The Unreal installation is still required: .uasset packages are serialized by the engine, not invented as text files. If NullRHI is incompatible with the installed engine's shader/material compile, remove that flag and run the command again; the windowed editor is not required. The generator is additive, refuses to overwrite on-disk assets, reports errors through its exit code. Generated packages are deliberately not committed here: this environment cannot run UE.

All paths below are under /Game/ProjectB/Labs/Generated. No existing content is edited.

## Method-book coverage and manual steps

| Lab | Native / generated assets | Remaining manual demonstration |
|---|---|---|
| 1 | APBLabPulsar: cone, Point Light, sphere; generated BP_LabPulsarTimeline and other child assets | Drag actor onto map, duplicate, modify Details, Apply Instance Changes to Blueprint, save map. |
| 2 | BeginPlay and custom event nodes, PrintLabMessage, real Blueprint Timeline for 0→5000 over 10 s; three separate variant BPs with native FTimeline curves | Tick exercise is demonstrated by native tick; to show literal Event Tick→Print String, wire the two nodes temporarily and remove after checking. Variant graph calls native implementation. |
| 3 | StartLabEffect/RandomizeLabColor custom event nodes, native pure AddColors, SetLabColor, SetRandomColor, player sphere overlap and name output | Native overlap is on Pulsar rather than player Capsule; if required, create player Blueprint Cast To/OnComponentBeginOverlap nodes manually. |
| 4 | M_LabMaster with BaseColor, Metallic, Roughness expression nodes; MI_LabCone; BP_LabMaterialDemo uses MID black→white→black | Apply MI to cone in Details. Optional PBR texture/displacement variant still needs authored maps and material graph. The animated-color variant is implemented. |
| 5 | ABP_LabLocomotion generator creates native Anim_Velocity (hysteresis 0.2/0.1) and editable Idle/Running state machine using existing UE4 mannequin clips | Assign to compatible UE4 mannequin only. Not compatible with Manny/MetaHuman without retargeting. |
| 6 | BP_LabChest, BP_LabChestChild, BP_LabInteractionHub; native Blueprint-exposed interface ActivateObject, dynamic multicast OnInteract/OnOpened, inheritance and smoothly rotating hinge | Placeholder meshes, replace with separate chest/lid assets if wanted. Native UInterface is not a standalone BPI asset, native interpolation is not a literal chest Timeline node. To show exact method-book graph, make a BPI and a Timeline or expose native functions in a child graph. |
| 7 | BB_LabAI, BT_LabPatrol (select point → MoveTo → Wait), BT_LabChase (MoveTo → Wait), four agent BPs; native AI controller/direct-move fallback | Place NavMeshBoundsVolume, Build Paths, press P; assign TargetPoints to patrol agent's PatrolPoints. |

## A lightweight test scene

Use a NEW level (e.g. /Game/ProjectB/Labs/Maps/Lab_Showcase), not the jRPG or FirstPerson map. Add floor, simple lighting, PlayerStart, and use the existing ProjectB first-person game mode in World Settings. Place one Pulsar variant of each kind with enough space between them, the material demo, a chest and interaction hub, and one or two AI agents. Add a NavMeshBoundsVolume over the walkable floor, two or three TargetPoints, and assign PatrolPoints on the patrol agents. Use direct-chase and BT-chase agents separately initially. E toggles nearby chest through the native multicast dispatcher. In PIE, the main menu does not auto-open; use F10 if desired. Set editor scalability Low on the Lenovo.

Lab 2 timings: FourWaves starts after 5 s, four peaks of 10000 over 10 s; RandomLoop 1000→10000→1000 over 6 s, changes color on each cycle; RedBlue 0→20000 over 3 s, blue during decay to zero by 6 s, repeats. Overlap randomizes color, but RedBlue mode owns color during its timeline.

The source is designed for UE5.8 but has not been built or run in the current environment. Validate generator exit code, generated BP compiler status, state graph links, BT WaitTime, and AI NavMesh behavior on the actual engine. If a generator stage fails, fix the code and remove only its newly generated failing package (if any); rerun without overwriting hand-edited assets. Do not delete the original lab content.

## Manual acceptance

- Build editor and execute commandlet. Verify exit code and open asset folder.
- Inspect generated graph nodes, play each Pulsar mode and compare the timings to the method book.
- Approach Pulsar and chest. Confirm random color and one open per entry; E toggles chest.
- Change MI base color, metallic and roughness; verify animated material uses BaseColor.
- Inspect Idle/Running transitions; test actual mannequin movement, never apply incompatible skeleton.
- Inspect BB keys and BT sequence; place valid patrol points and verify agent waits at each point, then cycles; check chase follows the player.
- Existing menu, graphics profiles, RPG/movement and maps should remain unchanged.
