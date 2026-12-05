# SemcCameraUI (Sony camera 2.6.A.0.11, from the stock 5 II)

Patched to enable Sony's manual photo mode, which 2.6 still contains but only offers when
`Build.BOARD` is `msmnile` (Xperia 1/5):

* `classes.dex` offset `0x63630a`, in `PlatformCapability.isManualSupported()`:
  `if-eqz v0, +3` (`38 00 03 00`) replaced by two `nop`s, so the method returns true.
* Dex SHA-1 and Adler-32 header fields recomputed, Sony's `META-INF` signature removed,
  zipaligned with `-p 4`. The build signs it with the platform key.

Same effect as setting the app's debug flag `KEY_DEBUG_ENABLE_MANUAL` (preferences file
`com.sonyericsson.android.camera.shared_preferences_debug`), which only works on non-user builds.
