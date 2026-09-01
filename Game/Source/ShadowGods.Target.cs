using UnrealBuildTool;
using System.Collections.Generic;

public class ShadowGodsTarget : TargetRules
{
	public ShadowGodsTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;

		ExtraModuleNames.AddRange(new string[] { "ShadowGods", "ShadowGodsUI" });
	}
}
