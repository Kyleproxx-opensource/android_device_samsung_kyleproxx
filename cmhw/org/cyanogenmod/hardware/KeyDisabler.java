/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package org.cyanogenmod.hardware;

import org.cyanogenmod.internal.util.FileUtils;

/** Turns the menu and back keys below the screen off while Android shows its own. */
public class KeyDisabler {

    private static final String PATH = "/sys/class/sec/sec_touchkey/keypad_enable";

    public static boolean isSupported() {
        return FileUtils.isFileWritable(PATH);
    }

    public static boolean isActive() {
        return "0".equals(FileUtils.readOneLine(PATH));
    }

    public static boolean setActive(boolean state) {
        return FileUtils.writeLine(PATH, state ? "0" : "1");
    }
}
