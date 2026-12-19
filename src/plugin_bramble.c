/* plugins/bramble.so: the Bramble backend as a plugin (MIT).
   backend_bramble.c defines the descriptor. */
#include "protosim_plugin.h"

PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *protosim_plugin_v1(void) { return &protosim_plugin_bramble; }
