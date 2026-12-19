#!/bin/bash
# Controlled stand-ins for the desktop programs inside the offline test VM.
set -eu
case "${0##*/}" in
    wl-copy)
        test "$#" = 2 && test "$1" = --type && test "$2" = 'text/plain;charset=utf-8' || exit 2
        /bin/busybox cat > /tmp/text ;;
    wl-paste)
        test "$#" = 3 && test "$1" = --no-newline && test "$2" = --type && test "$3" = text || exit 2
        /bin/busybox cat /tmp/text ;;
    xclip)
        test "$#" = 5 && test "$1" = -selection && test "$2" = clipboard && test "$3" = -target && test "$4" = UTF8_STRING || exit 2
        case "$5" in
            -in) /bin/busybox cat > /tmp/text ;;
            -out) /bin/busybox cat /tmp/text ;;
            *) exit 3 ;;
        esac ;;
    zenity|kdialog)
        test "$#" = 1
        if [ "$XL_TEST_CANCEL" = 1 ]; then exit 1; fi
        test "$1" = --file-selection || test "$1" = --getopenfilename
        printf '/tmp/中文 文档.txt\n' ;;
    *) exit 4 ;;
esac
