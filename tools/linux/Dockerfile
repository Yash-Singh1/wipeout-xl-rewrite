# The Linux release's build machine (tools/release.py makes it): AlmaLinux 8, so that the program runs with any
# glibc from 2.28 on, with GCC 14 and the headers of what SDL3 loads when it starts (nothing of these is bundled).
ARG BASE
FROM ${BASE}
RUN dnf -y -q install epel-release && dnf -y -q --enablerepo=powertools install \
        ninja-build nasm squashfs-tools libcurl-devel \
        libX11-devel libXext-devel libXcursor-devel libXi-devel libXfixes-devel libXrandr-devel libXrender-devel \
        libXScrnSaver-devel libXtst-devel wayland-devel libxkbcommon-devel mesa-libGL-devel mesa-libEGL-devel \
        libdrm-devel mesa-libgbm-devel alsa-lib-devel pulseaudio-libs-devel jack-audio-connection-kit-devel \
        dbus-devel ibus-devel systemd-devel fribidi-devel \
    && dnf clean all
# libdecor (window borders on GNOME's Wayland): AlmaLinux 8 has none. SDL needs its header and its library's name,
# and looks the functions up when it starts: those of the oldest version, which every one has.
RUN curl -fsSL -o /tmp/libdecor.tar.gz https://gitlab.freedesktop.org/libdecor/libdecor/-/archive/0.1.1/libdecor-0.1.1.tar.gz \
    && echo "82adece5baeb6194292b0d1a91b4b3d10da41115f352a5e6c5844b20b88a0512  /tmp/libdecor.tar.gz" | sha256sum -c - \
    && mkdir /usr/include/libdecor-0 && tar -xzf /tmp/libdecor.tar.gz -C /usr/include/libdecor-0 --strip-components=2 \
           libdecor-0.1.1/src/libdecor.h && rm /tmp/libdecor.tar.gz \
    && gcc -shared -Wl,-soname,libdecor-0.so.0 -o /usr/lib64/libdecor-0.so -x c /dev/null \
    && printf 'Name: libdecor\nDescription: Window borders\nVersion: 0.1.1\nLibs: -ldecor-0\nCflags: -I/usr/include/libdecor-0\n' \
           > /usr/lib64/pkgconfig/libdecor-0.pc
ENV WIPEOUT_RELEASE_CONTAINER=1 HOME=/tmp
