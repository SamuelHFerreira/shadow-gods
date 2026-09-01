using UnrealBuildTool;
using System.Collections.Generic;

public class ShadowGodsServerTarget : TargetRules
{
	public ShadowGodsServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;

		// Intentionally does NOT include ShadowGodsUI - keeps UMG/Slate/HUD code out of the
		// dedicated server binary. It DOES include ShadowGodsControlPlaneClient, since the
		// dedicated server is what polls balance params and requests NPC dialogue.
		ExtraModuleNames.AddRange(new string[] { "ShadowGods", "ShadowGodsControlPlaneClient" });
	}
}
