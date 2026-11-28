#!/bin/bash
set -e

BUILD_DIR="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
CORE_SOURCE_DIR="${AKIRA_CORE_DIR:-${BUILD_DIR}/library/libchiaki-core}"

# Generate build info file with all installed packages
echo "=== Generating build info ==="

CORE_COMMIT=$(git -C "${CORE_SOURCE_DIR}" rev-parse --short HEAD 2>/dev/null || echo "unknown")
CORE_VERSION=$(tr -d '[:space:]' < "${CORE_SOURCE_DIR}/VERSION.txt" 2>/dev/null || echo "unknown")
AKIRA_PLATFORM="${AKIRA_PLATFORM:-nx}"
if [ "${AKIRA_PLATFORM}" = "ounce" ]; then
    OUNCE_DEPS="${DEVKITPRO:-/opt/devkitpro}/portlibs/switch2/share/ounce-deps"
    OUNCE_SDK_VERSION=$(dkp-pacman -Q libounce 2>/dev/null | cut -d' ' -f2)
    OUNCE_SDK_VERSION="${OUNCE_SDK_VERSION:-unknown}"
fi

# Extract Akira version from cmake/version.cmake (channel/prerelease/commit composed below)
AKIRA_VERSION_KEY=$(echo "${AKIRA_PLATFORM}" | tr '[:lower:]' '[:upper:]')
AKIRA_CORE=$(sed -n "s/^set(AKIRA_VERSION_${AKIRA_VERSION_KEY} \"\(.*\)\")$/\1/p" ${BUILD_DIR}/cmake/version.cmake)

AKIRA_CHANNEL="${BUILD_CHANNEL:-dev}"
AKIRA_PRERELEASE="${VERSION_PRERELEASE:-}"

# Get Akira git commit SHA
AKIRA_COMMIT=$(cd ${BUILD_DIR} && git rev-parse --short HEAD 2>/dev/null || echo "unknown")

AKIRA_VERSION="${AKIRA_CORE}"
if [ -n "$AKIRA_PRERELEASE" ]; then
    AKIRA_VERSION="${AKIRA_VERSION}-${AKIRA_PRERELEASE}"
fi
if [ "$AKIRA_COMMIT" != "unknown" ]; then
    AKIRA_VERSION="${AKIRA_VERSION}+${AKIRA_COMMIT}"
fi

echo "Akira ${AKIRA_VERSION} (${AKIRA_CHANNEL})" > ${BUILD_DIR}/resources/build_info.txt
echo "Commit: ${AKIRA_COMMIT}" >> ${BUILD_DIR}/resources/build_info.txt
echo "Build: $(date -u '+%Y-%m-%d %H:%M:%S UTC')" >> ${BUILD_DIR}/resources/build_info.txt
echo "" >> ${BUILD_DIR}/resources/build_info.txt
echo "=== Custom Libraries ===" >> ${BUILD_DIR}/resources/build_info.txt
echo "libchiaking ${CORE_VERSION} (${CORE_COMMIT})" >> ${BUILD_DIR}/resources/build_info.txt
if [ "${AKIRA_PLATFORM}" = "ounce" ]; then
    echo "libounce ${OUNCE_SDK_VERSION}" >> ${BUILD_DIR}/resources/build_info.txt
    DEPS_INFO="${OUNCE_DEPS}"
else
    DEPS_INFO="${NX_DEPS}"
fi
for info in "${DEPS_INFO}"/*/BUILD-INFO; do
    [ -f "${info}" ] || continue
    echo "$(basename "$(dirname "${info}")") $(jq -r '.version' "${info}" 2>/dev/null || echo unknown)" >> ${BUILD_DIR}/resources/build_info.txt
done
echo "" >> ${BUILD_DIR}/resources/build_info.txt
echo "=== DevkitPro Packages ===" >> ${BUILD_DIR}/resources/build_info.txt
dkp-pacman -Q >> ${BUILD_DIR}/resources/build_info.txt
