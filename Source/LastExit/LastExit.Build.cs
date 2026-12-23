// LAST EXIT

using UnrealBuildTool;

public class LastExit : ModuleRules
{
	public LastExit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		bUseUnity = false; // the interface files open the LEUI namespace; keep that out of the others

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"NetCore",
			"GameplayTags",
			"MotionWarping",
			"PoseSearch",
			"Chooser",
			"IKRig",
			"AnimGraphRuntime"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Slate",
			"SlateCore",
			"ApplicationCore",
			"MoviePlayer",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"Sockets",
			"RenderCore"
		});

		// Allows includes such as "Core/LETypes.h" from anywhere in the module.
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
