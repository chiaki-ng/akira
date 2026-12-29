ARG BASE=ghcr.io/chiaki-ng/ounce@sha256:b9f40fb5cc875c3e62645d080d24d5b9e53d0f0723155ce5280bebfcd340548b
FROM ${BASE}

ARG OUNCE_DEPS_RELEASE=ounce-deps-241226
ARG OUNCE_DEPS_SHA256=b4a4b19e470e083e7890ae24c8b5115fb666879883e334d2143b6fc28c4f2368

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
