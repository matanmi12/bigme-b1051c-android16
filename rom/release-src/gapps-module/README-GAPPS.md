# b1051c-gapps (assembled on your computer)

This module is NOT part of the InKognito download. `python inkognito.py gapps` (or `install --gapps`) downloads
the MindTheGapps release named in `module.prop` from its official GitHub release page, checks its SHA-256 against
the value pinned in the installer, copies the files listed below out of it, adds the small InKognito files of this
folder (module skeleton, `system.prop`, `post-fs-data.sh`, the AOSP Provision `.replace` marker) and writes a Magisk
module zip next to your work files. The Google files are never modified; the four XML files are subsets of the
MindTheGapps originals (entries for packages not used here removed).

From MindTheGapps (system/ inside the module, same paths as in the MindTheGapps zip):

- product/priv-app/GmsCore, Phonesky, GoogleRestore; system_ext/priv-app/GoogleServicesFramework, SetupWizard
- product/overlay/GmsOverlay.apk, GmsSettingsProviderOverlay.apk
- product/lib64/libjni_latinimegoogle.so (swipe typing library of the HeliBoard keyboard)
- subsets of: product/etc/permissions/privapp-permissions-google-product.xml, system_ext/etc/permissions/privapp-permissions-google-system-ext.xml,
  product/etc/sysconfig/google.xml, google-hiddenapi-package-allowlist.xml, product/etc/default-permissions/default-permissions-google.xml

InKognito's own files: `META-INF/`, `module.prop`, `customize.sh`, `post-fs-data.sh` (privapp "log" mode; Factory
Reset Protection stays off: this is an unlocked-bootloader ROM that gets wiped and reflashed), `system.prop` (Setup
Wizard mode and light theme), `system/system_ext/priv-app/Provision/.replace` (hides AOSP Provision).

Remove: `adb shell su -c 'touch /data/adb/modules/b1051c-gapps/remove'` and restart. Disable instead of remove:
`touch /data/adb/modules/b1051c-gapps/disable`. Play Store updates of GMS/GSF/Play Store stay behind as user apps.
