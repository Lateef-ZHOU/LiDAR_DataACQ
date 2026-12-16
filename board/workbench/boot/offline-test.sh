#!/bin/sh
# Exercise the installed script's start dispatch with a temporary stand-in tree.
# Windows Git Bash and unprivileged hosts use regular files for device nodes.
set -eu
source_script=${1:-board/workbench/boot/lidar-board-web.init}
root=$(mktemp -d)
trap 'rm -r "$root"' EXIT
mkdir -p "$root/app/app/board/workbench" "$root/app/app/http/cdl5" "$root/nodejs"     "$root/nginx" "$root/run" "$root/proc/7/fd" "$root/dev" "$root/init.d"
touch "$root/app/app/board/workbench/serve.mjs" "$root/app/app/http/cdl5/page.mjs"     "$root/run/root-image-ready" "$root/dev/cdl5_dma_proxy"
for exe in nginx/nginx nodejs/node app/lidar-temperature app/lidar-workbench app/lidar-laser; do
    printf '#!/bin/sh\nexit 0\n' > "$root/$exe"
    chmod +x "$root/$exe"
done
printf '#!/bin/sh\nprintf "called\\n" >> "%s/stopped"\n' "$root" > "$root/init.d/cdl33-service"
chmod +x "$root/init.d/cdl33-service"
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
    -e "s|/etc/init.d/cdl33-service|$root/init.d/cdl33-service|g" \
    -e "s|/proc/\[0-9\]\*/fd/\*|$root/proc/[0-9]*/fd/*|g" \
    -e "s|/sbin/insmod|$root/sbin/insmod|g" \
    -e "s|/dev/cdl5_|$root/dev/cdl5_|g" \
    -e 's/\[ ! -c /[ ! -f /g; s/\[ -c /[ -f /g' "$source_script" > "$root/service"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/stopped"
touch "$root/app/app/lib/modules/cdl5-ctrl.ko"
mv "$root/app/lidar-temperature" "$root/temperature-before"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/stopped"
mv "$root/temperature-before" "$root/app/lidar-temperature"
rm "$root/app/app/lib/modules/cdl5-ctrl.ko"
touch "$root/dev/cdl5_ctrl"
ln "$root/dev/cdl5_dma_proxy" "$root/proc/7/fd/12"
if sh "$root/service" start; then exit 1; fi
test -s "$root/stopped"
grep -q 'CDL5 DMA is already owned' "$root/run/start.log"
test ! -e "$root/run/node.pid"
printf '%s\n' 'PASS: missing module or missing release temperature helper leaves initialization owner running; foreign DMA owner prevents Web launch'


# Simulate a fresh boot with an unowned DMA node and an unloaded module.
mv "$root/dev/cdl5_ctrl" "$root/ctrl-before"
mv "$root/proc/7/fd/12" "$root/fd-before"
touch "$root/app/app/lib/modules/cdl5-ctrl.ko"
cat >"$root/nodejs/node" <<EOF
#!/bin/sh
test "\$1" = "$root/app/app/board/workbench/serve.mjs" || exit 1
test "\$LD_LIBRARY_PATH" = "$root/app/lib:$root/app/lib/temperature" || exit 1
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
test "$(wc -l < "$root/stopped" | tr -d ' ')" = 2
# The fake Web child exits by design; wait before the trap cleans up.
attempts=0
while kill -0 "$(cat "$root/run/node.pid")" 2>/dev/null; do
    attempts=$((attempts + 1))
    test "$attempts" -lt 20
    sleep 0.1
done
printf '%s\n' 'PASS: release module loaded, fake Web reported readiness, fake nginx started'
