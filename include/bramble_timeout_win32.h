/* Only for Bramble's devtools.c. The standalone CLI uses a POSIX alarm
   for its wall-clock timeout. Protosim never calls timeout_start/cancel
   and enforces --run-ms and --max-steps in its own driver. */
#include <signal.h>
#include <unistd.h>
#define signal(signum, handler) ((void)(handler))
#define alarm(seconds) ((void)(seconds))
