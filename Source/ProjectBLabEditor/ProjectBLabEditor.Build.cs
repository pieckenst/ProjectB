using UnrealBuildTool;

public class ProjectBLabEditor : ModuleRules
{
    public ProjectBLabEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "ProjectB", "UnrealEd", "AssetRegistry",
            "AssetTools", "BlueprintGraph", "KismetCompiler", "Kismet", "MaterialEditor",
            "AnimGraph", "AnimGraphRuntime", "AIModule", "AIGraph", "BehaviorTreeEditor",
            "NavigationSystem", "GameplayTasks"
        });
    }
}
