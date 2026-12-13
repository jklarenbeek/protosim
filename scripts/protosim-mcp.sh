#!/bin/sh
set -eu
bindir=$(CDPATH= cd -P -- "$(dirname -- "$0")" && pwd)
export PROTOSIM="${PROTOSIM:-$bindir/protosim}"
exec node "$bindir/../lib/protosim/mcp/index.mjs" "$@"
