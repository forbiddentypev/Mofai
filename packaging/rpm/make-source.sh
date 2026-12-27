#!/bin/sh
# Create mofai-<version>.tar.gz, including submodules, in the given directory.
set -eu
outdir=$(mkdir -p "$1" && cd "$1" && pwd)
cd "$(dirname "$0")/../.."
version=$(sed -n 's/^project(MofaiWorkspace VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
git ls-files -z --recurse-submodules |
    tar --null -T - --transform "s,^,mofai-$version/," -czf "$outdir/mofai-$version.tar.gz"
echo "$version"
