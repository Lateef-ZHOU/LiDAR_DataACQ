#!/bin/sh
# Exercise the installed script's start dispatch with a temporary stand-in tree.
# Windows Git Bash and unprivileged hosts use regular files for device nodes.
set -eu
source_script=${1:-board/workbench/boot/lidar-board-web.init}
storage_script=$(dirname "$source_script")/lidar-board-storage.init
root=$(mktemp -d)
trap 'rm -r "$root"' EXIT
mkdir -p "$root/app/app/board/workbench" "$root/app/app/http/cdl5" "$root/nodejs"     "$root/nginx" "$root/run" "$root/proc/7/fd" "$root/dev" "$root/etc/init.d" "$root/etc/rc5.d"
touch "$root/app/app/board/workbench/serve.mjs" "$root/app/app/http/cdl5/page.mjs"     "$root/run/root-image-ready" "$root/dev/cdl5_dma_proxy"
for exe in nginx/nginx nodejs/node app/lidar-temperature app/lidar-workbench app/lidar-laser; do
    printf '#!/bin/sh\nexit 0\n' > "$root/$exe"
    chmod +x "$root/$exe"
done
cat >"$root/etc/init.d/cdl33-boot-state" <<EOF
#!/bin/sh
test "\$1" = stop && test -e "$root/nginx-started" || exit 1
touch "$root/boot-state-stopped"
EOF
chmod +x "$root/etc/init.d/cdl33-boot-state"
# Storage sees a fake pre-mounted ext4 volume; any mount attempt fails.
mkdir -p "$root/persist/dropbear" "$root/data/emmc/power_spectrum"
printf 'fake key\n' > "$root/persist/dropbear/dropbear_rsa_host_key"
touch "$root/dev/mmcblk0p2"
printf '%s %s ext4 rw 0 0\n' "$root/dev/mmcblk0p2" "$root/data/emmc" > "$root/proc/mounts"
printf '%s\n' "$root/dev/mmcblk0p2" > "$root/data/emmc/.cdl33_emmc_ready"
sed -e 's|^PATH=.*||' \
    -e "s|/run/|$root/run/|g; s|/etc/|$root/etc/|g" \
    -e "s|/persist|$root/persist|g; s|/data/emmc|$root/data/emmc|g" \
    -e "s|/dev/disk/by-label/CDL33_DATA|$root/dev/mmcblk0p2|g" \
    -e "s| = /dev/mmcblk0p2| = $root/dev/mmcblk0p2|g" \
    -e "s|/proc/mounts|$root/proc/mounts|g" \
    -e 's/\[ -b /[ -f /; s/^[[:blank:]]*mount .*/    exit 97/' "$storage_script" > "$root/storage"
mkdir -p "$root/sbin" "$root/app/app/lib/modules"
cat >"$root/sbin/insmod" <<EOF
#!/bin/sh
test "\$#" -eq 1 && test "\$1" = "$root/app/app/lib/modules/cdl5-ctrl.ko" || exit 1
echo "\$1" >"$root/module-loaded"
touch "$root/dev/cdl5_ctrl"
EOF
chmod +x "$root/sbin/insmod"
sed -e "s|^PATH=.*||" \
    -e "s|^RUN=.*|RUN=$root/run|" \
    -e "s|^APP=.*|APP=$root/app|" \
    -e "s|^NODE=.*|NODE=$root/nodejs/node|" \
    -e "s|^NGINX=.*|NGINX=$root/nginx/nginx|" \
    -e "s|/run/root-image-ready|$root/run/root-image-ready|g" \
    -e "s|/etc/|$root/etc/|g" \
    -e "s|^NGINX_CONF=.*|NGINX_CONF=$root/nginx/nginx.conf|" \
    -e "s|/run/lidar-board-storage-ready|$root/run/lidar-board-storage-ready|g" \
    -e "s|/proc/\[0-9\]\*/fd/\*|$root/proc/[0-9]*/fd/*|g" \
    -e "s|/sbin/insmod|$root/sbin/insmod|g" \
    -e "s|/dev/cdl5_|$root/dev/cdl5_|g" \
    -e 's/\[ ! -c /[ ! -f /g; s/\[ -c /[ -f /g' "$source_script" > "$root/service"
touch "$root/app/app/lib/modules/cdl5-ctrl.ko"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/module-loaded"
test ! -e "$root/run/node.pid"

# Even with a storage marker, Web must refuse a residual S11 entry.
touch "$root/etc/rc5.d/S11cdl33-service"
touch "$root/run/lidar-board-storage-ready"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/module-loaded"
rm "$root/etc/rc5.d/S11cdl33-service" "$root/run/lidar-board-storage-ready"
sh "$root/storage" start
test -f "$root/run/lidar-board-storage-ready"

rm "$root/app/app/lib/modules/cdl5-ctrl.ko"
if sh "$root/service" start; then exit 1; fi
touch "$root/app/app/lib/modules/cdl5-ctrl.ko"
mv "$root/app/lidar-temperature" "$root/temperature-before"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/module-loaded"
mv "$root/temperature-before" "$root/app/lidar-temperature"
touch "$root/dev/cdl5_ctrl"
ln "$root/dev/cdl5_dma_proxy" "$root/proc/7/fd/12"
if sh "$root/service" start; then exit 1; fi
grep -q 'CDL5 DMA is already owned' "$root/run/start.log"
test ! -e "$root/run/node.pid"
test ! -e "$root/boot-state-stopped"
printf '%s\n' 'PASS: S09 preflight, S11 and storage marker guards, missing module/helper and occupied DMA guards'

# Simulate a fresh boot with an unowned DMA node and an unloaded module.
mv "$root/dev/cdl5_ctrl" "$root/ctrl-before"
mv "$root/proc/7/fd/12" "$root/fd-before"
touch "$root/app/app/lib/modules/cdl5-ctrl.ko"
cat >"$root/nodejs/node" <<EOF
#!/bin/sh
test "\$1" = "$root/app/app/board/workbench/serve.mjs" || exit 1
test "\$LD_LIBRARY_PATH" = "$root/app/lib" || exit 1
while [ "\$#" -gt 1 ] && [ "\$1" != --temperature-source ]; do shift; done
test "\$#" -gt 1 && test "\$2" = "$root/app/lidar-temperature" || exit 1
printf '%s\n' http://127.0.0.1:8780/
sleep 0.5
EOF
cat >"$root/nginx/nginx" <<EOF
#!/bin/sh
case "\$*" in *-t) exit 0;; esac
test -s "$root/run/node.pid" || exit 1
grep -qx http://127.0.0.1:8780/ "$root/run/workbench.log" || exit 1
touch "$root/nginx-started"
EOF
sh "$root/service" start
test "$(cat "$root/module-loaded")" = "$root/app/app/lib/modules/cdl5-ctrl.ko"
test -e "$root/nginx-started"
test -e "$root/boot-state-stopped"
# The fake Web child exits by design; wait before the trap cleans up.
attempts=0
while kill -0 "$(cat "$root/run/node.pid")" 2>/dev/null; do
    attempts=$((attempts + 1))
    test "$attempts" -lt 20
    sleep 0.1
done
printf '%s\n' 'PASS: release module loaded, fake Web reported readiness, fake nginx started'
