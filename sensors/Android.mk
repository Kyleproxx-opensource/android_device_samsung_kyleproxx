LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := sensors.hawaii
LOCAL_PROPRIETARY_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := sensors.cpp
LOCAL_CFLAGS := -Wall -Werror
LOCAL_SHARED_LIBRARIES := liblog libcutils
include $(BUILD_SHARED_LIBRARY)

# Shows live readings: sensors_hawaii_test <module.so> [seconds]
include $(CLEAR_VARS)
LOCAL_MODULE := sensors_hawaii_test
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := tests/sensors_test.cpp
LOCAL_SHARED_LIBRARIES := libdl
include $(BUILD_EXECUTABLE)
