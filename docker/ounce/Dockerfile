ARG BASE=ghcr.io/chiaki-ng/ounce@sha256:b9f40fb5cc875c3e62645d080d24d5b9e53d0f0723155ce5280bebfcd340548b
FROM ${BASE}

ARG OUNCE_DEPS_RELEASE=ounce-deps-281126
ARG OUNCE_DEPS_SHA256=60351e882b4fd71bb7bf1c453c9df39f08df15d063b14c4d03668a465d700ad8

RUN apt-get update && apt-get install -y --no-install-recommends ninja-build jq && \
    rm -rf /var/lib/apt/lists/*

RUN dkp-pacman -Rdd --noconfirm switch-mbedtls && \
    test "$(readlink "${DEVKITPRO}/libnx")" = libounce

COPY scripts/docker /opt/akira-docker

RUN curl -fsSL -o /tmp/ounce-deps.tar.gz \
        "https://github.com/chiaki-ng/native-deps/releases/download/${OUNCE_DEPS_RELEASE}/build.tar.gz" \
    && echo "${OUNCE_DEPS_SHA256}  /tmp/ounce-deps.tar.gz" | sha256sum -c - \
    && mkdir -p /tmp/ounce-deps \
    && tar -xzf /tmp/ounce-deps.tar.gz -C /tmp/ounce-deps \
    && (cd /tmp/ounce-deps && sha256sum -c --quiet SHA256SUMS) \
    && bash /opt/akira-docker/install-ounce-deps.sh /tmp/ounce-deps \
    && rm -rf /tmp/ounce-deps.tar.gz /tmp/ounce-deps \
    && test -f "${DEVKITPRO}/portlibs/switch2/lib/libmbedtls.a"
