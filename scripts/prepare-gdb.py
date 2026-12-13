"""Adapt only the pinned simavr listener, leaving the submodule untouched."""
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text(encoding="utf-8")


def replace(old, new):
    global source
    if source.count(old) != 1:
        raise SystemExit("Unexpected simavr GDB source. Review the listener adaptation.")
    source = source.replace(old, new)


# An interrupted select can leave the input descriptor set intact. Return
# to the simulator to handle shutdown before trying a blocking accept/recv.
replace("if (ret == 0)\n\t\treturn 0;", "if (ret <= 0)\n\t\treturn 0;")
replace("setsockopt(g->listen, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));",
        """#ifdef _WIN32
    if (setsockopt(g->listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, &optval, sizeof(optval)))
        goto error;
#else
    setsockopt(g->listen, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
#endif""")
replace("address.sin_family = AF_INET;",
        "address.sin_family = AF_INET;\n    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);")
replace('printf("avr_gdb_init listening on port %d\\n", avr->gdb_port);',
        """socklen_t size = sizeof(address);
    if (getsockname(g->listen, (struct sockaddr *)&address, &size))
        goto error;
    avr->gdb_port = ntohs(address.sin_port);""")

out = Path(sys.argv[2])
out.parent.mkdir(exist_ok=True)
out.write_text(source, encoding="utf-8")
