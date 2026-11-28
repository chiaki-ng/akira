#!/bin/bash
set -euo pipefail

PLATFORM="$1"
IMAGE="$2"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DOCKERFILE="${ROOT}/docker/${PLATFORM}/Dockerfile"
DEPS_RELEASE_ARG="$(echo "${PLATFORM}" | tr '[:lower:]' '[:upper:]')_DEPS_RELEASE"

pinned() { sed -n "s/^ARG $1=//p" "${DOCKERFILE}"; }

echo "## Built from"
echo
echo "| Component | Version |"
echo "| --- | --- |"
echo "| akira | \`$(git -C "$ROOT" rev-parse HEAD)\` |"
echo "| Builder base | \`$(pinned BASE)\` |"
echo "| Native libraries | [\`$(pinned "${DEPS_RELEASE_ARG}")\`](https://github.com/chiaki-ng/native-deps/releases/tag/$(pinned "${DEPS_RELEASE_ARG}")) |"
echo

echo "## Submodules"
echo
echo "| Path | Repository | Branch | Commit |"
echo "| --- | --- | --- | --- |"
git -C "$ROOT" config -f .gitmodules --get-regexp '^submodule\..*\.path$' | while read -r key path; do
    name="${key#submodule.}"
    name="${name%.path}"
    url="$(git -C "$ROOT" config -f .gitmodules "submodule.${name}.url")"
    branch="$(git -C "$ROOT" config -f .gitmodules "submodule.${name}.branch" || echo "-")"
    commit="$(git -C "$ROOT" rev-parse "HEAD:${path}")"
    echo "| ${path} | ${url} | ${branch} | \`${commit}\` |"
done
echo

echo "## devkitPro packages"
echo
echo '```'
docker run --rm "$IMAGE" bash -c 'dkp-pacman -Q 2>/dev/null || pacman -Q'
echo '```'
