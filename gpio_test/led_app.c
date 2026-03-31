#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <errno.h>

// 必须与驱动中定义的一致
#define LED_MAGIC 'L'
#define LED_ON _IOW(LED_MAGIC, 0, unsigned long)
#define LED_OFF _IOW(LED_MAGIC, 1, unsigned long)
#define LED_BLINK _IOW(LED_MAGIC, 2, struct blink_param)
#define LED_GET_STATUS _IOR(LED_MAGIC, 3, int)

// 闪烁参数结构体
struct blink_param {
    unsigned long on_ms;   // 亮灯时长(毫秒)
    unsigned long off_ms;  // 灭灯时长(毫秒)
    int cycles;            // 循环次数，-1表示无限循环
};

#define DEVICE_PATH "/dev/ledctrl"

// 打开设备
int led_open_device(void)
{
    int fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0) {
        perror("Failed to open LED device");
        printf("Please check if driver is loaded: lsmod | grep led_driver\n");
        printf("And device node exists: ls -l /dev/ledctrl\n");
    }
    return fd;
}

// 点亮LED指定时长，duration_ms=0表示常亮
int led_on(int fd, unsigned long duration_ms)
{
    int ret = ioctl(fd, LED_ON, &duration_ms);
    if (ret < 0) {
        perror("LED_ON ioctl failed");
        return -1;
    }
    printf("LED ON (duration: %lu ms)\n", duration_ms);
    return 0;
}

// 关闭LED指定时长，duration_ms=0表示常灭
int led_off(int fd, unsigned long duration_ms)
{
    int ret = ioctl(fd, LED_OFF, &duration_ms);
    if (ret < 0) {
        perror("LED_OFF ioctl failed");
        return -1;
    }
    printf("LED OFF (duration: %lu ms)\n", duration_ms);
    return 0;
}

// 设置闪烁模式
int led_blink(int fd, unsigned long on_ms, unsigned long off_ms, int cycles)
{
    struct blink_param param = {
        .on_ms = on_ms,
        .off_ms = off_ms,
        .cycles = cycles
    };
    
    int ret = ioctl(fd, LED_BLINK, &param);
    if (ret < 0) {
        perror("LED_BLINK ioctl failed");
        return -1;
    }
    
    if (cycles < 0) {
        printf("LED blinking: ON=%lu ms, OFF=%lu ms, infinite cycles\n", on_ms, off_ms);
    } else {
        printf("LED blinking: ON=%lu ms, OFF=%lu ms, %d cycles\n", on_ms, off_ms, cycles);
    }
    return 0;
}

// 获取LED当前状态
int led_get_status(int fd)
{
    int status;
    int ret = ioctl(fd, LED_GET_STATUS, &status);
    if (ret < 0) {
        perror("LED_GET_STATUS ioctl failed");
        return -1;
    }
    printf("LED current status: %s\n", status ? "ON" : "OFF");
    return status;
}

// 演示函数：各种控制模式
void demo_mode(int fd)
{
    printf("\n=== LED Control Demo ===\n\n");
    
    // 1. 点亮2秒后自动关闭
    printf("1. Turn ON for 2 seconds...\n");
    led_on(fd, 2000);
    sleep(3); // 等待执行完成
    
    // 2. 关闭1秒后自动开启
    printf("\n2. Turn OFF for 1 second...\n");
    led_off(fd, 1000);
    sleep(2);
    
    // 3. 闪烁5次：亮500ms，灭500ms
    printf("\n3. Blink 5 times (500ms on, 500ms off)...\n");
    led_blink(fd, 500, 500, 5);
    sleep(6); // 等待闪烁完成
    
    // 4. 快速闪烁3秒（无限循环，手动停止）
    printf("\n4. Fast blink for 3 seconds (100ms on, 100ms off)...\n");
    led_blink(fd, 100, 100, -1);
    sleep(3);
    
    // 停止闪烁（通过设置常亮或常灭）
    printf("\n5. Stop blinking and turn OFF\n");
    led_off(fd, 0);
    
    printf("\n=== Demo completed ===\n");
}

// 命令行交互模式
void interactive_mode(int fd)
{
    int choice;
    unsigned long duration, on_time, off_time;
    int cycles;
    
    while (1) {
        printf("\n--- LED Control Menu ---\n");
        printf("1. Turn ON (specify duration in ms, 0=forever)\n");
        printf("2. Turn OFF (specify duration in ms, 0=forever)\n");
        printf("3. Blink mode\n");
        printf("4. Get current status\n");
        printf("5. Run demo sequence\n");
        printf("0. Exit\n");
        printf("Choice: ");
        
        if (scanf("%d", &choice) != 1) {
            while (getchar() != '\n'); // 清空输入缓冲区
            continue;
        }
        
        switch (choice) {
        case 1:
            printf("Enter ON duration (ms): ");
            scanf("%lu", &duration);
            led_on(fd, duration);
            break;
            
        case 2:
            printf("Enter OFF duration (ms): ");
            scanf("%lu", &duration);
            led_off(fd, duration);
            break;
            
        case 3:
            printf("Enter ON time (ms): ");
            scanf("%lu", &on_time);
            printf("Enter OFF time (ms): ");
            scanf("%lu", &off_time);
            printf("Enter cycles (-1=infinite): ");
            scanf("%d", &cycles);
            led_blink(fd, on_time, off_time, cycles);
            break;
            
        case 4:
            led_get_status(fd);
            break;
            
        case 5:
            demo_mode(fd);
            break;
            
        case 0:
            printf("Exiting...\n");
            return;
            
        default:
            printf("Invalid choice\n");
        }
    }
}

int main(int argc, char *argv[])
{
    int fd;
    
    // 打开设备
    fd = led_open_device();
    if (fd < 0) {
        return 1;
    }
    
    printf("LED control device opened successfully\n");
    
    // 如果有命令行参数，执行单次操作
    if (argc > 1) {
        if (strcmp(argv[1], "on") == 0) {
            unsigned long duration = (argc > 2) ? atoi(argv[2]) : 0;
            led_on(fd, duration);
        }
        else if (strcmp(argv[1], "off") == 0) {
            unsigned long duration = (argc > 2) ? atoi(argv[2]) : 0;
            led_off(fd, duration);
        }
        else if (strcmp(argv[1], "blink") == 0 && argc >= 4) {
            int cycles = (argc > 4) ? atoi(argv[4]) : -1;
            led_blink(fd, atoi(argv[2]), atoi(argv[3]), cycles);
        }
        else if (strcmp(argv[1], "status") == 0) {
            led_get_status(fd);
        }
        else if (strcmp(argv[1], "demo") == 0) {
            demo_mode(fd);
        }
        else {
            printf("Usage: %s [on|off|blink|status|demo] [args...]\n", argv[0]);
            printf("  on [duration_ms]     - Turn LED on\n");
            printf("  off [duration_ms]    - Turn LED off\n");
            printf("  blink on_ms off_ms [cycles] - Blink LED\n");
            printf("  status               - Get LED status\n");
            printf("  demo                 - Run demo sequence\n");
        }
    } else {
        // 无参数时进入交互模式
        interactive_mode(fd);
    }
    
    close(fd);
    return 0;
}

