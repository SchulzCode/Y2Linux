#!/bin/sh
# Build the lab module y2_gstream (or a renamed copy) for the running test kernel, on the Mac, in Docker.
#   scripts/gpio-dma/build-module.sh [GSMOD-name]      -> scripts/gpio-dma/<name>.ko   (default name: y2_gstream)
# Uses the cached Alpine toolchain in volume y2build-cache (environment/, sources/linux-6.18) and the kernel output tree of the
# running kernel in volume y2lab-kernel (6.18.56-y2linux-1.0.0-beta.9.3.39; the module refuses any other release).
# Needs --privileged for the bind mounts + chroot. Same recipe as docs/dac-full-potential.md ("make -C /src O=/build/kernel M=/labmod").
set -e
cd "$(dirname "$0")"
NAME=${1:-y2_gstream}
docker run --rm --privileged -v y2build-cache:/c -v y2lab-kernel:/k -v "$PWD":/labsrc alpine:3.21 sh -c '
set -e
E=/c/environment
mkdir -p $E/src $E/build/kernel $E/labmod $E/proc $E/dev
mount --bind /c/sources/linux-6.18 $E/src
mount --bind /k/kernel $E/build/kernel
mount --bind /labsrc $E/labmod
mount -t proc proc $E/proc
mount --bind /dev $E/dev
chroot $E /bin/sh -c "cd /labmod && make -C /src O=/build/kernel M=/labmod ARCH=arm LLVM=1 GSMOD='"$NAME"' modules 2>&1 | tail -25"
chroot $E /bin/sh -c "modinfo /labmod/'"$NAME"'.ko 2>/dev/null | grep -E \"^(vermagic|name)\" || true"
umount -l $E/dev $E/proc $E/labmod $E/build/kernel $E/src || true
'
ls -la "$NAME.ko"
