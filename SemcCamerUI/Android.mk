LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := SemcCameraUI
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := $(LOCAL_MODULE).apk
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_SUFFIX := $(COMMON_ANDROID_PACKAGE_SUFFIX)
# Patched (see README.md): PlatformCapability.isManualSupported() no longer requires the
# Xperia 1/5 board (msmnile), which enables Sony's manual mode. That breaks Sony's signature,
# so the build signs it.
LOCAL_CERTIFICATE := platform
include $(BUILD_PREBUILT)
