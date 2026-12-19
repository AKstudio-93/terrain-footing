# Sequencer Terrain Footing

An Unreal Engine 5.8 editor plugin that bakes a removable additive foot and hip correction for biped body clips in Level Sequencer. It samples level collision to help a character follow slopes and steps without editing the original animation.

## Install from source (Unreal Engine 5.8, Windows x64)

1. Install Unreal Engine **5.8** and a C++ toolchain supported by that engine release. For Visual Studio, install **Game development with C++**, the MSVC toolset recommended for UE 5.8, and a Windows SDK. [Epic’s Visual Studio setup guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine).
2. Close Unreal Editor. Put the **inner TerrainFooting folder** from this repository in **YourProject/Plugins/TerrainFooting/**. The descriptor must be at **YourProject/Plugins/TerrainFooting/TerrainFooting.uplugin**. Keep just one copy per project; do not install another copy at the engine level.
3. For a Blueprint-only project, it is simplest to add a C++ class in an isolated copy of the project first so Unreal generates an Editor build target. Reopen using UE 5.8 and let it build when prompted. Or [generate Visual Studio project files](https://dev.epicgames.com/documentation/en-us/unreal-engine/managing-game-code-in-unreal-engine) from the .uproject and build your project’s **Development Editor | Win64** target. If Unreal cannot rebuild modules automatically, use that target instead.
4. In Unreal, open **Edit → Plugins**, search **Sequencer Terrain Footing**, enable it if needed, and restart when prompted.

This repository contains source, not a precompiled plugin or Unreal Engine itself. It is an **Editor-only, Win64** module. It uses modules provided by your licensed Unreal Engine installation; there are no external SDKs, sample packs, or marketplace assets to install. UE 5.7, UE 5.9, other platforms, and runtime packaging are not verified.

### Optional: build a distributable plugin with UAT

From a Windows command prompt, substitute your local engine and checkout locations. Put the package output in a separate, empty directory, not inside the source plugin.

    "C:\Path\To\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\Path\To\Checkout\TerrainFooting\TerrainFooting.uplugin" -Package="C:\Path\To\Output\TerrainFooting" -TargetPlatforms=Win64

Copy the generated TerrainFooting directory (the directory containing TerrainFooting.uplugin) to the project’s Plugins folder, then enable it as above.

## Bake and edit a pass

1. Open a **Level Sequence** directly, rather than editing inside a nested shot. Select **one active, non-additive Body skeletal animation clip**. Bind it to the character’s Body skeletal mesh component so the plugin can identify a single compatible mesh.
2. Ensure the floor or stairs have collision that blocks the configured trace channel (default **Visibility**).
3. Click **Terrain Footing** in the Sequencer toolbar. Review the separate additive layer against the original clip before using **Save All**. The base clip stays in place. If no stable plants are found, check the surface collision and review Plant Height; the solver does not stretch limbs to reach impossible steps.
4. Open the generated **AN_TerrainFooting** animation asset and expand **Curves**. For an older bake without curves, choose **Asset → Show Terrain Curves** first. Edit the **TF_** channels (local translation in centimeters, rotation in degrees), choose **Asset → Apply Terrain Curves**, then save the asset. This affects the current additive asset only. Keep an asset backup if you want to undo the edits after saving.

Under **Project Settings → Plugins → Sequencer Terrain Footing**, set the collision channel and bone names for your skeleton. Defaults include **pelvis**, **foot_l**, **foot_r**, **ball_l**, and **ball_r**. Ground probe height, sole offset, and plant detection/blend settings are also available there.

## Verification

The original 0.1.2 Win64 build was observed loading in the editor on UE **5.8.4**. This source-release copy keeps the solver and editor behavior, uses an engine-provided toolbar icon, and omits the private fixture-based integration test. It has not been newly compiled from this checkout.

After building, use the Unreal editor’s Automation panel to run **TerrainFooting.Solve.SlopeAndSteps** and **TerrainFooting.Curves.BakeEditApply**. These two tests use synthetic data and do not require any asset pack. To check the actual editor workflow, try it on an expendable sequence with compatible animated character and simple colliding floor/steps, then remove the separate layer to confirm the base clip remains.


## License

The plugin source in this repository is available under the [MIT License](LICENSE). 
Unreal Engine is separate and remains subject to Epic Games’ licensing terms. Unreal Engine code, binaries, assets, and marketplace content are not included.