#!/system/bin/sh
sleep 15

# Radios
svc wifi disable
svc bluetooth disable
svc data disable
settings put global airplane_mode_on 1
am broadcast -a android.intent.action.AIRPLANE_MODE --ez state true --user 0 2>/dev/null

# Acelerómetro Unisoc
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_x_en 2>/dev/null
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_y_en 2>/dev/null
echo 0 > /sys/devices/platform/sprd-sensorhub/iio:device0/scan_elements/in_accel_z_en 2>/dev/null
echo 0 > /sys/bus/iio/devices/iio:device0/buffer/enable 2>/dev/null
