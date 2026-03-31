#!/bin/bash

echo "=== Building LED Driver for Orange Pi CM4 ==="

# 编译驱动
echo "Compiling kernel module..."
make clean
make

if [ ! -f "led_driver.ko" ]; then
    echo "Error: Failed to compile driver"
    exit 1
fi

# 编译应用层程序
echo "Compiling user application..."
gcc -o led_app led_app.c -Wall

if [ ! -f "led_app" ]; then
    echo "Error: Failed to compile application"
    exit 1
fi

echo "Build successful!"

# 检查是否请求安装
if [ "$1" == "install" ]; then
    echo "Installing driver..."
    sudo rmmod led_driver 2>/dev/null
    sudo insmod led_driver.ko
    sleep 1
    
    # 创建设备节点（如果udev没有自动创建）
    if [ ! -e "/dev/ledctrl" ]; then
        MAJOR=$(grep ledctrl /proc/devices | awk '{print $1}')
        sudo mknod /dev/ledctrl c $MAJOR 0
    fi
    
    sudo chmod 666 /dev/ledctrl
    echo "Driver installed. Device node: /dev/ledctrl"
    ls -l /dev/ledctrl
fi

