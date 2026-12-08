# Build libplatformconfig from the sm8250 media HAL sources.
#
# hardware/qcom-caf/sm8250/media only builds it when QCPATH is set (never in
# Lineage), and Sony's stock Q blob only knows 16 of the 19 config keys the
# source OMX encoder/decoder ask for (vidc_disable_hdr,
# vidc_enc_quality_boost_enable and vidc_dec_output_rate are missing), which
# crashes media.codec. Configstore support is left out: nothing here uses it.

ifneq ($(filter pdx203 pdx204 pdx206,$(TARGET_DEVICE)),)

LOCAL_PATH := hardware/qcom-caf/sm8250/media/libplatformconfig

include $(CLEAR_VARS)

LOCAL_MODULE := libplatformconfig
LOCAL_VENDOR_MODULE := true

LOCAL_SRC_FILES := \
    PlatformConfig.cpp \
    ConfigParser.cpp \
    ConfigStore.cpp

LOCAL_C_INCLUDES := \
    external/expat/lib \
    $(LOCAL_PATH)/../mm-core/inc \
    $(LOCAL_PATH)/../mm-video-v4l2/vidc/common/inc

LOCAL_CFLAGS := \
    -O3 -fpic -fexceptions -D_ANDROID_ \
    -Wno-deprecated-declarations \
    -Wno-missing-field-initializers \
    -w

LOCAL_SHARED_LIBRARIES := \
    libexpat \
    liblog \
    libcutils \
    libutils

LOCAL_STATIC_LIBRARIES := libOmxVidcCommon

include $(BUILD_SHARED_LIBRARY)

endif
