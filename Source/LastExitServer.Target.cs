// LAST EXIT - dedicated server target (future). Requires a source-built engine to compile.

using UnrealBuildTool;
using System.Collections.Generic;

public class LastExitServerTarget : TargetRules
{
	public LastExitServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("LastExit");
	}
}
