#include "Modules/ModuleManager.h"

// Client-only module (see ShadowGodsUI.Build.cs / ShadowGods.uproject): HUD and menu widgets
// live here so none of it links into the ShadowGodsServer dedicated-server target.
IMPLEMENT_MODULE(FDefaultModuleImpl, ShadowGodsUI);
