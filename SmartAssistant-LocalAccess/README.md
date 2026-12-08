### 项目介绍

本工程最初是吴老师的语音助手项目，开发板模式，本地鉴权版，来自QQ群友分享

QQ群666392809 开发板模式，本地鉴权版(鉴权在ESP32本地进行)

原项目https://github.com/MetaWu2077/Esp32_VoiceChat_LLMs

原项目代码中需要填写自己的wifi账号密码、申请的token（百度短语音合成）、自己的API Key和Secret Key（科大讯飞）

音乐播放都是用自己的服务器，相关代码在服务器目录里

### 项目衍生

本项目在原项目基础上进行了二次开发，增加了以下功能：

- [x] 简单 WiFi 配网，支持长按 3s 重新进入配网模式
- [x] 连接 WiFi 后自动更新百度 api token
- [x] 可播放远程服务器上的音乐
- [x] OTA 升级(需在服务器上放置version.txt文件和最新版固件)

### 已知问题

bug0：
对话功能：背诵两小儿辩日不流畅，中间会吞字，而且快点末尾的时候自动重启复位了

bug1：
首先在播放音乐的时候，有时候会感觉到播放是有卡顿的。
其次就是有时候播放过程中会有疑似掉线的行为？掉线后是重新从头开始播放音乐。
最后我不确定是电源波动、硬件连接、WiFi网络问题，还是说软件上代码有隐患导致内存空间不够？
我测试了直接播放服务器的音乐，会不会卡顿：
实验①不关闭对话功能，结果还是会卡顿；
实验②不初始化AI语音对话功能，结果还是会卡顿

播放服务器音乐时的log
xunfeiyun return message:
{"code":0,"message":"success","sid":"iat000dd4b2@dx1a1e33d9241b88d802","data":{"result":{"ws":[{"bg":198,"cw":[{"sc":0,"w":"。"}]}],"sn":2,"ls":true,"bg":0,"ed":0},"status":2}}
蓝���花。
status == 2
Connnection1 Closed
Start pending music:
https://music.greed03.ccwu.cc/蓝莲花.mp3
[646781][E][ssl_client.cpp:37] _handle_error(): [start_ssl_client():264]: (-32512) SSL - Memory allocation failed
[646782][E][WiFiClientSecure.cpp:144] connect(): start_ssl_client: -32512

播完服务器音乐后，试图按键与AI对话，结果还是无法再对话
https://music.greed03.ccwu.cc/蓝莲花.mp3
[1563043][E][ssl_client.cpp:37] _handle_error(): [start_ssl_client():264]: (-32512) SSL - Memory allocation failed
[1563043][E][WiFiClientSecure.cpp:144] connect(): start_ssl_client: -32512

Start recognition

Begin connect to server1......
Connnection1 Closed
Failed to connect to server1!
Start recognition

bug2：
无法打断音乐的播放，好像按键说话和播放音乐的功能同时在进行

bug3：
连续说话时无法自动裁剪字符串找到歌曲：
例如我一口气说完：唱歌了，welcome to New York
此时的日志是：
唱歌了，welcome to New York
xunfeiyun return message:
{"code":0,"message":"success","sid":"iat000d5de2@dx1a1e9e8cf2ad217802","data":{"result":{"ws":[{"bg":297,"cw":[{"sc":0,"w":"。"}]}],"sn":2,"ls":true,"bg":0,"ed":0},"status":2}}
唱歌了，welcome to New York。
status == 2
Connnection1 Closed
https://music.greed03.ccwu.cc/唱歌了，welcome to New York。.mp3
Start pending music:
https://music.greed03.ccwu.cc/唱歌了，welcome to New York。.mp3

bug4：
缺少异常处理，播放不存在的音乐，没有任何提示
连不上百度语音合成服务没有任何提示或重连的操作
[ 61041][E][Audio2.cpp:1004] connecttospeech(): Baidu access token is empty

### 解决方案

fix0：
系统复位
→ Audio2 URL Encode heap 越界
→ 已修复
明显吞句 / 掐尾
→ UTF-8硬切 + TTS段间切换过快
→ 当前基本修复
长回答无法完整播完
→ 当前两轮长文本均已完整播放
→ 继续压力测试
串口中的 ���
→ 尚未定位
→ 后续单独分析真实 bytes 和串口显示

现在是会说一段话，然后停顿一下，然后再说一段话

fix1：
fix2：
第一步： 取消空闲时每四分钟自动刷新鉴权。
第二步： 使用 NTP 同步 ESP32 系统时间，替代 getTimeFromServer()。
第三步： 每次需要建立 ASR 或大模型 WebSocket 时，生成新的鉴权 URL，彻底删除 urlTime 机制。
第四步： 完善 Audio2 的播放结束和按键中断资源释放，确保能够连续进行“点歌 → 播放 → 打断播放进行新的对话 → 再点歌”。
第五步： 单独优化 HTTPS 音乐缓冲和断流恢复，解决 [BUFFER LOW] 导致的卡顿

播放远程服务器音乐卡顿，夜晚卡顿明显，白天网速好不卡顿

fix3：
加了字符串裁剪的处理，得到正确的URL

fix4：
增加语音播放音乐不存在，以及开机获取百度token失败时，在对话开始时尝试重新获取百度token

### 补充

add1：侧边的按键功能，改为调节音量

### 测试记录

今天广州天气如何？
唱歌了
你的眼神
唱歌了，welcome to New York