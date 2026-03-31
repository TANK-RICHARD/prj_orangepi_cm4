# 根据你的内核源码路径修改
KERN_DIR = /lib/modules/$(shell uname -r)/build

obj-m := led_driver.o

all:
	make -C $(KERN_DIR) M=$(PWD) modules

clean:
	make -C $(KERN_DIR) M=$(PWD) clean

# 安装驱动并创建设备节点
install:
	sudo insmod led_driver.ko
	sudo chmod 666 /dev/ledctrl

remove:
	sudo rmmod led_driver

