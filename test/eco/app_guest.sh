#!/bin/bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin HOME=/tmp LANG=C.UTF-8
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs -o size=96m tmpfs /tmp
cd /tmp
echo XL_APP_BOOT
(
    set -eu
    unset DISPLAY WAYLAND_DISPLAY XL_TEST_DESKTOP
    mkdir -p /wayland /x11
    for name in wl-copy wl-paste zenity ; do ln -s /desktop-test /wayland/$name ; done
    for name in xclip kdialog ; do ln -s /desktop-test /x11/$name ; done
    /app
    /host
    /host2
    /platform
    export XL_TEST_CANCEL=0 XL_TEST_DESKTOP=1 XDG_CONFIG_HOME=/tmp/preferences
    WAYLAND_DISPLAY=wl-test PATH=/wayland /platform
    DISPLAY=:1 PATH=/x11 /platform
    XL_TEST_CANCEL=1 DISPLAY=:1 PATH=/x11 /platform
)
echo XL_APP_EXIT=$?
/bin/busybox poweroff -f
