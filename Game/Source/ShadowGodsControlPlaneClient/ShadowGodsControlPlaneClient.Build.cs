using UnrealBuildTool;

public class ShadowGodsControlPlaneClient : ModuleRules
{
	public ShadowGodsControlPlaneClient(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Thin HTTP client used only by the dedicated server to talk to the Node.js Control
		// Plane service (balance params + NPC LLM dialogue). Never linked into the game Client
		// target - see ShadowGods.Target.cs vs ShadowGodsServer.Target.cs.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"HTTP",
			"Json",
			"JsonUtilities",
			"ShadowGods",
		});
	}
}
