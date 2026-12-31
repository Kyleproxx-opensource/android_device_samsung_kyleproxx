glgps, Broadcom's GPS service, was built for Android 4.2. This library, loaded with LD_PRELOAD,
has the functions it doesn't find in newer versions.

Most of them are about sensors. glgps never calls these, as glconfig.xml has SensorsEnable="false",
but it doesn't start without them. They are empty, so that nothing here has to follow the changes
of Android's sensor code.

The library goes away with glgps itself, which calculates the position and is still closed.
