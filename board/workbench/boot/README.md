# Board Web startup and rollback

The installed boot entry runs after the existing S11 hardware initialization.
Select a complete Web release with /root/apps/lidar-workbench-web-current, a
symlink to the release directory. Do not retarget it while the service is
running. Keep the previous verified Web release and its checksums intact.
The service retains the existing native Web CDL5, gimbal, temperature and laser
paths, and nginx. It does not use old network adapters as a fallback.
The Node executable is shared at `/root/apps/nodejs/node`; each selected
release carries its own native `lidar-workbench`, `lidar-temperature` and
`lidar-laser` executables at the release root. Stage their runtime libraries
under `lib/`; the boot script also searches `lib/temperature/` for the
temperature helper's libraries (`LD_LIBRARY_PATH="$APP/lib:$APP/lib/temperature"`).
No files under the retired `/root/apps/lidar-temperature` directory are needed.

A deployable release must include the existing, target-kernel-matched
cdl5-ctrl.ko in app/lib/modules/ (lib/modules/ below the CMake install prefix). Pass the trusted
existing module as CMake's LIDAR_CDL5_CTRL_MODULE when staging the Web release.
If no module is loaded and the packaged copy is missing, startup refuses to
stop the S11 owner. This does not rebuild or alter the kernel module. Its source
artifact, hash, board kernel compatibility, and install/boot readiness must be
verified before deployment.

Before migrating a boot image, back up its image and startup metadata; reconcile
the old auto-start entries in the staged image, not from this running service.
Keep S11 and the watchdog/init dependencies it needs. Ensure that no other
service will open the DMA or serial resources. On startup the Web entry stops
the known S11 service and refuses to launch if the DMA node is still open; this
check is not a lock against other programs and does not stop arbitrary owners.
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
staged image still includes the original S11 initializer and starts Web
after S11, and inspect the manifest for any other legacy auto-start path.
