LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := widevine_test
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := drm_test.cpp
LOCAL_CFLAGS := -Wall -Werror
LOCAL_SHARED_LIBRARIES := libbinder libutils libmedia liblog
include $(BUILD_EXECUTABLE)
