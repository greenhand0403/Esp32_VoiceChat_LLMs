#include <Arduino.h>
#include "base64.h"
#include "WiFi.h"
#include <WiFiClientSecure.h>
#include "HTTPClient.h"
#include "Audio1.h"
#include "Audio2.h"
#include <ArduinoJson.h>
#include <ArduinoWebsockets.h>
#include <Preferences.h>
#include <WebServer.h>
#include <HTTPUpdate.h>
#include <esp_ota_ops.h>
#include <esp_heap_caps.h>
#include <time.h>
using namespace websockets;
#define FW_VERSION "2.0.1"

#define key 0
#define ADC 32
#define led3 2
#define led2 18
#define led1 19
const char *wifiData[][2] = {
    // {"jzai", "111222333"},
    {"ChinaNet-Chu", "p2nqghe7"}, // 替换为自己常用的wifi名和密码
    // 继续添加需要的 Wi-Fi 名称和密码
};
// 配网模式标志
bool provisioningMode = false;
bool pendingMusicPlay = false;
String pendingMusicURL = "";
// 当前是否处于一轮远程音乐播放会话中
bool musicSessionActive = false;

String APPID = ""; // 自己的星火大模型账号参数
String APIKey = "";
String APISecret = "";

// String xfyunAppID = "";
// String xfyunAPIKey = "";
// String xfyunAPISecret = "";

String baiduAppID = "";
String baiduAPIKey = "";
String baiduSecret = "";
String baiduAccessToken = "";
const char *OTA_URL = "https://music.greed03.ccwu.cc/firmware.bin";
const char *MUSIC_URL = "https://music.greed03.ccwu.cc/";
const char *VERSION_URL = "https://music.greed03.ccwu.cc/version.txt";
bool ledstatus = true;
bool startPlay = false;
bool lastsetence = false;
bool isReady = false;

unsigned long pushTime = 0;
// 对话状态记录
int mainStatus = 0;
int receiveFrame = 0;
int noise = 50;
// HTTPClient https;

unsigned long ttsIdleTime = 0;
bool ttsWasPlaying = false;

bool llmResponseFinished = false;

bool musicNotFound = false;

int volume = 100;

hw_timer_t *timer = NULL;

uint8_t adc_start_flag = 0;
uint8_t adc_complete_flag = 0;

Audio1 audio1;
Audio2 audio2(false, 3, I2S_NUM_1); // 构造时可能申请音频缓冲区

#define I2S_DOUT 25 // MAX98357A DIN
#define I2S_BCLK 27 // BCLK
#define I2S_LRC 26  // LRC

void gain_token(void);
void getText(String role, String content);
void checkLen(JsonArray textArray);
int getLength(JsonArray textArray);
float calculateRMS(uint8_t *buffer, int bufferSize);
void ConnServer();
void ConnServer1();
bool getBaiduAccessToken();

DynamicJsonDocument doc(4000);
JsonArray text = doc.to<JsonArray>();

String url = "";
String url1 = "";
String Date = "";
DynamicJsonDocument gen_params(const char *appid, const char *domain);

String askquestion = "";
String Answer = "";

const char *appId1 = "36513556"; // 替换为自己的星火大模型参数
const char *domain1 = "4.0Ultra";
const char *websockets_server = "ws://spark-api.xf-yun.com/v4.0/chat";
// const char *websockets_server = "ws://spark-api.xf-yun.com/v3.1/chat";
const char *websockets_server1 = "ws://ws-api.xfyun.cn/v2/iat";
using namespace websockets;

WebsocketsClient webSocketClient;
WebsocketsClient webSocketClient1;

int loopcount = 0;

Preferences preferences;
WebServer server(80);

int findSafeSplit(const String &s, int maxBytes)
{
    const char *marks[] = {
        "。", "！", "？",
        "；", "\n",
        "，", ",", "."};

    int bestPos = -1;
    int bestLen = 0;

    // 优先在 maxBytes 范围内找完整标点
    for (int m = 0; m < sizeof(marks) / sizeof(marks[0]); m++)
    {
        int markLen = strlen(marks[m]);
        int pos = s.indexOf(marks[m]);

        while (pos >= 0 && pos < maxBytes)
        {
            if (pos + markLen > bestPos + bestLen)
            {
                bestPos = pos;
                bestLen = markLen;
            }

            pos = s.indexOf(marks[m], pos + markLen);
        }
    }

    if (bestPos >= 0)
        return bestPos + bestLen;

    // 找不到标点：退到 UTF-8 字符边界
    int cut = min(maxBytes, (int)s.length());

    while (cut > 0 &&
           cut < s.length() &&
           (((uint8_t)s[cut] & 0xC0) == 0x80))
    {
        cut--;
    }

    return cut;
}

void onMessageCallback(WebsocketsMessage message)
{
    StaticJsonDocument<4096> jsonDocument;
    DeserializationError error = deserializeJson(jsonDocument, message.data());

    if (!error)
    {
        int code = jsonDocument["header"]["code"];
        if (code != 0)
        {
            Serial.print("sth is wrong: ");
            Serial.println(code);
            Serial.println(message.data());
            webSocketClient.close();
        }
        else
        {
            receiveFrame++;
            Serial.print("receiveFrame:");
            Serial.println(receiveFrame);
            JsonObject choices = jsonDocument["payload"]["choices"];
            int status = choices["status"];
            const char *content = choices["text"][0]["content"];
            Serial.println(content);
            Answer += content;
            String answer = "";
            if (Answer.length() >= 120 && audio2.isplaying == 0)
            {
                int splitPos = findSafeSplit(Answer, 120);

                if (splitPos > 0)
                {
                    String answer = Answer.substring(0, splitPos);
                    Answer = Answer.substring(splitPos);

                    Serial.print("[TTS SPLIT] bytes=");
                    Serial.println(answer.length());

                    Serial.print("answer: ");
                    Serial.println(answer);

                    Serial.print("remain: ");
                    Serial.println(Answer);

                    audio2.connecttospeech(answer.c_str(), "zh");

                    startPlay = true;
                }
            }

            if (status == 2)
            {
                llmResponseFinished = true;
                getText("assistant", Answer);
                if (Answer.length() <= 80 && (audio2.isplaying == 0))
                {
                    // getText("assistant", Answer);
                    audio2.connecttospeech(Answer.c_str(), "zh");
                }
            }
        }
    }
}

void onEventsCallback(WebsocketsEvent event, String data)
{
    if (event == WebsocketsEvent::ConnectionOpened)
    {
        Serial.println("Send message to server0!");
        DynamicJsonDocument jsonData = gen_params(APPID.c_str(), domain1);
        String jsonString;
        serializeJson(jsonData, jsonString);
        Serial.println(jsonString);
        webSocketClient.send(jsonString);
    }
    else if (event == WebsocketsEvent::ConnectionClosed)
    {
        Serial.println("Connnection0 Closed");
        if (!llmResponseFinished)
        {
            Serial.println(
                "[LLM ERROR] WebSocket closed before status=2!");
        }

        Serial.print("[LLM CLOSE DATA] ");
        Serial.println(data);
    }
    else if (event == WebsocketsEvent::GotPing)
    {
        Serial.println("Got a Ping!");
    }
    else if (event == WebsocketsEvent::GotPong)
    {
        Serial.println("Got a Pong!");
    }
}

void onMessageCallback1(WebsocketsMessage message)
{
    StaticJsonDocument<4096> jsonDocument;
    DeserializationError error = deserializeJson(jsonDocument, message.data());

    if (!error)
    {
        int code = jsonDocument["code"];
        if (code != 0)
        {
            Serial.println(code);
            Serial.println(message.data());
            webSocketClient1.close();
        }
        else
        {
            Serial.println("xunfeiyun return message:");
            Serial.println(message.data());
            JsonArray ws = jsonDocument["data"]["result"]["ws"].as<JsonArray>();

            for (JsonVariant i : ws)
            {
                for (JsonVariant w : i["cw"].as<JsonArray>())
                {
                    askquestion += w["w"].as<String>();
                }
            }
            Serial.println(askquestion);
            int status = jsonDocument["data"]["status"];
            if (status == 2)
            {
                Serial.println("status == 2");
                webSocketClient1.close();
                if (askquestion == "")
                {
                    askquestion = "sorry, i can't hear you";
                    audio2.connecttospeech(askquestion.c_str(), "zh");
                }
                else if (askquestion.startsWith("唱歌了") ||
                         askquestion.startsWith("唱歌啦"))
                {
                    String songName;

                    if (askquestion.startsWith("唱歌了"))
                        songName = askquestion.substring(String("唱歌了").length());
                    else
                        songName = askquestion.substring(String("唱歌啦").length());

                    songName.trim();

                    // 去掉命令和歌名之间可能存在的逗号
                    if (songName.startsWith("，"))
                        songName = songName.substring(String("，").length());
                    else if (songName.startsWith(","))
                        songName = songName.substring(1);

                    songName.trim();

                    // 去掉 ASR 自动补在结尾的标点
                    if (songName.endsWith("。"))
                        songName.remove(songName.length() - String("。").length());
                    else if (songName.endsWith("！") || songName.endsWith("？"))
                        songName.remove(songName.length() - 3);
                    else if (songName.endsWith(".") ||
                             songName.endsWith("!") ||
                             songName.endsWith("?"))
                        songName.remove(songName.length() - 1);

                    songName.trim();

                    if (songName.length() == 0)
                    {
                        // 用户只说了“唱歌了”
                        askquestion = "好啊，你想听什么歌？";
                        mainStatus = 1;
                        audio2.connecttospeech(askquestion.c_str(), "zh");
                    }
                    else
                    {
                        mainStatus = 0;

                        pendingMusicURL =
                            MUSIC_URL + songName + ".mp3";

                        pendingMusicPlay = true;

                        Serial.print("[MUSIC] songName: ");
                        Serial.println(songName);

                        Serial.print("[MUSIC] URL: ");
                        Serial.println(pendingMusicURL);
                    }
                }
                else if (mainStatus == 1)
                {
                    askquestion.trim();
                    if (askquestion.endsWith("。"))
                    {
                        askquestion = askquestion.substring(0, askquestion.length() - 3);
                    }
                    else if (askquestion.endsWith(".") or askquestion.endsWith("?"))
                    {
                        askquestion = askquestion.substring(0, askquestion.length() - 1);
                    }
                    // String audioStreamURL = "http://192.168.0.1/mp3/" + askquestion + ".mp3";
                    // Serial.println(audioStreamURL.c_str());
                    // audio2.connecttohost(audioStreamURL.c_str());
                    mainStatus = 0;
                    // 改到loop里面去连接，远程服务器无法播放
                    pendingMusicURL = MUSIC_URL + askquestion + ".mp3";
                    // pendingMusicURL = "http://192.168.8.180:8000/" + askquestion + ".mp3";
                    pendingMusicPlay = true;
                }
                else
                {
                    getText("user", askquestion);
                    Serial.print("text:");
                    Serial.println(text);
                    Answer = "";
                    lastsetence = false;
                    isReady = true;
                    llmResponseFinished = false;
                    ConnServer();
                }
            }
        }
    }
    else
    {
        Serial.println("error:");
        Serial.println(error.c_str());
        Serial.println(message.data());
    }
}

void onEventsCallback1(WebsocketsEvent event, String data)
{
    if (event == WebsocketsEvent::ConnectionOpened)
    {
        Serial.println("Send message to xunfeiyun");
        digitalWrite(led2, HIGH);
        int silence = 0;
        int firstframe = 1;
        int j = 0;
        int voicebegin = 0;
        int voice = 0;
        DynamicJsonDocument doc(2500);
        while (1)
        {
            doc.clear();
            JsonObject data = doc.createNestedObject("data");
            audio1.Record();
            float rms = calculateRMS((uint8_t *)audio1.wavData[0], 1280);
            printf("%d %f\n", 0, rms);
            if (rms < noise)
            {
                if (voicebegin == 1)
                {
                    silence++;
                    // Serial.print("noise:");
                    // Serial.println(noise);
                }
            }
            else
            {
                voice++;
                if (voice >= 5)
                {
                    voicebegin = 1;
                }
                else
                {
                    voicebegin = 0;
                }
                silence = 0;
            }
            if (silence == 6)
            {
                data["status"] = 2;
                data["format"] = "audio/L16;rate=8000";
                data["audio"] = base64::encode((byte *)audio1.wavData[0], 1280);
                data["encoding"] = "raw";
                j++;

                String jsonString;
                serializeJson(doc, jsonString);

                webSocketClient1.send(jsonString);
                digitalWrite(led2, LOW);
                delay(40);
                break;
            }
            if (firstframe == 1)
            {
                data["status"] = 0;
                data["format"] = "audio/L16;rate=8000";
                data["audio"] = base64::encode((byte *)audio1.wavData[0], 1280);
                data["encoding"] = "raw";
                j++;

                JsonObject common = doc.createNestedObject("common");
                common["app_id"] = APPID.c_str();

                JsonObject business = doc.createNestedObject("business");
                business["domain"] = "iat";
                business["language"] = "zh_cn";
                business["accent"] = "mandarin";
                business["vinfo"] = 1;
                business["vad_eos"] = 1000;

                String jsonString;
                serializeJson(doc, jsonString);

                webSocketClient1.send(jsonString);
                firstframe = 0;
                delay(40);
            }
            else
            {
                data["status"] = 1;
                data["format"] = "audio/L16;rate=8000";
                data["audio"] = base64::encode((byte *)audio1.wavData[0], 1280);
                data["encoding"] = "raw";

                String jsonString;
                serializeJson(doc, jsonString);

                webSocketClient1.send(jsonString);
                delay(40);
            }
        }
    }
    else if (event == WebsocketsEvent::ConnectionClosed)
    {
        Serial.println("Connnection1 Closed");
    }
    else if (event == WebsocketsEvent::GotPing)
    {
        Serial.println("Got a Ping!");
    }
    else if (event == WebsocketsEvent::GotPong)
    {
        Serial.println("Got a Pong!");
    }
}

// 直接读取当前系统时间，不访问任何服务器
bool updateAuthDate()
{
    time_t now;
    time(&now);

    // 系统时间尚未有效
    if (now < 1700000000)
    {
        Serial.println("[AUTH] System time invalid!");
        return false;
    }

    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);

    char buffer[40];

    strftime(
        buffer,
        sizeof(buffer),
        "%a, %d %b %Y %H:%M:%S GMT",
        &timeinfo);

    Date = String(buffer);
    return true;
}
String getUrl(String Spark_url, String host, String path, String Date)
{
    // 本地鉴权
    // 拼接字符串
    String signature_origin = "host: " + host + "\n";
    signature_origin += "date: " + Date + "\n";
    signature_origin += "GET " + path + " HTTP/1.1";
    // signature_origin="host: spark-api.xf-yun.com\ndate: Mon, 04 Mar 2024 19:23:20 GMT\nGET /v3.5/chat HTTP/1.1";

    // hmac-sha256 加密
    unsigned char hmac[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_type_t md_type = MBEDTLS_MD_SHA256;
    const size_t messageLength = signature_origin.length();
    const size_t keyLength = APISecret.length();
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 1);
    mbedtls_md_hmac_starts(&ctx, (const unsigned char *)APISecret.c_str(), keyLength);
    mbedtls_md_hmac_update(&ctx, (const unsigned char *)signature_origin.c_str(), messageLength);
    mbedtls_md_hmac_finish(&ctx, hmac);
    mbedtls_md_free(&ctx);

    // base64 编码
    String signature_sha_base64 = base64::encode(hmac, sizeof(hmac) / sizeof(hmac[0]));

    // 替换Date
    Date.replace(",", "%2C");
    Date.replace(" ", "+");
    Date.replace(":", "%3A");
    String authorization_origin = "api_key=\"" + APIKey + "\", algorithm=\"hmac-sha256\", headers=\"host date request-line\", signature=\"" + signature_sha_base64 + "\"";
    String authorization = base64::encode(authorization_origin);
    String url = Spark_url + '?' + "authorization=" + authorization + "&date=" + Date + "&host=" + host;
    // 打印完整的签名鉴权 URL
    // Serial.println(url);
    return url;
}
// 刷新鉴权 URL
bool refreshAuthUrls()
{
    if (!updateAuthDate())
    {
        return false;
    }

    url = getUrl(
        websockets_server,
        "spark-api.xf-yun.com",
        "/v4.0/chat",
        Date);

    url1 = getUrl(
        websockets_server1,
        "ws-api.xfyun.cn",
        "/v2/iat",
        Date);

    Serial.println("[AUTH] URLs refreshed.");
    Serial.println("[AUTH] Date: " + Date);

    return true;
}
void ConnServer()
{
    if (!refreshAuthUrls())
    {
        Serial.println("[AUTH] LLM authentication failed.");
        return;
    }
    // 完整鉴权 URL 中包含 API Key 等签名信息，不适合长期输出到日志
    // Serial.println("url:" + url);

    webSocketClient.onMessage(onMessageCallback);
    webSocketClient.onEvent(onEventsCallback);
    // Connect to WebSocket
    Serial.println("Begin connect to server0......");
    if (webSocketClient.connect(url.c_str()))
    {
        Serial.println("Connected to server0!");
    }
    else
    {
        Serial.println("Failed to connect to server0!");
    }
}

void ConnServer1()
{
    if (!refreshAuthUrls())
    {
        Serial.println("[AUTH] ASR authentication failed.");
        return;
    }
    // Serial.println("url1:" + url1);
    webSocketClient1.onMessage(onMessageCallback1);
    webSocketClient1.onEvent(onEventsCallback1);
    // Connect to WebSocket
    Serial.println("Begin connect to server1......");
    if (webSocketClient1.connect(url1.c_str()))
    {
        Serial.println("Connected to server1!");
    }
    else
    {
        Serial.println("Failed to connect to server1!");
    }
}
bool safeTTS(const String &text)
{
    // token 不存在，先尝试重新获取一次
    if (baiduAccessToken.length() == 0)
    {
        Serial.println("[TTS] Token missing, refreshing...");

        if (!getBaiduAccessToken())
        {
            Serial.println("[TTS] Token refresh failed");
            return false;
        }

        audio2.setBaiduAccessToken(
            baiduAccessToken.c_str());

        Serial.println("[TTS] Token refreshed");
    }

    // 正常启动 TTS
    if (audio2.connecttospeech(text.c_str(), "zh"))
        return true;

    Serial.println("[TTS] connecttospeech failed");

    return false;
}
void voicePlay()
{
    if (audio2.isplaying != 0)
        return;

    if (Answer.length() == 0)
        return;

    if (millis() - ttsIdleTime < 500)
        return;

    int splitPos;

    if (Answer.length() > 120)
        splitPos = findSafeSplit(Answer, 120);
    else
        splitPos = Answer.length();

    if (splitPos <= 0)
        return;

    String answer = Answer.substring(0, splitPos);
    Answer = Answer.substring(splitPos);

    Serial.print("[TTS PLAY] bytes=");
    Serial.println(answer.length());

    Serial.print("answer: ");
    Serial.println(answer);

    safeTTS(answer);
    // audio2.connecttospeech(answer.c_str(), "zh");
}

void wifiConnect(const char *wifiData[][2], int numNetworks)
{
    WiFi.disconnect(true);
    for (int i = 0; i < numNetworks; ++i)
    {
        const char *ssid = wifiData[i][0];
        const char *password = wifiData[i][1];

        Serial.print("Connecting to ");
        Serial.println(ssid);

        WiFi.begin(ssid, password);
        uint8_t count = 0;
        while (WiFi.status() != WL_CONNECTED)
        {
            digitalWrite(led1, ledstatus);
            ledstatus = !ledstatus;
            Serial.print(".");
            count++;
            if (count >= 30)
            {
                Serial.printf("\r\n-- wifi connect fail! --");
                break;
            }
            vTaskDelay(100);
        }

        if (WiFi.status() == WL_CONNECTED)
        {
            Serial.printf("\r\n-- wifi connect success! --\r\n");
            Serial.print("IP address: ");
            Serial.println(WiFi.localIP());
            Serial.println("Free Heap: " + String(ESP.getFreeHeap()));
            return; // 如果连接成功，退出函数
        }
    }
}
// 读取 NVS + 连接wifi
bool connectSavedWiFi()
{
    preferences.begin("wifi", true);

    String savedSSID = preferences.getString("ssid", "");
    String savedPassword = preferences.getString("password", "");

    preferences.end();

    if (savedSSID.length() == 0)
    {
        Serial.println("No saved WiFi config.");
        return false;
    }

    Serial.print("Connecting to saved WiFi: ");
    Serial.println(savedSSID);

    WiFi.mode(WIFI_STA);
    WiFi.begin(savedSSID.c_str(), savedPassword.c_str());

    unsigned long startTime = millis();

    while (WiFi.status() != WL_CONNECTED)
    {
        digitalWrite(led1, ledstatus);
        ledstatus = !ledstatus;

        delay(200);
        Serial.print(".");

        if (millis() - startTime >= 10000)
        {
            Serial.println();
            Serial.println("WiFi connection timeout.");
            WiFi.disconnect();
            return false;
        }
    }

    Serial.println();
    Serial.println("WiFi connected.");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    digitalWrite(led1, HIGH);

    return true;
}

// void getTimeFromServer()
// {
//     String timeurl = "https://www.baidu.com";
//     HTTPClient http;
//     http.begin(timeurl);
//     const char *headerKeys[] = {"Date"};
//     http.collectHeaders(headerKeys, sizeof(headerKeys) / sizeof(headerKeys[0]));
//     int httpCode = http.GET();
//     Date = http.header("Date");
//     Serial.println(Date);
//     http.end();
//     // delay(50); // 可以根据实际情况调整延时时间
// }
// 配置 NTP，并在启动时等待获得有效时间
void getTimeFromServer()
{
    // 使用 NTP 同步系统时间，UTC 时区
    configTime(
        0,
        0,
        "pool.ntp.org",
        "time.google.com");

    Serial.println("[NTP] Syncing time...");

    time_t now = 0;
    int retry = 0;

    // 最多等待约 10 秒
    while (retry < 20)
    {
        time(&now);

        // 判断时间是否已经有效
        if (now > 1700000000)
        {
            break;
        }

        delay(500);
        retry++;
    }

    if (now <= 1700000000)
    {
        Serial.println("[NTP] Time sync failed!");
        Date = "";
        return;
    }

    // 转换为 UTC 时间
    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);

    // 生成 HTTP Date 标准格式
    char timeBuffer[40];

    strftime(
        timeBuffer,
        sizeof(timeBuffer),
        "%a, %d %b %Y %H:%M:%S GMT",
        &timeinfo);

    Date = String(timeBuffer);

    Serial.print("[NTP] UTC Time: ");
    Serial.println(Date);
}

void startProvisioning()
{
    provisioningMode = true;

    Serial.println();
    Serial.println("Starting WiFi provisioning...");

    WiFi.disconnect(true);
    delay(100);

    WiFi.mode(WIFI_AP);

    bool result = WiFi.softAP(
        "ESP32-Voice-Setup",
        "12345678");

    if (!result)
    {
        Serial.println("SoftAP start failed.");
        return;
    }

    Serial.println("SoftAP started.");
    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());

    server.on("/", HTTP_GET, []()
              {
        const char *html =
            "<!DOCTYPE html>"
            "<html>"
            "<head>"
            "<meta charset='UTF-8'>"
            "<title>ESP32 Voice Assistant Setup</title>"
            "</head>"

            "<body>"

            "<h2>ESP32 Voice Assistant</h2>"

            "<h3>WiFi</h3>"
            "<form action='/save' method='POST'>"

            "SSID:<br>"
            "<input type='text' name='ssid'><br><br>"

            "Password:<br>"
            "<input type='password' name='password'><br><br>"

            "<h3>百度智能云控制台</h3>"

            "APPID:<br>"
            "<input type='text' name='bd_appid'><br><br>"

            "API Key:<br>"
            "<input type='text' name='bd_apikey'><br><br>"

            "Secret Key:<br>"
            "<input type='text' name='bd_secret'><br><br>"

            "<h3>讯飞开放平台</h3>"

            "APPID:<br>"
            "<input type='text' name='xf_appid'><br><br>"

            "API Key:<br>"
            "<input type='text' name='xf_apikey'><br><br>"

            "API Secret:<br>"
            "<input type='text' name='xf_secret'><br><br>"

            "<input type='submit' value='Save Configuration'>"

            "</form>"
            "</body>"
            "</html>";
    server.send(200, "text/html; charset=utf-8", html); });

    server.on("/save", HTTP_POST, []()
              {
        String ssid = server.arg("ssid");
        String password = server.arg("password");

        String baiduAppID = server.arg("bd_appid");
        String baiduAPIKey = server.arg("bd_apikey");
        String baiduSecret = server.arg("bd_secret");

        String xfyunAppID = server.arg("xf_appid");
        String xfyunAPIKey = server.arg("xf_apikey");
        String xfyunSecret = server.arg("xf_secret");

        xfyunAppID.trim();
        xfyunAPIKey.trim();
        xfyunSecret.trim();

        ssid.trim();

        baiduAppID.trim();
        baiduAPIKey.trim();
        baiduSecret.trim();

        if (ssid.length() == 0)
        {
            server.send(
                400,
                "text/plain; charset=utf-8",
                "SSID cannot be empty."
            );
            return;
        }

        Serial.print("New SSID: ");
        Serial.println(ssid);

        preferences.begin("wifi", false);

        preferences.putString("ssid", ssid);
        preferences.putString("password", password);

        // API参数留空时保留原有NVS配置
        if (baiduAppID.length() > 0)
            preferences.putString("bd_appid", baiduAppID);

        if (baiduAPIKey.length() > 0)
            preferences.putString("bd_apikey", baiduAPIKey);

        if (baiduSecret.length() > 0)
            preferences.putString("bd_secret", baiduSecret);

        if (xfyunAppID.length() > 0)
            preferences.putString("xf_appid", xfyunAppID);

        if (xfyunAPIKey.length() > 0)
            preferences.putString("xf_apikey", xfyunAPIKey);

        if (xfyunSecret.length() > 0)
            preferences.putString("xf_secret", xfyunSecret);

        preferences.end();

        server.send(
            200,
            "text/html; charset=utf-8",
            "<html>"
            "<body>"
            "<h2>WiFi configuration saved.</h2>"
            "<p>ESP32 will restart and connect to the new network.</p>"
            "</body>"
            "</html>"
        );

        delay(1500);
        ESP.restart(); });

    server.begin();

    Serial.println("WebServer started.");
}
bool loadBaiduConfig()
{
    preferences.begin("wifi", true);

    baiduAppID = preferences.getString("bd_appid", "");
    baiduAPIKey = preferences.getString("bd_apikey", "");
    baiduSecret = preferences.getString("bd_secret", "");

    preferences.end();

    if (baiduAPIKey.length() == 0 ||
        baiduSecret.length() == 0)
    {
        Serial.println("No Baidu API configuration.");
        return false;
    }

    Serial.println("Baidu API configuration loaded.");

    Serial.print("Baidu APPID: ");
    Serial.println(baiduAppID);

    // 不要打印 Secret
    return true;
}
bool getBaiduAccessToken()
{
    if (baiduAPIKey.length() == 0 ||
        baiduSecret.length() == 0)
    {
        Serial.println("Baidu API Key / Secret Key missing.");
        return false;
    }

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;

    String tokenUrl =
        "https://aip.baidubce.com/oauth/2.0/token"
        "?grant_type=client_credentials"
        "&client_id=" +
        baiduAPIKey +
        "&client_secret=" + baiduSecret;

    Serial.println("Getting Baidu access token...");

    if (!http.begin(client, tokenUrl))
    {
        Serial.println("Baidu token HTTP begin failed.");
        return false;
    }

    http.addHeader("Content-Type", "application/json");
    http.addHeader("Accept", "application/json");

    int httpCode = http.POST("");

    if (httpCode <= 0)
    {
        Serial.print("Baidu token request failed: ");
        Serial.println(httpCode);

        http.end();
        return false;
    }

    String response = http.getString();

    Serial.print("Baidu token HTTP code: ");
    Serial.println(httpCode);

    DynamicJsonDocument json(2048);

    DeserializationError error =
        deserializeJson(json, response);

    if (error)
    {
        Serial.print("Baidu token JSON parse failed: ");
        Serial.println(error.c_str());

        Serial.println(response);

        http.end();
        return false;
    }

    if (!json.containsKey("access_token"))
    {
        Serial.println("Baidu access_token not found.");

        if (json.containsKey("error"))
        {
            Serial.print("Error: ");
            Serial.println(json["error"].as<String>());
        }

        if (json.containsKey("error_description"))
        {
            Serial.print("Description: ");
            Serial.println(
                json["error_description"].as<String>());
        }

        http.end();
        return false;
    }

    baiduAccessToken =
        json["access_token"].as<String>();

    int expiresIn =
        json["expires_in"] | 0;

    Serial.println("Baidu access token obtained.");

    Serial.print("expires_in: ");
    Serial.println(expiresIn);

    // 不建议完整打印 token
    Serial.print("Token length: ");
    Serial.println(baiduAccessToken.length());

    http.end();

    return true;
}
bool loadXfyunConfig()
{
    preferences.begin("wifi", true);

    APPID = preferences.getString("xf_appid", "");
    APIKey = preferences.getString("xf_apikey", "");
    APISecret = preferences.getString("xf_secret", "");

    preferences.end();

    if (APPID.length() == 0 ||
        APIKey.length() == 0 ||
        APISecret.length() == 0)
    {
        Serial.println("No iFlytek API configuration.");
        return false;
    }

    Serial.println("iFlytek API configuration loaded.");

    Serial.print("APPID: ");
    Serial.println(APPID);

    // 不打印 APIKey / APISecret
    return true;
}

void printHeapInfo(const char *tag)
{
    Serial.printf(
        "[HEAP] %s: free=%u, largest=%u, min=%u\n",
        tag,
        ESP.getFreeHeap(),
        heap_caps_get_largest_free_block(
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        ESP.getMinFreeHeap());
}

void printFirmwareInfo()
{
    const esp_partition_t *running =
        esp_ota_get_running_partition();

    Serial.printf(
        "\nFirmware Version: %s\n",
        FW_VERSION);

    Serial.printf(
        "Running partition: %s\n",
        running ? running->label : "unknown");
}

bool parseVersion(const String &v,
                  int &major, int &minor, int &patch)
{
    char extra;
    return sscanf(v.c_str(), "%d.%d.%d%c",
                  &major, &minor, &patch, &extra) == 3 &&
           major >= 0 && minor >= 0 && patch >= 0;
}

int compareVersion(const String &local,
                   const String &remote)
{
    int a, b, c, x, y, z;

    if (!parseVersion(local, a, b, c) ||
        !parseVersion(remote, x, y, z))
        return -2; // 格式错误

    if (x != a)
        return x > a ? 1 : -1;
    if (y != b)
        return y > b ? 1 : -1;
    if (z != c)
        return z > c ? 1 : -1;

    return 0;
}

void startOTA(bool stopBusiness = true)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("[OTA] WiFi disconnected");
        return;
    }

    Serial.println("[OTA] Starting update...");

    // 停止现有音频播放和网络会话
    if (stopBusiness)
    {
        audio2.stopSong();
        webSocketClient.close();
        webSocketClient1.close();
    }
    printHeapInfo("Before OTA");
    WiFiClientSecure client;
    // 仅用于首次 OTA 实验：跳过服务器证书验证
    client.setInsecure();
    // 由程序决定何时重启
    httpUpdate.rebootOnUpdate(false);

    httpUpdate.onProgress([](int current, int total)
                          {
        static int lastPercent = -1;
        static uint32_t startTime = 0;

        if (current == 0 || startTime == 0) {
            startTime = millis();
            lastPercent = -1;
        }

        if (total <= 0)
            return;

        int percent = (int)(
            (uint64_t)current * 100 / total
        );

        int step = percent / 10;

        if (step != lastPercent) {
            lastPercent = step;

            float elapsed =
                (millis() - startTime) / 1000.0f;

            Serial.printf(
                "[OTA] %d%% | %.1f s\n",
                percent,
                elapsed
            );
        } });

    bool oldSleep = WiFi.getSleep();
    WiFi.setSleep(false);

    Serial.printf("[OTA] RSSI: %d dBm\n", WiFi.RSSI());

    t_httpUpdate_return result = httpUpdate.update(client, OTA_URL);

    WiFi.setSleep(oldSleep);

    printHeapInfo("After HTTPUpdate");

    switch (result)
    {
    case HTTP_UPDATE_FAILED:
        Serial.printf(
            "[OTA] Failed (%d): %s\n",
            httpUpdate.getLastError(),
            httpUpdate.getLastErrorString().c_str());
        break;

    case HTTP_UPDATE_NO_UPDATES:
        Serial.println("[OTA] No update");
        break;

    case HTTP_UPDATE_OK:
        Serial.println("[OTA] Success!");
        Serial.flush();
        delay(500);
        ESP.restart();
        break;
    }
}

void checkForOTAUpdate()
{
    if (WiFi.status() != WL_CONNECTED)
        return;

    Serial.println("[OTA] Checking version...");

    String remoteVersion;

    // 限定 HTTPS 客户端生命周期
    {
        WiFiClientSecure client;
        client.setInsecure(); // 仅限临时测试
        client.setTimeout(5000);

        HTTPClient http;
        http.setTimeout(5000);

        if (!http.begin(client, VERSION_URL))
        {
            Serial.println("[OTA] HTTP begin failed");
            return;
        }

        int code = http.GET();

        if (code != HTTP_CODE_OK)
        {
            Serial.printf(
                "[OTA] Check failed: %d\n", code);
            http.end();
            return;
        }

        int len = http.getSize();

        if (len < 0 || len > 64)
        {
            Serial.println(
                "[OTA] Invalid version file size");
            http.end();
            return;
        }

        remoteVersion = http.getString();
        http.end();

        // 显式关闭 TLS 连接
        client.stop();
    }
    // 离开作用域，HTTPClient 和
    // WiFiClientSecure 均完成析构

    remoteVersion.trim();

    Serial.printf("[OTA] Local:  %s\n", FW_VERSION);
    Serial.printf("[OTA] Remote: %s\n",
                  remoteVersion.c_str());

    int result = compareVersion(
        FW_VERSION, remoteVersion);

    if (result == 1)
    {
        Serial.println("[OTA] New version found!");

        // 第一条 HTTPS 连接已释放
        startOTA(false);
    }
    else if (result == 0)
    {
        Serial.println("[OTA] Already up to date.");
    }
    else if (result == -1)
    {
        Serial.println("[OTA] Remote is older.");
    }
    else
    {
        Serial.println("[OTA] Invalid version format.");
    }
}

uint8_t keyPressedEvent()
{
    // 返回值：0=无事件，1=短按，2=长按3秒
    static int lastReading = HIGH;
    static int stableState = HIGH;
    static uint32_t lastChange = 0;
    static uint32_t pressStart = 0;
    static bool longHandled = false;

    int reading = digitalRead(key);
    uint32_t now = millis();

    // 检测电平变化
    if (reading != lastReading)
    {
        lastChange = now;
        lastReading = reading;
    }

    // 35ms 消抖
    if (now - lastChange >= 35 &&
        reading != stableState)
    {
        stableState = reading;

        if (stableState == LOW)
        {
            pressStart = now;
            longHandled = false;
        }
        else
        {
            // 松开按键：没有触发过长按才算短按
            if (!longHandled)
                return 1;
        }
    }

    // 稳定按下超过3秒，触发一次长按
    if (stableState == LOW &&
        !longHandled &&
        now - pressStart >= 3000)
    {
        longHandled = true;
        return 2;
    }

    return 0;
}

void testHttpsDownload()
{
    const char *host = "music.greed03.ccwu.cc";
    const char *path = "/Welcome%20to%20New%20York.mp3";
    const size_t testSize = 128 * 1024;

    WiFiClientSecure client;
    // WiFiClient client;
    client.setInsecure();
    client.setTimeout(5000);

    Serial.println("[TEST] Connecting HTTPS...");
    printHeapInfo("Before HTTPS Test");
    // http use 80 port, https use 443 port
    if (!client.connect(host, 443))
    {
        Serial.println("[TEST] HTTPS connect failed");
        return;
    }

    client.printf(
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Range: bytes=65536-196607\r\n"
        "Connection: close\r\n"
        "\r\n",
        path, host);

    // 读取 HTTP 响应头
    String status = client.readStringUntil('\n');
    status.trim();
    Serial.println("[TEST] " + status);

    if (!status.startsWith("HTTP/1.1 200") &&
        !status.startsWith("HTTP/1.1 206"))
    {
        Serial.println("[TEST] Unexpected HTTP status");
        client.stop();
        return;
    }

    while (client.connected())
    {
        String line = client.readStringUntil('\n');

        if (line == "\r" || line.length() == 0)
            break;
    }

    uint8_t buffer[1024];
    size_t total = 0;

    uint32_t start = millis();
    uint32_t lastReport = start;
    uint32_t lastData = start;

    while (millis() - start < 30000 && total < testSize)
    {
        int available = client.available();

        if (available > 0)
        {
            size_t len = min(
                (size_t)available,
                min(sizeof(buffer), testSize - total));

            int n = client.read(buffer, len);

            if (n > 0)
            {
                total += n;
                lastData = millis();
            }
        }

        uint32_t now = millis();

        if (now - lastReport >= 5000)
        {
            float speed = total * 1000.0f /
                          max((uint32_t)1, now - start) /
                          1024.0f;

            Serial.printf(
                "[TEST] total=%u, avg=%.2f KiB/s, "
                "noData=%lu ms, connected=%d\n",
                (unsigned)total,
                speed,
                (unsigned long)(now - lastData),
                client.connected() ? 1 : 0);

            lastReport = now;
        }

        if (!client.connected() && client.available() == 0)
        {
            Serial.println("[TEST] Connection closed");
            break;
        }

        delay(1);
    }

    Serial.printf(
        "[TEST] Finished: %u bytes in %lu ms\n",
        (unsigned)total,
        (unsigned long)(millis() - start));

    client.stop();
    printHeapInfo("After HTTPS Test");
}

void setup()
{
    // 查看NVS里面保存的WiFi配置信息
    // preferences.begin("wifi", true);

    // String savedSSID = preferences.getString("ssid", "");
    // String savedPassword = preferences.getString("password", "");

    // preferences.end();

    // Serial.println("Saved WiFi:");
    // Serial.println(savedSSID);

    // String Date = "Fri, 22 Mar 2024 03:35:56 GMT";
    Serial.begin(115200);
    delay(300);
    printFirmwareInfo();
    // pinMode(ADC,ANALOG);
    pinMode(key, INPUT_PULLUP);
    // 侧边两个小按键
    pinMode(34, INPUT);
    pinMode(35, INPUT);
    pinMode(led1, OUTPUT);
    pinMode(led2, OUTPUT);
    pinMode(led3, OUTPUT);
    //
    // 第一步：WiFi
    //
    if (!connectSavedWiFi())
    {
        startProvisioning();

        // 配网状态下，不初始化语音业务
        return;
    }
    // WiFi 已连接，先检查 OTA 版本
    checkForOTAUpdate();
    // 关闭 WiFi Modem Sleep，降低流媒体接收延迟
    WiFi.setSleep(false);

    Serial.printf(
        "[WiFi] Modem Sleep: %s\n",
        WiFi.getSleep() ? "ON" : "OFF");
    //
    // 第二步：只有 WiFi 成功后
    // 才初始化语音助手
    //
    audio1.init();
    // 直接连接WiFi的逻辑
    // int numNetworks = sizeof(wifiData) / sizeof(wifiData[0]);
    // wifiConnect(wifiData, numNetworks);

    // 初始化语音对话功能
    if (loadBaiduConfig())
    {
        // 获取百度语音识别的token
        if (getBaiduAccessToken())
        {
            audio2.setBaiduAccessToken(
                baiduAccessToken.c_str());

            Serial.println(
                "Baidu TTS token ready.");
        }
        else
        {
            Serial.println(
                "Baidu token acquisition failed.");
        }
    }

    if (!loadXfyunConfig())
    {
        Serial.println("iFlytek configuration missing.");
    }

    digitalWrite(led1, LOW);
    // 启动时 NTP 同步
    getTimeFromServer();
    // ESP32 无 PSRAM，输入缓冲区增加到 20 KB
    audio2.setBufsize(12000, -1);

    audio2.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
    audio2.setVolume(volume);

    // 鉴权 URL 现在改为按需生成
    // String Date = "Fri, 22 Mar 2024 03:35:56 GMT";
    // url = getUrl(websockets_server, "spark-api.xf-yun.com", "/v4.0/chat", Date);
    // url1 = getUrl(websockets_server1, "ws-api.xfyun.cn", "/v2/iat", Date);

    // 测试直接播放音乐会不会卡顿：实验①不关闭对话功能，结果还是会卡顿；实验②不初始化语音对话功能，结果还是会卡顿
    // mainStatus = 0;
    // pendingMusicURL = "https://music.greed03.ccwu.cc/%E8%93%9D%E8%8E%B2%E8%8A%B1.mp3";
    // pendingMusicPlay = true;
    digitalWrite(led1, HIGH);
}

void loop()
{

    if (Serial.available())
    {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();

        if (cmd == "ota")
        {
            startOTA();
            return;
        }
        if (cmd == "nettest")
        {
            // 必须在播放器空闲时执行
            if (audio2.isplaying == 0 && !musicSessionActive)
            {
                testHttpsDownload();
            }
            else
            {
                Serial.println("[TEST] Stop audio first");
            }

            return;
        }
    }

    if (provisioningMode)
    {
        server.handleClient();
        delay(2);
        return;
    }

    webSocketClient.poll();
    webSocketClient1.poll();

    static bool lastVolUp = HIGH;
    static bool lastVolDown = HIGH;
    static uint32_t lastVolumeKeyTime = 0;

    bool volUp = digitalRead(34);
    bool volDown = digitalRead(35);

    if (millis() - lastVolumeKeyTime > 150)
    {
        if (lastVolUp == HIGH && volUp == LOW)
        {
            volume = min(volume + 10, 100);
            audio2.setVolume(volume);

            Serial.print("[VOL] + -> ");
            Serial.println(volume);

            lastVolumeKeyTime = millis();
        }

        if (lastVolDown == HIGH && volDown == LOW)
        {
            volume = max(volume - 10, 0);
            audio2.setVolume(volume);

            Serial.print("[VOL] - -> ");
            Serial.println(volume);

            lastVolumeKeyTime = millis();
        }
    }

    lastVolUp = volUp;
    lastVolDown = volDown;

    // 按键事件：1=短按，2=长按
    uint8_t keyEvent = keyPressedEvent();

    if (keyEvent != 0)
    {
        // 停止音乐和 TTS
        pendingMusicPlay = false;
        audio2.stopAndRelease();
        musicSessionActive = false;

        startPlay = false;
        isReady = false;
        Answer = "";
        askquestion = "";

        adc_start_flag = 0;
        adc_complete_flag = 0;

        if (keyEvent == 2)
        {
            Serial.println("[KEY] Long press 3s");
            Serial.println("[WiFi] Enter provisioning mode");

            // 停止现有 WebSocket 会话
            webSocketClient.close();
            webSocketClient1.close();

            // 复用原来的配网函数
            startProvisioning();
            return;
        }

        if (keyEvent == 1)
        {
            Serial.println("[KEY] Short press");
            printHeapInfo("Before ASR");

            adc_start_flag = 1;
            Serial.println("Start recognition");

            ConnServer1();
            return;
        }
    }

    if (startPlay)
    {
        voicePlay();
    }

    if (pendingMusicPlay)
    {
        pendingMusicPlay = false;

        Serial.println("Start pending music:");
        Serial.println(pendingMusicURL);

        printHeapInfo("Before MP3");

        bool connected =
            audio2.connecttohost(pendingMusicURL.c_str());

        musicSessionActive = connected;

        printHeapInfo("After MP3 Connect");

        if (!connected)
        {
            Serial.println("[MUSIC] Connection failed");
            audio2.stopAndRelease();
        }
    }

    uint32_t t0 = millis();

    audio2.loop();

    uint32_t cost = millis() - t0;

    if (musicSessionActive && cost > 100)
    {
        Serial.printf(
            "[AUDIO LOOP SLOW] cost=%lu ms\n",
            (unsigned long)cost);
    }

    if (audio2.isplaying == 1)
    {
        ttsWasPlaying = true;
    }
    else if (ttsWasPlaying)
    {
        ttsWasPlaying = false;
        ttsIdleTime = millis();
        Serial.println("[TTS] stream ended, waiting DMA drain");
    }

    // 检测音乐播放结束
    if (musicSessionActive && audio2.isplaying == 0)
    {
        Serial.println("[MUSIC] Playback ended");

        musicSessionActive = false;
        audio2.stopAndRelease();

        printHeapInfo("After MP3 Release");
    }

    if (musicNotFound)
    {
        musicNotFound = false;

        musicSessionActive = false;
        audio2.stopAndRelease();

        Serial.println("[MUSIC] Song not found");

        audio2.connecttospeech("没有找到这首歌", "zh");
    }

    // 根据播放状态控制 LED
    digitalWrite(led3, audio2.isplaying == 1 ? HIGH : LOW);
}

void getText(String role, String content)
{
    checkLen(text);
    DynamicJsonDocument jsoncon(1024);
    jsoncon["role"] = role;
    jsoncon["content"] = content;
    text.add(jsoncon);
    jsoncon.clear();
    String serialized;
    serializeJson(text, serialized);
    Serial.print("text: ");
    Serial.println(serialized);
    // serializeJsonPretty(text, Serial);
}

int getLength(JsonArray textArray)
{
    int length = 0;
    for (JsonObject content : textArray)
    {
        const char *temp = content["content"];
        int leng = strlen(temp);
        length += leng;
    }
    return length;
}

void checkLen(JsonArray textArray)
{
    while (getLength(textArray) > 3000)
    {
        textArray.remove(0);
    }
    // return textArray;
}

DynamicJsonDocument gen_params(const char *appid, const char *domain)
{
    DynamicJsonDocument data(2048);

    JsonObject header = data.createNestedObject("header");
    header["app_id"] = appid;
    header["uid"] = "1234";

    JsonObject parameter = data.createNestedObject("parameter");
    JsonObject chat = parameter.createNestedObject("chat");
    chat["domain"] = domain;
    chat["temperature"] = 0.5;
    chat["max_tokens"] = 1024;

    JsonObject payload = data.createNestedObject("payload");
    JsonObject message = payload.createNestedObject("message");

    JsonArray textArray = message.createNestedArray("text");
    for (const auto &item : text)
    {
        textArray.add(item);
    }
    return data;
}

float calculateRMS(uint8_t *buffer, int bufferSize)
{
    float sum = 0;
    int16_t sample;

    for (int i = 0; i < bufferSize; i += 2)
    {

        sample = (buffer[i + 1] << 8) | buffer[i];
        sum += sample * sample;
    }

    sum /= (bufferSize / 2);

    return sqrt(sum);
}
// void audio_info(const char *info)
// {
//     Serial.print("[Audio2 info] ");
//     Serial.println(info);
// }

// void audio_id3data(const char *info)
// {
//     Serial.print("[Audio2 ID3] ");
//     Serial.println(info);
// }

// void audio_bitrate(const char *info)
// {
//     Serial.print("[Audio2 bitrate] ");
//     Serial.println(info);
// }

// void audio_lasthost(const char *info)
// {
//     Serial.print("[Audio2 last host] ");
//     Serial.println(info);
// }

// void audio_eof_speech(const char *info)
// {
//     Serial.print("[Audio2 TTS finished] ");
//     Serial.println(info);
// }
void audio_showstreamtitle(const char *info)
{
    if (strstr(info, "404") != NULL)
    {
        Serial.println("[MUSIC] 404 Not Found");
        musicNotFound = true;
    }
}