#!/bin/sh
# Wii U build, from Git Bash: sh tools/build_wiiu.sh   -> dist/wiiu/apps/MK8SaveEditor.wuhb
cd "$(dirname "$0")/.." && D=$(pwd) && PATH=/c/msys64/usr/bin:$PATH nice -n 19 /c/msys64/usr/bin/bash.exe -c "export DEVKITPRO=C:/msys64/opt/devkitpro DEVKITPPC=C:/msys64/opt/devkitpro/devkitPPC TMP=/tmp TEMP=/tmp TMPDIR=/tmp; cd '$D' && make dist"
