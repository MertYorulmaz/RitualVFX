using UnrealBuildTool;
public class RitualVFX : ModuleRules
{
	public RitualVFX(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","Niagara"});
	}
}
