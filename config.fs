# The Wi-Fi service loads the driver, dhd.ko, and chooses its firmware
[vendor/bin/hw/android.hardware.wifi@1.0-service]
mode: 0755
user: AID_WIFI
group: AID_WIFI
caps: NET_ADMIN NET_RAW SYS_MODULE DAC_OVERRIDE
