ARG BASE=ghcr.io/chiaki-ng/devkita64@sha256:d78317fc386a2a5d56ad202aee38f3897e8ff727ea882d593045ca8ff8e01a17
FROM ${BASE}

ARG NX_DEPS_RELEASE=nx-deps-241226
ARG NX_DEPS_SHA256=8324f19b6a27352356f8c7af66d964e2be47e01f78665d81a690397a3e041dd1
ARG NX_TOOLS_SHA256_X86_64=481f7e19b73efb7574c4dc214b5fb73b83f3c37d3acc65941432e848318268c5
ARG NX_TOOLS_SHA256_AARCH64=46cb9a1e9a1988e0d625234ec7eb7835cc44cda9d871ae856cc8c06b9132dad2

RUN for package in switch-ffmpeg switch-libmpv switch-curl switch-sdl2 switch-libjson-c switch-libopus switch-mbedtls; do \
        dkp-pacman -Rdd --noconfirm "$package" || true; \
    done

COPY scripts/docker /opt/akira-docker

RUN curl -fsSL -o /tmp/nx-deps.tar.gz \
        "https://github.com/chiaki-ng/native-deps/releases/download/${NX_DEPS_RELEASE}/build.tar.gz" \
    && echo "${NX_DEPS_SHA256}  /tmp/nx-deps.tar.gz" | sha256sum -c - \
    && mkdir -p /tmp/nx-deps-pool \
    && tar -xzf /tmp/nx-deps.tar.gz -C /tmp/nx-deps-pool \
    && (cd /tmp/nx-deps-pool && sha256sum -c --quiet SHA256SUMS) \
    && bash /opt/akira-docker/install-nx-deps.sh pool /tmp/nx-deps-pool \
    && rm -rf /tmp/nx-deps.tar.gz /tmp/nx-deps-pool

RUN case "$(uname -m)" in \
        x86_64) sha="${NX_TOOLS_SHA256_X86_64}" ;; \
        aarch64) sha="${NX_TOOLS_SHA256_AARCH64}" ;; \
        *) echo "no nx host tools for $(uname -m)" >&2; exit 1 ;; \
    esac \
    && curl -fsSL -o /tmp/nx-tools.tar.gz \
        "https://github.com/chiaki-ng/native-deps/releases/download/${NX_DEPS_RELEASE}/tools-$(uname -m).tar.gz" \
    && echo "${sha}  /tmp/nx-tools.tar.gz" | sha256sum -c - \
    && mkdir -p /tmp/nx-tools \
    && tar -xzf /tmp/nx-tools.tar.gz -C /tmp/nx-tools \
    && (cd /tmp/nx-tools && sha256sum -c --quiet SHA256SUMS) \
    && install -m 755 /tmp/nx-tools/bin/uam /opt/devkitpro/tools/bin/uam \
    && rm -rf /tmp/nx-tools.tar.gz /tmp/nx-tools

ENV NX_DEPS=/opt/nx-deps
