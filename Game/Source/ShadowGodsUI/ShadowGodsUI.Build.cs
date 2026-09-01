using UnrealBuildTool;

public class ShadowGodsUI : ModuleRules
{
	public ShadowGodsUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"Slate",
			"SlateCore",
			"ShadowGods",
			"GameplayAbilities",
			"GameplayTags",
		});
	}
}
