ARG BASE=ghcr.io/chiaki-ng/devkita64@sha256:d78317fc386a2a5d56ad202aee38f3897e8ff727ea882d593045ca8ff8e01a17
FROM ${BASE}

ARG NX_DEPS_RELEASE=nx-deps-281126
ARG NX_DEPS_SHA256=20efb5167e769202724beddc87902c53812c93b2d00e32ef85d7ec5e73bab259
ARG NX_TOOLS_SHA256_X86_64=88fba36922a35d7a2be1d18001a7fbae297edb14de14df0ad3ff16b80a32dc09
ARG NX_TOOLS_SHA256_AARCH64=a8c1be3b30c763359e6c88b89c3e16ba5fc0a61f0dc9971faaea7b0843bafe97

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
