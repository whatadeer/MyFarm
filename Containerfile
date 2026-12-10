# Builds myfarm.cia without installing devkitPro on the host.
#
#   podman build -t myfarm-builder -f Containerfile .
#   podman run --rm -v ${PWD}:/project myfarm-builder make cia
#
# devkitpro/devkitarm already ships devkitARM, libctru, and citro2d/citro3d -
# everything this project links against (no networking, so none of the
# curl/mbedtls/jansson/zlib ports are needed here).
#
# The two CIA-packaging tools it does NOT ship - makerom and bannertool -
# aren't in devkitPro's pacman repos at all, and their prebuilt GitHub
# release binaries are linked against a newer glibc/libstdc++ than this
# (Debian 12 bookworm-based) image has, so they're built from source here
# instead, against the same base image, to guarantee they'll actually run.
# Base image tag is pinned (devkitPro tags by build date) so builds are
# reproducible and Dependabot can bump it; keep both FROM lines in step.
# makerom/bannertool below are pinned by git tag - Dependabot cannot see
# those, so check their release pages when bumping.
FROM devkitpro/devkitarm:20260610 AS tools-builder

RUN git clone --depth 1 --recursive --branch makerom-v0.19.0 \
        https://github.com/profi200/Project_CTR.git /tmp/Project_CTR && \
    make -C /tmp/Project_CTR/makerom deps && \
    make -C /tmp/Project_CTR/makerom

RUN git clone --depth 1 --branch 1.2.3 \
        https://github.com/carstene1ns/3ds-bannertool.git /tmp/3ds-bannertool && \
    cmake -B /tmp/3ds-bannertool/build -S /tmp/3ds-bannertool -DCMAKE_BUILD_TYPE=Release && \
    cmake --build /tmp/3ds-bannertool/build

FROM devkitpro/devkitarm:20260610

COPY --from=tools-builder /tmp/Project_CTR/makerom/bin/makerom /opt/devkitpro/tools/bin/makerom
COPY --from=tools-builder /tmp/3ds-bannertool/build/bannertool /opt/devkitpro/tools/bin/bannertool

WORKDIR /project
