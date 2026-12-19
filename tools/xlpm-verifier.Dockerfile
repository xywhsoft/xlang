# Build with --network=none from a clean context containing only sdk/.
# BASE must be a preloaded Linux amd64 image with Python 3, GNU timeout and
# the shared libraries required by the chosen XL/Clang distribution.
ARG BASE
FROM ${BASE}
COPY --chown=0:0 sdk/ /opt/xlang/
ENV PATH="/opt/xlang:/usr/bin:/bin" HOME="/tmp" LANG="C.UTF-8"
USER 65534:65534
WORKDIR /tmp
RUN test -x /usr/bin/timeout && test -x /usr/bin/python3 && \
    test -x /opt/xlang/xl && test -x /opt/xlang/xlpm && \
    test -r /opt/xlang/toolchains/targets
