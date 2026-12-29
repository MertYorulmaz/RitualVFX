#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

/** Only maps /RitualVFX -> plugin Shaders so that material Custom nodes can include RitualFX.ush. */
class FRitualVFXShadersModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RitualVFX"));
		check(Plugin.IsValid());
		AddShaderSourceDirectoryMapping(TEXT("/RitualVFX"), FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders")));
	}
};
IMPLEMENT_MODULE(FRitualVFXShadersModule, RitualVFXShaders)
