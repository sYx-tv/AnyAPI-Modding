// The anycareer_mod.cpp mod as one part of a bundle (AnyApocalypse.dll): the standalone source, unchanged, with its
// exports renamed so several parts can share one DLL (bundle_parts.h, sdk/include/anyapi_bundle_v1.h).
#define AnyAPI_ModInit anycareer_ModInit
#define AnyAPI_ModReady anycareer_ModReady
#include "../anycareer_mod.cpp"
