#!/bin/sh
# Exercise the installed script's start dispatch with a temporary stand-in tree.
# Windows Git Bash and unprivileged hosts use regular files for device nodes.
set -eu
source_script=${1:-board/workbench/boot/lidar-board-web.init}
root=$(mktemp -d)
trap 'rm -r "$root"' EXIT
mkdir -p "$root/app/app/board/workbench" "$root/app/app/http/cdl5" "$root/temp"     "$root/nginx" "$root/run" "$root/proc/7/fd" "$root/dev" "$root/init.d"
touch "$root/app/app/board/workbench/serve.mjs" "$root/app/app/http/cdl5/page.mjs"     "$root/run/root-image-ready" "$root/dev/cdl5_dma_proxy"
for exe in nginx/nginx temp/node temp/lidar-temperature app/lidar-workbench app/lidar-laser; do
    printf '#!/bin/sh\nexit 0\n' > "$root/$exe"
    chmod +x "$root/$exe"
done
printf '#!/bin/sh\nprintf "called\\n" >> "%s/stopped"\n' "$root" > "$root/init.d/cdl33-service"
chmod +x "$root/init.d/cdl33-service"
sed -e "s|^PATH=.*||" \
    -e "s|^RUN=.*|RUN=$root/run|" \
    -e "s|^APP=.*|APP=$root/app|" \
    -e "s|^TEMP=.*|TEMP=$root/temp|" \
    -e "s|^NGINX=.*|NGINX=$root/nginx/nginx|" \
    -e "s|/run/root-image-ready|$root/run/root-image-ready|g" \
    -e "s|/etc/init.d/cdl33-service|$root/init.d/cdl33-service|g" \
    -e "s|/proc/\[0-9\]\*/fd/\*|$root/proc/[0-9]*/fd/*|g" \
    -e "s|/dev/cdl5_|$root/dev/cdl5_|g" \
    -e 's/\[ ! -c /[ ! -f /g; s/\[ -c /[ -f /g' "$source_script" > "$root/service"
if sh "$root/service" start; then exit 1; fi
test ! -e "$root/stopped"
touch "$root/dev/cdl5_ctrl"
ln "$root/dev/cdl5_dma_proxy" "$root/proc/7/fd/12"
if sh "$root/service" start; then exit 1; fi
test -s "$root/stopped"
grep -q 'CDL5 DMA is already owned' "$root/run/start.log"
test ! -e "$root/run/node.pid"
printf '%s\n' 'PASS: missing module leaves initialization owner running; foreign DMA owner prevents Web launch'
