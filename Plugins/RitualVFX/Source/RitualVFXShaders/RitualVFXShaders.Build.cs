using UnrealBuildTool;
public class RitualVFXShaders : ModuleRules
{
	public RitualVFXShaders(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[]{"Core","Projects","RenderCore"});
	}
}
