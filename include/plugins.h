#ifndef PROTOSIM_PLUGINS_H
#define PROTOSIM_PLUGINS_H

/* The driver's side of protosim_plugin.h: the built-in backends and the
   plugins found beside the executable, in one list. */

#include <stdio.h>
#include "protosim_plugin.h"

/* the built-ins, then every plugin in the plugins folder; once, at startup */
void plugins_load(void);

/* --target: a backend by its plugin name or one of its targets */
const sim_backend_t *plugins_backend_named(const char *name);
/* the first backend whose probe takes the file */
const sim_backend_t *plugins_probe(const char *path);
/* when no backend claims the file: simavr, as before targets, or NULL */
const sim_backend_t *plugins_fallback(void);
int plugins_has_backend(const char *name);
int plugins_has_toolchain(void);

/* the toolchain that builds a file with this extension, or NULL */
const protosim_toolchain_t *plugins_toolchain_for(const char *path, const char **name);

void plugins_usage(FILE *out);    /* a line per backend */
void plugins_versions(FILE *out); /* a line per backend and toolchain */

/* where plugins are looked for; "" when the executable's folder is unknown */
const char *plugins_folder(void);

#endif /* PROTOSIM_PLUGINS_H */
