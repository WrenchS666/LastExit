// LAST EXIT

using UnrealBuildTool;
using System.Collections.Generic;

public class LastExitEditorTarget : TargetRules
{
	public LastExitEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("LastExit");
		ExtraModuleNames.Add("LastExitEditor");
	}
}
