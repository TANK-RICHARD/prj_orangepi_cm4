# 编译并安装
./build.sh install

# 命令行快速测试
sudo ./led_app on 5000      # 点亮5秒
sudo ./led_app off 2000     # 关闭2秒
sudo ./led_app blink 200 200 10  # 闪烁10次，每次200ms亮灭
sudo ./led_app demo         # 运行完整演示

# 交互模式
sudo ./led_app

