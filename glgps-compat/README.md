glgps, Broadcom's GPS service, was built for Android 4.2. This library has
the functions it doesn't find in newer versions. It is called libstlport as glgps loads a library of
that name, of which it needs no more than the two functions for memory.

Most of the others are about sensors. glgps never calls these, as glconfig.xml has SensorsEnable="false",
but it doesn't start without them. They are empty, so that nothing here has to follow the changes
of Android's sensor code.

The library goes away with glgps itself, which calculates the position and is still closed.
