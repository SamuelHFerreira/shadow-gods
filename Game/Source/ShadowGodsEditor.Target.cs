using UnrealBuildTool;
using System.Collections.Generic;

public class ShadowGodsEditorTarget : TargetRules
{
	public ShadowGodsEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;

		// The editor target compiles everything so designers can author content (DataTables,
		// Blueprints, Behavior Trees, the vertical-slice level) for every module, including the
		// control-plane HTTP client, from within the editor.
		ExtraModuleNames.AddRange(new string[] { "ShadowGods", "ShadowGodsUI", "ShadowGodsControlPlaneClient" });
	}
}
