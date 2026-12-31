#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 taroxc <64540135+taroxc@users.noreply.github.com>
# SPDX-License-Identifier: BSD-3-Clause

# Builds the Debian package of the committed HEAD into a directory:
#
#   packaging/build-deb.sh out
#
# The version comes from CMakeLists.txt. Run it in a Debian 13 build
# environment with the Cutefish repository configured; see
# packaging/install-build-deps.sh.
set -Eeuo pipefail

mkdir -p "${1:?an output directory is needed}"
out="$(cd "$1" && pwd)"
cd "$(dirname "${BASH_SOURCE[0]}")/.."

# Containers and cross-user builds trip git's dubious-ownership check; this
# scopes the exception to this script's git calls.
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*'

version="$(git show HEAD:CMakeLists.txt | sed -n 's/^project(.* VERSION \([0-9.]*\) .*/\1/p')"
[[ -n "$version" ]] || { echo "No version in CMakeLists.txt" >&2; exit 1; }

# Not in /tmp, which dpkg-buildpackage may dislike.
work="$(mktemp -d -p "$out" build.XXXXXX)"
trap 'rm -rf "$work"' EXIT
tree="$work/cutefish-music-player"
mkdir "$tree"
git archive HEAD | tar -x -C "$tree"
mv "$tree/packaging/debian" "$tree/debian"
cat > "$tree/debian/changelog" <<EOF
cutefish-music-player ($version) trixie; urgency=medium

  * Built from commit $(git rev-parse HEAD).

 -- taroxc <64540135+taroxc@users.noreply.github.com>  $(git log -1 --format=%cD)
EOF

(cd "$tree" && dpkg-buildpackage --build=binary --no-sign)
mv "$work"/*.deb "$out/"
