# libril for the Broadcom modem library (libbrcm_ril.so) of kylepro and
# kyleprods. Based on hardware/ril/libril, see "libbrcm_ril.so" in ril.cpp for
# the differences.

LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
    ril.cpp \
    ril_event.cpp \
    RilSocket.cpp \
    RilSapSocket.cpp

LOCAL_SHARED_LIBRARIES := \
    liblog \
    libutils \
    libbinder \
    libcutils \
    libhardware_legacy \
    librilutils

LOCAL_STATIC_LIBRARIES := libprotobuf-c-nano-enable_malloc

# The library always handles both SIMs, kylepro only uses the first one.
LOCAL_CFLAGS := -DANDROID_MULTI_SIM -DANDROID_SIM_COUNT_2
LOCAL_C_INCLUDES := external/nanopb-c hardware/ril/include
LOCAL_EXPORT_C_INCLUDE_DIRS := hardware/ril/include

LOCAL_MODULE := libril
LOCAL_CLANG := true

include $(BUILD_SHARED_LIBRARY)
