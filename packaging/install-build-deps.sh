#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 taroxc <64540135+taroxc@users.noreply.github.com>
# SPDX-License-Identifier: BSD-3-Clause

# Adds the Cutefish APT repository to a Debian 13 build machine, as root, and
# installs what the package needs to build.
set -Eeuo pipefail

key=/etc/apt/keyrings/cutefish.asc
apt-get update -q
apt-get install -y -q --no-install-recommends ca-certificates curl git build-essential
curl -fsSL https://download.cutefish.org/debian/cutefish.asc -o "$key"
echo "70f0426c43a1dc2333ee7795869c1b5b4e9a9a26f4bc2bc8772286af982aa02a  $key" | sha256sum -c -
echo "deb [signed-by=$key] https://download.cutefish.org/debian trixie-nightly main" \
    > /etc/apt/sources.list.d/cutefish.list
apt-get update -q
apt-get build-dep -y -q --no-install-recommends "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
