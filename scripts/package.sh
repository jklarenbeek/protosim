#!/usr/bin/env bash
# Build the server once. Keep artifacts private until every requested
# package has passed the same tests through its extracted launcher.
set -euo pipefail
cd "$(dirname "$0")/.."
export VERSION="${npm_package_version:?run npm run package from the repository root}"
if (( $# == 0 )); then exit 2; fi
command -v nfpm >/dev/null || { echo "Install nfpm first" >&2; exit 1; }
command -v bsdtar >/dev/null || { echo "Install bsdtar first" >&2; exit 1; }

# Test the binary we are about to ship, regardless of a developer override.
unset PROTOSIM
npm --prefix mcp-server test
mkdir -p dist
stage=$(mktemp -d dist/.pack.XXXXXXXX)
trap 'rm -rf -- "$stage"' EXIT
packages=()
for format in "$@"; do
    case "$format" in
        deb) file="protosim_${VERSION}_amd64.deb" ;;
        rpm) file="protosim-${VERSION}.x86_64.rpm" ;;
        archlinux) file="protosim-${VERSION}-x86_64.pkg.tar.zst" ;;
        *) echo "Unsupported package format $format" >&2; exit 2 ;;
    esac
    nfpm package -f packaging/nfpm.yaml --packager "$format" --target "$stage/$file"
    packages+=("$stage/$file")
done
python3 tests/test_mcp.py "${packages[@]}"
mv -- "${packages[@]}" dist/
