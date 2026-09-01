#include "Modules/ModuleManager.h"

// Server-only module (see ShadowGodsControlPlaneClient.Build.cs / ShadowGods.uproject): HTTP
// calls to the Node.js Control Plane only ever happen from the dedicated server.
IMPLEMENT_MODULE(FDefaultModuleImpl, ShadowGodsControlPlaneClient);
