// LAST EXIT

using UnrealBuildTool;

public class LastExit : ModuleRules
{
	public LastExit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NetCore",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"MotionWarping"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		// Allows includes such as "Core/LETypes.h" from anywhere in the module.
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
