### 项目介绍

本工程最初是吴老师的语音助手项目的开发板模式本地鉴权版本，来自企鹅群友分享

QQ群666392809 开发板模式

原项目https://github.com/MetaWu2077/Esp32_VoiceChat_LLMs

代码中需要填写自己的wifi账号密码、申请的token（百度短语音合成）、自己的API Key和Secret Key（科大讯飞）

音乐播放都是用的自己的服务器，相关代码在服务器目录里。

鉴权在ESP32本地进行

### 项目衍生

本项目在原项目基础上进行了二次开发，增加了以下功能：

- [x] 简单 WiFi 配网
- [x] 连接 WiFi 后自动更新百度 api token
- [x] 可播放远程服务器上的音乐
- [ ] OTA 升级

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