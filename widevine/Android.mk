LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := widevine_test
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := drm_test.cpp
LOCAL_CFLAGS := -Wall -Werror
LOCAL_SHARED_LIBRARIES := libbinder libutils libmediadrm liblog
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := widevine_playtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := play_test.cpp
LOCAL_CFLAGS := -Wall -Werror
LOCAL_C_INCLUDES := frameworks/av/media/ndk/include
LOCAL_SHARED_LIBRARIES := libmediandk libgui libui libutils libbinder libandroid liblog
include $(BUILD_EXECUTABLE)
