#!/usr/bin/env bash
# Opens an interactive shell in the fuzz image, in the build directory /b. build-fuzz.sh and fuzz-test.py are linked into /b.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
version="$(sed -n 's/^ *default *= *"\(v[^"]*\)".*/\1/p' "$here/docker-bake.hcl" | head -n1)"
image="${PEPP_FUZZ_IMAGE:-ghcr.io/matthew-mcraven/pepp/fuzz:$version}"

# The build tree lives in a named volume, so it survives --rm and never mixes with host builds.
exec docker run --rm -it \
  -v "$repo":/pepp -v pepp-fuzz-build:/b -w /b \
  "$image" bash -c 'ln -sf /pepp/config/docker/build-fuzz.sh /pepp/config/docker/fuzz-test.py /b/; export PATH="/b:$PATH"; exec bash'
