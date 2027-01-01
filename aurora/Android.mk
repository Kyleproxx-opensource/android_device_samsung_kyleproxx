#
# Copyright (C) 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

LOCAL_PATH := $(call my-dir)

# Aurora Store, built from its latest source by build.sh. It looks for a new version
# in every build, as the date of the build is new each time, and only changes the apk
# when there is one.
aurora_apk := $(call intermediates-dir-for,ETC,aurora_source)/aurora.apk

$(aurora_apk): PRIVATE_SCRIPT := $(LOCAL_PATH)/build.sh
$(aurora_apk): $(LOCAL_PATH)/build.sh $(BUILD_DATETIME_FILE)
	@echo "Build Aurora Store: $@"
	$(hide) $(PRIVATE_SCRIPT) $@

.KATI_RESTAT: $(aurora_apk)

include $(CLEAR_VARS)
LOCAL_MODULE := privapp-permissions-aurora.xml
LOCAL_MODULE_CLASS := ETC
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_ETC)/permissions
LOCAL_SRC_FILES := $(LOCAL_MODULE)
include $(BUILD_PREBUILT)

include $(CLEAR_VARS)
LOCAL_MODULE := AuroraStore
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_SUFFIX := $(COMMON_ANDROID_PACKAGE_SUFFIX)
LOCAL_PREBUILT_MODULE_FILE := $(aurora_apk)
LOCAL_CERTIFICATE := testkey
LOCAL_PRIVILEGED_MODULE := true
LOCAL_REQUIRED_MODULES := privapp-permissions-aurora.xml
include $(BUILD_PREBUILT)

aurora_apk :=
