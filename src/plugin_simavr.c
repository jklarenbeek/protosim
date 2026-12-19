/* plugins/simavr.so: the simavr backend as a plugin (GPL-3.0-or-later,
   like simavr, which it links). backend_avr.c defines the descriptor. */
#include "protosim_plugin.h"

PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *protosim_plugin_v1(void) { return &protosim_plugin_simavr; }
