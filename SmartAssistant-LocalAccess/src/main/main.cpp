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
unsigned long urlTime = 0;
unsigned long pushTime = 0;
// 对话状态记录
int mainStatus = 0;
int receiveFrame = 0;
int noise = 50;
// HTTPClient https;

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
            if (Answer.length() >= 120 && (audio2.isplaying == 0))
            {
                String subAnswer = Answer.substring(0, 120);
                Serial.print("subAnswer:");
                Serial.println(subAnswer);
                int lastPeriodIndex = subAnswer.lastIndexOf("。");

                if (lastPeriodIndex != -1)
                {
                    answer = Answer.substring(0, lastPeriodIndex + 1);
                    Serial.print("answer: ");
                    Serial.println(answer);
                    Answer = Answer.substring(lastPeriodIndex + 2);
                    Serial.print("Answer: ");
                    Serial.println(Answer);
                    audio2.connecttospeech(answer.c_str(), "zh");
                }
                else
                {
                    const char *chinesePunctuation = "？，：；,.";

                    int lastChineseSentenceIndex = -1;

                    for (int i = 0; i < Answer.length(); ++i)
                    {
                        char currentChar = Answer.charAt(i);

                        if (strchr(chinesePunctuation, currentChar) != NULL)
                        {
                            lastChineseSentenceIndex = i;
                        }
                    }
                    if (lastChineseSentenceIndex != -1)
                    {
                        answer = Answer.substring(0, lastChineseSentenceIndex + 1);
                        audio2.connecttospeech(answer.c_str(), "zh");
                        Answer = Answer.substring(lastChineseSentenceIndex + 2);
                    }
                    else
                    {
                        answer = Answer.substring(0, 120);
                        audio2.connecttospeech(answer.c_str(), "zh");
                        Answer = Answer.substring(120 + 1);
                    }
                }
                startPlay = true;
            }

            if (status == 2)
            {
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
                else if (askquestion.substring(0, 9) == "唱歌了" or askquestion.substring(0, 9) == "唱歌啦")
                {

                    if (askquestion.substring(0, 12) == "唱歌了，" or askquestion.substring(0, 12) == "唱歌啦，")
                    { // 自建音乐服务器，按照文件名查找对应歌曲
                        // String audioStreamURL = "http://192.168.0.1/mp3/" + askquestion.substring(12, askquestion.length() - 3) + ".mp3";
                        mainStatus = 0;
                        // 改到loop里面去连接，远程服务器无法播放
                        pendingMusicURL = MUSIC_URL + askquestion + ".mp3";
                        // pendingMusicURL = "http://192.168.8.180:8000/" + askquestion + ".mp3";
                        pendingMusicPlay = true;
                        Serial.println(pendingMusicURL.c_str());
                    }
                    else if (askquestion.substring(9) == "。")
                    {
                        askquestion = "好啊, 你想听什么歌？";
                        mainStatus = 1;
                        audio2.connecttospeech(askquestion.c_str(), "zh");
                    }
                    else
                    {
                        // String audioStreamURL = "http://192.168.0.1/mp3/" + askquestion.substring(9, askquestion.length() - 3) + ".mp3";
                        mainStatus = 0;
                        // 改到loop里面去连接，远程服务器无法播放
                        pendingMusicURL = MUSIC_URL + askquestion + ".mp3";
                        // pendingMusicURL = "http://192.168.8.180:8000/" + askquestion + ".mp3";
                        pendingMusicPlay = true;
                        Serial.println(pendingMusicURL.c_str());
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
void ConnServer()
{
    Serial.println("url:" + url);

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

void voicePlay()
{
    if ((audio2.isplaying == 0) && Answer != "")
    {
        // String subAnswer = "";
        // String answer = "";
        // if (Answer.length() >= 100)
        //     subAnswer = Answer.substring(0, 100);
        // else
        // {
        //     subAnswer = Answer.substring(0);
        //     lastsetence = true;
        //     // startPlay = false;
        // }

        // Serial.print("subAnswer:");
        // Serial.println(subAnswer);
        int firstPeriodIndex = Answer.indexOf("。");
        int secondPeriodIndex = 0;

        if (firstPeriodIndex != -1)
        {
            secondPeriodIndex = Answer.indexOf("。", firstPeriodIndex + 1);
            if (secondPeriodIndex == -1)
                secondPeriodIndex = firstPeriodIndex;
        }
        else
        {
            secondPeriodIndex = firstPeriodIndex;
        }

        if (secondPeriodIndex != -1)
        {
            String answer = Answer.substring(0, secondPeriodIndex + 1);
            Serial.print("answer: ");
            Serial.println(answer);
            Answer = Answer.substring(secondPeriodIndex + 2);
            audio2.connecttospeech(answer.c_str(), "zh");
        }
        else
        {
            const char *chinesePunctuation = "？，：；,.";

            int lastChineseSentenceIndex = -1;

            for (int i = 0; i < Answer.length(); ++i)
            {
                char currentChar = Answer.charAt(i);

                if (strchr(chinesePunctuation, currentChar) != NULL)
                {
                    lastChineseSentenceIndex = i;
                }
            }

            if (lastChineseSentenceIndex != -1)
            {
                String answer = Answer.substring(0, lastChineseSentenceIndex + 1);
                audio2.connecttospeech(answer.c_str(), "zh");
                Answer = Answer.substring(lastChineseSentenceIndex + 2);
            }
        }
        startPlay = true;
    }
    else
    {
        // digitalWrite(led3, LOW);
    }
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

void getTimeFromServer()
{
    String timeurl = "https://www.baidu.com";
    HTTPClient http;
    http.begin(timeurl);
    const char *headerKeys[] = {"Date"};
    http.collectHeaders(headerKeys, sizeof(headerKeys) / sizeof(headerKeys[0]));
    int httpCode = http.GET();
    Date = http.header("Date");
    Serial.println(Date);
    http.end();
    // delay(50); // 可以根据实际情况调整延时时间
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

        preferences.putString("bd_appid", baiduAppID);
        preferences.putString("bd_apikey", baiduAPIKey);
        preferences.putString("bd_secret", baiduSecret);

        preferences.putString("xf_appid", xfyunAppID);
        preferences.putString("xf_apikey", xfyunAPIKey);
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
    pinMode(34, INPUT_PULLUP);
    pinMode(35, INPUT_PULLUP);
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

    getTimeFromServer();
    // 限制缓冲区大小，好像没有达到优化效果
    // audio2.setBufsize(10000, -1);

    audio2.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
    audio2.setVolume(100); // 还是很小声 20260806

    // String Date = "Fri, 22 Mar 2024 03:35:56 GMT";
    url = getUrl(websockets_server, "spark-api.xf-yun.com", "/v4.0/chat", Date);
    url1 = getUrl(websockets_server1, "ws-api.xfyun.cn", "/v2/iat", Date);
    urlTime = millis();

    // 测试直接播放音乐会不会卡顿：实验①不关闭对话功能，结果还是会卡顿；实验②不初始化语音对话功能，结果还是会卡顿
    // mainStatus = 0;
    // pendingMusicURL = "https://music.greed03.ccwu.cc/%E8%93%9D%E8%8E%B2%E8%8A%B1.mp3";
    // pendingMusicPlay = true;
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
    }

    if (provisioningMode)
    {
        server.handleClient();
        delay(2);
        return;
    }

    webSocketClient.poll();
    webSocketClient1.poll();
    // delay(10);
    if (startPlay)
    {
        voicePlay();
    }
    // 播放服务器音乐
    if (pendingMusicPlay)
    {

        pendingMusicPlay = false;

        Serial.println("Start pending music:");

        Serial.println(pendingMusicURL);
        printHeapInfo("Before MP3");
        audio2.connecttohost(pendingMusicURL.c_str());
        printHeapInfo("After MP3 Connect");
    }
    audio2.loop();

    if (audio2.isplaying == 1)
    {
        digitalWrite(led3, HIGH);
    }
    else
    {
        digitalWrite(led3, LOW);
        if ((urlTime + 240000 < millis()) && (audio2.isplaying == 0))
        {
            urlTime = millis();
            getTimeFromServer();
            url = getUrl(websockets_server, "spark-api.xf-yun.com", "/v4.0/chat", Date);
            url1 = getUrl(websockets_server1, "ws-api.xfyun.cn", "/v2/iat", Date);
        }
    }

    if (digitalRead(key) == LOW)
    {
        // 先停止正在执行的音频播放
        audio2.stopSong();
        // TODO: 还需要完善播放停止后的网络资源回收
        printHeapInfo("Before ASR");
        audio2.isplaying = 0;
        startPlay = false;
        isReady = false;
        Answer = "";
        Serial.printf("Start recognition\r\n\r\n");

        adc_start_flag = 1;
        // Serial.println(esp_get_free_heap_size());

        if (urlTime + 240000 < millis()) // 超过4分钟，重新做一次鉴权
        {
            urlTime = millis();
            getTimeFromServer();
            url = getUrl(websockets_server, "spark-api.xf-yun.com", "/v4.0/chat", Date);
            url1 = getUrl(websockets_server1, "ws-api.xfyun.cn", "/v2/iat", Date);
        }
        askquestion = "";
        // audio2.connecttospeech(askquestion.c_str(), "zh");
        ConnServer1();
        // ConnServer();
        // delay(6000);
        // audio1.Record();
        adc_complete_flag = 0;

        // Serial.println(text);
        // checkLen(text);
    }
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
