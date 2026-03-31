#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/ioctl.h>
#include <linux/uaccess.h>
#include <linux/timer.h>
#include <linux/mutex.h>

#define DEVICE_NAME "ledctrl"
#define CLASS_NAME "led"

// Orange Pi CM4 物理引脚12 对应 GPIO 119 (GPIO3_C7)
// 计算方式: RK356X GPIO3_C7 = 3*32 + 2*8 + 7 = 96 + 16 + 7 = 119
#define GPIO_LED 119

// ioctl命令定义
#define LED_MAGIC 'L'
#define LED_ON _IOW(LED_MAGIC, 0, unsigned long)      // 点亮LED，参数为持续时间(ms)
#define LED_OFF _IOW(LED_MAGIC, 1, unsigned long)     // 关闭LED，参数为持续时间(ms)
#define LED_BLINK _IOW(LED_MAGIC, 2, struct blink_param) // 闪烁模式
#define LED_GET_STATUS _IOR(LED_MAGIC, 3, int)        // 获取当前状态

// 闪烁参数结构体
struct blink_param {
    unsigned long on_ms;   // 亮灯时长(毫秒)
    unsigned long off_ms;  // 灭灯时长(毫秒)
    int cycles;            // 循环次数，-1表示无限循环
};

// 设备私有数据结构
struct led_device {
    struct cdev cdev;
    struct class *class;
    struct device *device;
    struct timer_list timer;
    struct mutex lock;
    int gpio;
    int current_state;
    int blink_mode;
    struct blink_param blink_cfg;
    int blink_count;
};

static struct led_device *led_dev;
static dev_t dev_num;

// 定时器回调
static void led_timer_callback(struct timer_list *t)
{
    struct led_device *dev = from_timer(dev, t, timer);
    
    mutex_lock(&dev->lock);
    
    if (dev->blink_mode && dev->blink_cfg.cycles != 0) {
        dev->current_state = !dev->current_state;
        gpio_set_value(dev->gpio, dev->current_state);
        
        if (dev->current_state) {
            mod_timer(&dev->timer, jiffies + msecs_to_jiffies(dev->blink_cfg.on_ms));
        } else {
            mod_timer(&dev->timer, jiffies + msecs_to_jiffies(dev->blink_cfg.off_ms));
            
            if (dev->blink_cfg.cycles > 0) {
                dev->blink_count++;
                if (dev->blink_count >= dev->blink_cfg.cycles) {
                    dev->blink_mode = 0;
                    dev->current_state = 0;
                    gpio_set_value(dev->gpio, 0);
                    goto unlock;
                }
            }
        }
    } else {
        dev->current_state = !dev->current_state;
        gpio_set_value(dev->gpio, dev->current_state);
        dev->blink_mode = 0;
    }
    
unlock:
    mutex_unlock(&dev->lock);
}

static int led_open(struct inode *inode, struct file *file)
{
    file->private_data = led_dev;
    printk(KERN_INFO "LED device opened\n");
    return 0;
}

static int led_release(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "LED device closed\n");
    return 0;
}

static long led_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct led_device *dev = file->private_data;
    struct blink_param blink;
    unsigned long duration;
    int status;
    int ret = 0;
    
    mutex_lock(&dev->lock);
    
    switch (cmd) {
    case LED_ON:
        if (copy_from_user(&duration, (void __user *)arg, sizeof(unsigned long))) {
            ret = -EFAULT;
            break;
        }
        
        del_timer(&dev->timer);
        dev->blink_mode = 0;
        dev->current_state = 1;
        gpio_set_value(dev->gpio, 1);
        
        if (duration > 0) {
            mod_timer(&dev->timer, jiffies + msecs_to_jiffies(duration));
        }
        
        printk(KERN_INFO "LED ON for %lu ms (GPIO %d)\n", duration, dev->gpio);
        break;
        
    case LED_OFF:
        if (copy_from_user(&duration, (void __user *)arg, sizeof(unsigned long))) {
            ret = -EFAULT;
            break;
        }
        
        del_timer(&dev->timer);
        dev->blink_mode = 0;
        dev->current_state = 0;
        gpio_set_value(dev->gpio, 0);
        
        if (duration > 0) {
            mod_timer(&dev->timer, jiffies + msecs_to_jiffies(duration));
        }
        
        printk(KERN_INFO "LED OFF for %lu ms (GPIO %d)\n", duration, dev->gpio);
        break;
        
    case LED_BLINK:
        if (copy_from_user(&blink, (void __user *)arg, sizeof(struct blink_param))) {
            ret = -EFAULT;
            break;
        }
        
        if (blink.on_ms == 0 || blink.off_ms == 0) {
            ret = -EINVAL;
            break;
        }
        
        dev->blink_cfg = blink;
        dev->blink_count = 0;
        dev->blink_mode = 1;
        dev->current_state = 1;
        gpio_set_value(dev->gpio, 1);
        mod_timer(&dev->timer, jiffies + msecs_to_jiffies(blink.on_ms));
        
        printk(KERN_INFO "LED blink: on=%lu ms, off=%lu ms, cycles=%d (GPIO %d)\n",
               blink.on_ms, blink.off_ms, blink.cycles, dev->gpio);
        break;
        
    case LED_GET_STATUS:
        status = dev->current_state;
        mutex_unlock(&dev->lock);
        if (copy_to_user((void __user *)arg, &status, sizeof(int))) {
            return -EFAULT;
        }
        return 0;
        
    default:
        ret = -EINVAL;
    }
    
    mutex_unlock(&dev->lock);
    return ret;
}

static struct file_operations led_fops = {
    .owner = THIS_MODULE,
    .open = led_open,
    .release = led_release,
    .unlocked_ioctl = led_ioctl,
};

static int __init led_init(void)
{
    int ret;
    
    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        printk(KERN_ERR "Failed to allocate device number\n");
        return ret;
    }
    
    led_dev = kzalloc(sizeof(struct led_device), GFP_KERNEL);
    if (!led_dev) {
        ret = -ENOMEM;
        goto fail_alloc;
    }
    
    mutex_init(&led_dev->lock);
    timer_setup(&led_dev->timer, led_timer_callback, 0);
    
    led_dev->gpio = GPIO_LED;
    
    // 请求GPIO
    ret = gpio_request(led_dev->gpio, "led_gpio");
    if (ret) {
        printk(KERN_ERR "Failed to request GPIO %d, error %d\n", led_dev->gpio, ret);
        printk(KERN_ERR "Check: cat /sys/kernel/debug/gpio | grep gpio-%d\n", led_dev->gpio);
        goto fail_gpio_request;
    }
    
    ret = gpio_direction_output(led_dev->gpio, 0);
    if (ret) {
        printk(KERN_ERR "Failed to set GPIO %d direction, error %d\n", led_dev->gpio, ret);
        goto fail_gpio_dir;
    }
    
    led_dev->current_state = 0;
    led_dev->blink_mode = 0;
    
    cdev_init(&led_dev->cdev, &led_fops);
    led_dev->cdev.owner = THIS_MODULE;
    ret = cdev_add(&led_dev->cdev, dev_num, 1);
    if (ret) {
        printk(KERN_ERR "Failed to add cdev\n");
        goto fail_cdev;
    }
    
    led_dev->class = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(led_dev->class)) {
        ret = PTR_ERR(led_dev->class);
        goto fail_class;
    }
    
    led_dev->device = device_create(led_dev->class, NULL, dev_num, NULL, DEVICE_NAME);
    if (IS_ERR(led_dev->device)) {
        ret = PTR_ERR(led_dev->device);
        goto fail_device;
    }
    
    printk(KERN_INFO "LED driver loaded: GPIO=%d, device=/dev/%s\n", 
           led_dev->gpio, DEVICE_NAME);
    return 0;
    
fail_device:
    class_destroy(led_dev->class);
fail_class:
    cdev_del(&led_dev->cdev);
fail_cdev:
fail_gpio_dir:
    gpio_free(led_dev->gpio);
fail_gpio_request:
    kfree(led_dev);
fail_alloc:
    unregister_chrdev_region(dev_num, 1);
    return ret;
}

static void __exit led_exit(void)
{
    del_timer_sync(&led_dev->timer);
    gpio_set_value(led_dev->gpio, 0);
    gpio_free(led_dev->gpio);
    device_destroy(led_dev->class, dev_num);
    class_destroy(led_dev->class);
    cdev_del(&led_dev->cdev);
    unregister_chrdev_region(dev_num, 1);
    kfree(led_dev);
    
    printk(KERN_INFO "LED driver unloaded\n");
}

module_init(led_init);
module_exit(led_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Orange Pi CM4 Developer");
MODULE_DESCRIPTION("GPIO LED Control Driver for Orange Pi CM4");

