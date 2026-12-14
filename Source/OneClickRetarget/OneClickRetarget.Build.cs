using UnrealBuildTool;

public class OneClickRetarget : ModuleRules
{
	public OneClickRetarget(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"IKRig"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"InputCore",
			"UnrealEd",
			"EditorFramework",
			"ToolMenus",
			"PropertyEditor",
			"AssetRegistry",
			"AssetTools",
			"ContentBrowser",
			"AnimationBlueprintLibrary",
			"AdvancedPreviewScene",
			"AnimGraph",
			"AnimGraphRuntime",
			"IKRigEditor"
		});
	}
}
