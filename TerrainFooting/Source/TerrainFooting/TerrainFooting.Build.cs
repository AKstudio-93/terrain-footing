using UnrealBuildTool;
public class TerrainFooting : ModuleRules
{
    public TerrainFooting(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "MovieScene", "MovieSceneTracks",
            "LevelSequence", "Sequencer", "ToolMenus", "Slate", "SlateCore", "Projects", "AssetRegistry", "AssetTools", "DeveloperSettings", "Persona", "AnimationEditor"
        });
    }
}
