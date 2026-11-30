using UnrealBuildTool;

public class ShadowGods : ModuleRules
{
	public ShadowGods(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AIModule",
			"NavigationSystem",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"NetCore",
			"CoreOnline", // FUniqueNetIdWrapper (player ids sent to the Control Plane)
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"Json", // autoplay playtest reports, the NPC dialogue request body (Net/ShadowGodsNpcDialogueProvider.cpp)
			"ProceduralMeshComponent", // the art layer's generated meshes (Art/ShadowGodsMeshBuilder)
			"AudioMixer", // -SGAudioCapture records the game's audio output (Audio/ShadowGodsMusicDirector)
			"RHI", "RenderCore", // the art review logs GPU, game and render thread times (Testing/ShadowGodsArtReviewDirector)
		});
	}
}
