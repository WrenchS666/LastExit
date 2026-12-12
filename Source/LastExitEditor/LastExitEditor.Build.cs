// LAST EXIT - editor-only tools (Blueprint graph helpers for the GASP character setup).

using UnrealBuildTool;

public class LastExitEditor : ModuleRules
{
	public LastExitEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] {
			"UnrealEd",
			"BlueprintGraph",
			"Kismet",
			"KismetCompiler",
			"LastExit"
		});
	}
}
