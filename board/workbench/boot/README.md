# Board Web startup and rollback

Install the packaged `lidar-board-storage.init` and `lidar-board-web.init`
as executable `/etc/init.d/lidar-board-storage` and
`/etc/init.d/lidar-board-web`. In the staged board image, set
`/etc/rc5.d/S09board-storage -> ../init.d/lidar-board-storage` and
`/etc/rc5.d/S12board-web -> ../init.d/lidar-board-web`. Keep the existing
watchdog and boot-state services; do not install or invoke the former S11
acquisition initializer.

S09 verifies the root image and persistent host key, then verifies the
`CDL33_DATA` volume at `/data/emmc` and creates the storage-ready marker.
Its expected block device, `/dev/mmcblk0p2`, is specific to this board image;
verify the label, source, ext4 mount and readiness file for the target before
reusing the script on another layout. Storage readiness is not ADC or JESD
readiness. S12 requires the storage marker and no active S11 startup entry,
then releases the existing boot-state indication after nginx starts.
Select a complete Web release with /root/apps/lidar-workbench-web-current, a
symlink to the release directory. Do not retarget it while the service is
running. Keep the previous verified Web release and its checksums intact.
The service retains the existing native Web CDL5, gimbal, temperature and laser
paths, and nginx. It does not use old network adapters as a fallback.
The Node executable is shared at `/root/apps/nodejs/node`; each selected
release carries its own native `lidar-workbench`, `lidar-temperature` and
`lidar-laser` executables at the release root. Stage their runtime libraries
together under the release's shared `lib/` directory
(`LD_LIBRARY_PATH="$APP/lib"`). There is no temperature-specific library
directory or dependency on the retired `/root/apps/lidar-temperature` directory.

A deployable release must include the existing, target-kernel-matched
cdl5-ctrl.ko in app/lib/modules/ (lib/modules/ below the CMake install prefix). Pass the trusted
existing module as CMake's LIDAR_CDL5_CTRL_MODULE when staging the Web release.
If the control device is absent and the packaged module is missing, startup fails. This does not rebuild or alter the kernel module. Its source
artifact, hash, board kernel compatibility, and install/boot readiness must be
verified before deployment.

Before migrating a boot image, back up its image and startup metadata; reconcile
the old auto-start entries in the staged image, not from this running service.
Preserve the existing watchdog and boot-state dependencies. Ensure that no
other service will open DMA or serial resources. Web startup refuses to launch
if the DMA node is already open; this check is not a lock against other
programs and does not stop arbitrary owners.
Verify the known boot order and exclusive ownership on the target, including
after reboot, before retiring the old image or source packages.

For Web rollback: stop the current Web service and verify both Web processes
and its acquisition children are stopped. With the service stopped, atomically
retarget the selector to a previous known-good Web release carrying the same
layout, verified module and compatible runtime/asset stack, then start the Web
service and check service readiness and device status. The old installed
selector/service layout and the release rollback are separate: an older
artifact that cannot run under this Web-only service is not a valid rollback
candidate. Keep the original image rollback unchanged until the Web-only
rollback has been verified on target.

## Staged boot image preflight

Do not run this cleanup on a booted board. In an unpacked, offline copy of
the target boot image, inventory `etc/rc?.d` and verify the exact relative
symlink targets before editing. The historical entries to check are:

| Link basename | Expected relative target |
| --- | --- |
| S12laser-bridge | ../init.d/laser-bridge |
| S13cdl5-bridge | ../init.d/cdl5-bridge |
| S14tcm232-bridge | ../init.d/tcm232-bridge |

If those named entries are exact symlink matches, omit those symlinks when
repacking the staged image. Do not remove a mismatched path or a regular
file; stop and reconcile it with the image manifest. Inventory shutdown
entries too: do not infer their names from the table. Leave the original
image, its manifest and rollback checksums intact. Verify the resulting
staged image starts S09 storage before S12 Web without S11, and inspect the
manifest for any other legacy auto-start path.
