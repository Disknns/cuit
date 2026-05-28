/*
 * web_server.c
 * 传感器数据 Web 仪表盘 / REST API / WebSocket 虚拟手柄 / 网页发消息
 *
 * 提供：
 *   - GET /api/status   → 返回 JSON：温度/湿度/光照/自由堆内存/运行时间
 *   - POST /api/pager   → 接收消息内容写入设备（JSON {"msg":"..."} 或纯文本 body）
 *   - GET /             → 合并页：监控 + 手柄 + 发消息（仅根路径，访问即 http://<IP>）
 *   - GET /ws           → WebSocket 虚拟手柄
 *
 * 说明：
 *   - 依赖 WiFi 已经启动并拿到 IP（在 main.c 的 WiFi 成功后调用 web_server_start）。
 *   - HTML 直接以内联字符串存放在此文件中，避免额外文件系统依赖。
 */

#include <stdio.h>
#include "esp_http_server.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_log.h"
#include <string.h>
#include "sensor.h"
#include "game.h"
#include "web_server.h"
#include "msg_store.h"
#include "ai_llm.h"
#include "ai_answer_store.h"
#include "cJSON.h"

static const char *TAG_WS = "WEB_SERVER";

/* HTTP Server 句柄（单例） */
static httpd_handle_t s_server = NULL;

/* ------------------------- /api/status: JSON 实时数据 ------------------------- */

static esp_err_t api_status_get_handler(httpd_req_t *req)
{
    /* 读取当前共享传感器数据（由 main_logic_task 周期刷新） */
    sensor_shared_data_t snap;
    snap.temp = g_sensor_data.temp;
    snap.humi = g_sensor_data.humi;
    snap.press = g_sensor_data.press;
    snap.alt = g_sensor_data.alt;
    snap.lux = g_sensor_data.lux;

    uint32_t uptime_s = (uint32_t)(esp_timer_get_time() / 1000000ULL);
    uint32_t free_heap = esp_get_free_heap_size();

    char buf[256];
    int len = snprintf(
        buf, sizeof(buf),
        "{\"temp\":%.2f,\"humi\":%.2f,\"light\":%u,"
        "\"press\":%.1f,\"alt\":%.1f,"
        "\"free_heap\":%u,\"uptime\":%u}",
        (double)snap.temp,
        (double)snap.humi,
        (unsigned)snap.lux,
        (double)(snap.press / 100.0f),
        (double)snap.alt,
        (unsigned)free_heap,
        (unsigned)uptime_s
    );

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    return httpd_resp_send(req, buf, len);
}

/* ------------------------- POST /api/pager: 网页发消息到设备 ------------------------- */
#define PAGER_BODY_MAX 512
#define AI_ASK_BODY_MAX 512

static esp_err_t api_pager_post_handler(httpd_req_t *req)
{
    size_t content_len = req->content_len;
    if (content_len == 0 || content_len > PAGER_BODY_MAX) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"invalid length\"}", HTTPD_RESP_USE_STRLEN);
    }

    char *body = (char *)malloc(content_len + 1);
    if (!body) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"oom\"}", HTTPD_RESP_USE_STRLEN);
    }

    int r = httpd_req_recv(req, body, content_len);
    if (r <= 0 || (size_t)r != content_len) {
        free(body);
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"read failed\"}", HTTPD_RESP_USE_STRLEN);
    }
    body[content_len] = '\0';

    const char *text = NULL;
    char plain_buf[MSG_CONTENT_MAX_LEN];
    plain_buf[0] = '\0';

    /* Content-Type: application/json → 取 "msg" 字段；否则整段 body 当作消息 */
    size_t ct_len = httpd_req_get_hdr_value_len(req, "Content-Type");
    int is_json = 0;
    if (ct_len > 0 && ct_len < 64) {
        char ct_buf[64];
        if (httpd_req_get_hdr_value_str(req, "Content-Type", ct_buf, sizeof(ct_buf)) == ESP_OK) {
            is_json = (strstr(ct_buf, "application/json") != NULL);
        }
    }
    if (is_json) {
        cJSON *root = cJSON_ParseWithLength(body, (size_t)content_len);
        if (root) {
            cJSON *msg = cJSON_GetObjectItem(root, "msg");
            if (msg && cJSON_IsString(msg) && msg->valuestring) {
                text = msg->valuestring;
            }
            cJSON_Delete(root);
        }
    }
    if (!text) {
        /* 纯文本或非 JSON：整段 body 作为消息，截断到设备能接受的长度 */
        size_t copy_len = content_len;
        if (copy_len >= sizeof(plain_buf)) {
            copy_len = sizeof(plain_buf) - 1;
        }
        memcpy(plain_buf, body, copy_len);
        plain_buf[copy_len] = '\0';
        text = plain_buf;
    }

    free(body);

    if (!text || !text[0]) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"empty message\"}", HTTPD_RESP_USE_STRLEN);
    }

    if (!msg_store_add(text)) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"store failed\"}", HTTPD_RESP_USE_STRLEN);
    }

    /* msg_store_add 内部已置位刷新标志，主循环会重绘消息列表 */
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    return httpd_resp_send(req, "{\"ok\":true}", HTTPD_RESP_USE_STRLEN);
}

/* ------------------------- POST /api/ai_ask: 网页/App 发问题，设备调 DeepSeek 并写入 AI 回答 ------------------------- */
static esp_err_t api_ai_ask_post_handler(httpd_req_t *req)
{
    size_t content_len = req->content_len;
    if (content_len == 0 || content_len > AI_ASK_BODY_MAX) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"invalid length\"}", HTTPD_RESP_USE_STRLEN);
    }

    char *body = (char *)malloc(content_len + 1);
    if (!body) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"oom\"}", HTTPD_RESP_USE_STRLEN);
    }

    int r = httpd_req_recv(req, body, content_len);
    if (r <= 0 || (size_t)r != content_len) {
        free(body);
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"read failed\"}", HTTPD_RESP_USE_STRLEN);
    }
    body[content_len] = '\0';

    char question_buf[AI_ASK_BODY_MAX];
    question_buf[0] = '\0';
    const char *question = NULL;

    size_t ct_len = httpd_req_get_hdr_value_len(req, "Content-Type");
    int is_json = 0;
    if (ct_len > 0 && ct_len < 64) {
        char ct_buf[64];
        if (httpd_req_get_hdr_value_str(req, "Content-Type", ct_buf, sizeof(ct_buf)) == ESP_OK) {
            is_json = (strstr(ct_buf, "application/json") != NULL);
        }
    }
    if (is_json) {
        cJSON *root = cJSON_ParseWithLength(body, (size_t)content_len);
        if (root) {
            cJSON *q = cJSON_GetObjectItem(root, "question");
            if (q && cJSON_IsString(q) && q->valuestring) {
                size_t qlen = strlen(q->valuestring);
                if (qlen >= sizeof(question_buf))
                    qlen = sizeof(question_buf) - 1;
                memcpy(question_buf, q->valuestring, qlen);
                question_buf[qlen] = '\0';
                question = question_buf;
            }
            cJSON_Delete(root);
        }
    }
    if (!question) {
        size_t copy_len = content_len;
        if (copy_len >= sizeof(question_buf))
            copy_len = sizeof(question_buf) - 1;
        memcpy(question_buf, body, copy_len);
        question_buf[copy_len] = '\0';
        question = question_buf;
    }

    free(body);

    /* 去掉前导空白（含 \\r \\n），避免空问题或仅换行被当作有效问题 */
    while (*question == ' ' || *question == '\t' || *question == '\r' || *question == '\n')
        question++;
    /* 若 JSON 里 question 为空字符串或 body 只有空白，此处为空 */
    if (!question[0]) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"empty question\"}", HTTPD_RESP_USE_STRLEN);
    }

    char reply_buf[512];
    if (!ai_llm_fetch(question, reply_buf, sizeof(reply_buf))) {
        httpd_resp_set_status(req, "502 Bad Gateway");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"ai_fetch_failed\"}", HTTPD_RESP_USE_STRLEN);
    }

    /* 按 UTF-8 边界截断到单条最大长度再写入，避免 ai_answer_store 截断导致结尾乱码 */
    char to_store[AI_ANSWER_CONTENT_MAX_LEN];
    size_t n = strlen(reply_buf);
    if (n >= sizeof(to_store))
        n = sizeof(to_store) - 1;
    const char *s = reply_buf;
    while (n > 0) {
        unsigned char b = (unsigned char)s[n - 1];
        if (b < 0x80)
            break;
        if (b >= 0x80 && b < 0xC0) {
            n--;
            continue;
        }
        if (b >= 0xC0) {
            n--;
            break;
        }
    }
    memcpy(to_store, reply_buf, n);
    to_store[n] = '\0';

    if (!ai_answer_store_add(to_store)) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_send(req, "{\"ok\":false,\"err\":\"store failed\"}", HTTPD_RESP_USE_STRLEN);
    }

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    return httpd_resp_send(req, "{\"ok\":true}", HTTPD_RESP_USE_STRLEN);
}

/* ------------------------- 合并页：极客个人技术博客风格 (Digital Garden) ------------------------- */

static const char *MERGED_PAGE_HTML =
    "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no'>"
    "<meta name='theme-color' content='#1d2021'><title>ESP32 实验室</title><style>"
    ":root{--bg:#1d2021;--card:#282828;--fg:#ebdbb2;--muted:#928374;--accent:#83a598;--accent2:#b8bb26;--game-red:#fb4934;--game-gray:#928374;}"
    "*{box-sizing:border-box;}body{font-family:Georgia,Times New Roman,serif;background:var(--bg);color:var(--fg);margin:0;padding:0;min-height:100vh;touch-action:manipulation;-webkit-tap-highlight-color:transparent;}"
    ".container{max-width:800px;margin:0 auto;padding:0 20px 40px;}"
    ".hero{min-height:160px;padding:40px 0;text-align:center;background:linear-gradient(180deg,var(--bg) 0%,#252525 100%);border-radius:0 0 12px 12px;position:relative;overflow:hidden;}"
    ".hero::before{content:'';position:absolute;inset:0;background:linear-gradient(90deg,transparent 0%,rgba(131,165,152,.03) 50%,transparent 100%);pointer-events:none;}"
    ".hero-avatar{font-size:48px;margin-bottom:8px;opacity:.9;}"
    "h1{font-family:Georgia,Times New Roman,serif;font-size:28px;font-weight:600;margin:0 0 8px;color:var(--fg);}"
    ".hero-sub{font-family:Consolas,'Courier New',monospace;font-size:13px;color:var(--muted);}"
    "hr{border:none;border-top:1px dashed var(--muted);margin:32px 0;opacity:.5;}"
    "h2{font-family:Georgia,Times New Roman,serif;font-size:20px;font-weight:600;margin:0 0 16px;color:var(--fg);}"
    ".dashboard{background:var(--card);border-radius:12px;padding:24px;margin-bottom:24px;}"
    ".dashboard-content{display:flex;gap:24px;flex-wrap:wrap;}"
    ".dashboard-left{flex:1;min-width:160px;}"
    ".big-stat{font-family:Consolas,'Courier New',monospace;font-size:32px;color:var(--accent);margin-bottom:8px;}"
    ".big-stat .stat-label{font-size:14px;color:var(--muted);margin-right:8px;font-weight:400;}"
    ".big-stat span{font-weight:600;}"
    ".big-stat .unit{font-size:18px;color:var(--muted);}"
    ".dashboard-right{flex:1;min-width:200px;}"
    ".progress-row{display:flex;align-items:center;gap:12px;margin-bottom:12px;}"
    ".progress-row label{font-family:Consolas,'Courier New',monospace;font-size:12px;color:var(--muted);width:60px;}"
    ".progress-track{flex:1;height:8px;background:#3c3836;border-radius:4px;overflow:hidden;}"
    ".progress-fill{height:100%;background:var(--accent);border-radius:4px;transition:width .3s;}"
    ".game-section{margin-bottom:24px;}"
    ".game-card{background:var(--card);border:3px solid var(--game-gray);border-radius:12px;padding:24px;min-height:220px;display:flex;justify-content:center;align-items:center;cursor:pointer;transition:all .2s;opacity:.85;position:relative;}"
    ".game-card:hover{opacity:1;}.game-card.focus-mode{border-color:var(--game-red);box-shadow:0 0 20px rgba(251,73,52,.3);opacity:1;}"
    ".game-card .hint{font-family:Consolas,'Courier New',monospace;font-size:12px;color:var(--muted);position:absolute;bottom:8px;right:16px;}"
    ".game-inner{position:relative;display:flex;align-items:center;gap:20px;flex-wrap:wrap;}"
    ".dpad-container{display:grid;grid-template-columns:1fr 44px 1fr;grid-template-rows:1fr 44px 1fr;width:132px;height:132px;place-items:center;}"
    ".dpad-btn{width:44px;height:44px;border-radius:50%;background:#3c3836;border:2px solid var(--game-red);color:var(--fg);font-size:18px;display:flex;align-items:center;justify-content:center;cursor:pointer;user-select:none;-webkit-tap-highlight-color:transparent;}"
    ".dpad-btn:active{transform:scale(0.92);}.dpad-btn.empty{background:transparent;border:none;pointer-events:none;}"
    ".action-btns{display:flex;flex-direction:column;gap:10px;}"
    ".action-btn{width:60px;height:60px;border-radius:50%;background:#3c3836;border:2px solid var(--game-red);color:var(--fg);font-size:11px;display:flex;align-items:center;justify-content:center;cursor:pointer;user-select:none;padding:0;text-align:center;line-height:1.2;}"
    ".action-btn:active{transform:scale(0.92);}"
    ".guestbook{background:var(--card);border-radius:12px;padding:24px;margin-bottom:24px;}"
    ".msg-list{max-height:200px;overflow-y:auto;margin-bottom:16px;display:flex;flex-direction:column;gap:10px;}"
    ".msg-bubble{max-width:85%;align-self:flex-end;background:var(--accent);color:#1d2021;padding:10px 14px;border-radius:12px 12px 4px 12px;font-family:Consolas,'Courier New',monospace;font-size:13px;}"
    ".msg-input-row{display:flex;gap:12px;}"
    ".msg-input-row input{flex:1;padding:12px 16px;border-radius:8px;border:1px solid #3c3836;background:var(--bg);color:var(--fg);font-family:Consolas,'Courier New',monospace;font-size:14px;outline:none;}"
    ".btn-send{padding:12px 20px;border-radius:8px;border:none;background:var(--accent);color:#1d2021;font-weight:600;cursor:pointer;font-family:inherit;}"
    ".msg-empty{color:var(--muted);font-size:13px;text-align:center;padding:24px;}"
    "footer{text-align:center;font-family:Consolas,'Courier New',monospace;font-size:12px;color:var(--muted);padding:24px 0;}"
    "</style></head><body>"
    "<div class='container'>"
    "<header class='hero'><div class='hero-avatar'>🖥️</div><h1>ESP32 实验室</h1><p class='hero-sub'>System Online | Uptime: <span id='uptime'>--</span> s</p></header>"
    "<hr>"
    "<section class='dashboard'><h2>环境监测</h2><div class='dashboard-content'>"
    "<div class='dashboard-left'>"
    "<div class='big-stat'><span class='stat-label'>温度</span><span id='temp'>--</span><span class='unit'> °C</span></div>"
    "<div class='big-stat'><span class='stat-label'>湿度</span><span id='humi'>--</span><span class='unit'> %</span></div>"
    "<div class='big-stat'><span class='stat-label'>光照</span><span id='light'>--</span><span class='unit'> Lx</span></div>"
    "<div class='big-stat'><span class='stat-label'>气压</span><span id='press'>--</span><span class='unit'> hPa</span></div>"
    "<div class='big-stat'><span class='stat-label'>海拔</span><span id='alt'>--</span><span class='unit'> m</span></div>"
    "</div><div class='dashboard-right'>"
    "<div class='progress-row'><label>温度</label><div class='progress-track'><div class='progress-fill' id='temp_bar' style='width:0%'></div></div></div>"
    "<div class='progress-row'><label>湿度</label><div class='progress-track'><div class='progress-fill' id='humi_bar' style='width:0%'></div></div></div>"
    "<div class='progress-row'><label>光照</label><div class='progress-track'><div class='progress-fill' id='light_bar' style='width:0%'></div></div></div>"
   
    "</div></div></section>"
    "<hr>"
    "<section class='game-section'><h2>复古游戏控制台</h2>"
    "<div class='game-card' id='game_card' tabindex='0'>"
    "<div class='game-inner'><div class='dpad-container'>"
    "<span class='dpad-btn empty'></span><button type='button' class='dpad-btn' id='btn_up'>↑</button><span class='dpad-btn empty'></span>"
    "<button type='button' class='dpad-btn' id='btn_left'>←</button><span class='dpad-btn empty'></span><button type='button' class='dpad-btn' id='btn_right'>→</button>"
    "<span class='dpad-btn empty'></span><button type='button' class='dpad-btn' id='btn_down'>↓</button><span class='dpad-btn empty'></span>"
    "</div><div class='action-btns'><button type='button' class='action-btn' id='btn_rotate'>旋转</button><button type='button' class='action-btn' id='btn_start'>开始<br>退出</button></div></div>"
    "<span class='hint' id='game_hint'>点击激活 · ESC 退出</span></div></section>"
    "<hr>"
    "<section class='guestbook'><h2>留言板</h2>"
    "<div class='msg-list' id='msg_list'><div class='msg-empty' id='msg_empty'>暂无留言，发送的消息将显示在设备屏幕上</div></div>"
    "<div class='msg-input-row'><input type='text' id='pager_input' placeholder='输入消息...' maxlength='63' autocomplete='off'>"
    "<button type='button' class='btn-send' id='pager_send'>发送</button></div></section>"
    "<hr>"
    "<section class='guestbook'><h2>问 AI</h2>"
    "<div class='msg-list' id='ai_ask_list'><div class='msg-empty' id='ai_ask_empty'>已发送的问题会显示在这里</div></div>"
    "<p class='msg-empty' id='ai_hint'>答案将显示在设备「AI 回答」页（约需几秒）</p>"
    "<div class='msg-input-row'><input type='text' id='ai_ask_input' placeholder='输入问题问 AI...' maxlength='500' autocomplete='off'>"
    "<button type='button' class='btn-send' id='ai_ask_send'>发送</button></div></section>"
    "<hr><footer>© ESP32 Lab | Heap: <span id='heap'>--</span> B</footer></div>"
    "<script>(function(){"
    "function vibrate(){if(navigator.vibrate)navigator.vibrate(10);}"
    "function updateStatus(){fetch('/api/status').then(function(r){return r.json();}).then(function(d){"
    "var tempP=Math.min(100,Math.max(0,(d.temp/50)*100));var humiP=Math.min(100,Math.max(0,d.humi));var lightP=Math.min(100,(d.light/2000)*100);var pressP=Math.min(100,Math.max(0,(d.press-900)/200*100));"
    "var t=document.getElementById('temp');if(t)t.textContent=d.temp.toFixed(1);var h=document.getElementById('humi');if(h)h.textContent=d.humi.toFixed(1);var l=document.getElementById('light');if(l)l.textContent=d.light;"
    "var p=document.getElementById('press');if(p)p.textContent=d.press.toFixed(1);var a=document.getElementById('alt');if(a)a.textContent=d.alt.toFixed(1);"
    "var u=document.getElementById('uptime');if(u)u.textContent=d.uptime;var he=document.getElementById('heap');if(he)he.textContent=d.free_heap;"
    "var tb=document.getElementById('temp_bar');if(tb)tb.style.width=tempP+'%';var hb=document.getElementById('humi_bar');if(hb)hb.style.width=humiP+'%';"
    "var lb=document.getElementById('light_bar');if(lb)lb.style.width=lightP+'%';var pb=document.getElementById('press_bar');if(pb)pb.style.width=pressP+'%';"
    "}).catch(function(e){console.error(e);});}"
    "setInterval(updateStatus,2000);updateStatus();"
    "var ws=null;function sendCmd(c){vibrate();if(ws&&ws.readyState===1)ws.send(c);}"
    "function bindBtn(id,cmd){var el=document.getElementById(id);if(!el)return;['touchstart','mousedown'].forEach(function(ev){el.addEventListener(ev,function(e){e.preventDefault();e.stopPropagation();sendCmd(cmd);});});}"
    "function connectWs(){var proto=(location.protocol==='https:')?'wss://':'ws://';ws=new WebSocket(proto+location.host+'/ws');ws.onclose=function(){setTimeout(connectWs,1500);};}"
    "bindBtn('btn_up','ACT_UP');bindBtn('btn_down','ACT_DOWN');bindBtn('btn_left','ACT_LEFT');bindBtn('btn_right','ACT_RIGHT');bindBtn('btn_rotate','ACT_ROTATE');bindBtn('btn_start','ACT_START');connectWs();"
    "var softDropIv=null;"
    "var gameCard=document.getElementById('game_card');var gameHint=document.getElementById('game_hint');var focusMode=false;"
    "function exitFocus(){focusMode=false;gameCard.classList.remove('focus-mode');gameCard.blur();if(gameHint)gameHint.textContent='点击激活 · ESC 退出';}"
    "function enterFocus(){focusMode=true;gameCard.classList.add('focus-mode');if(gameHint)gameHint.textContent='WASD/方向键 控制 · ESC 退出';}"
    "gameCard.addEventListener('click',function(e){e.stopPropagation();enterFocus();});"
    "document.addEventListener('click',function(){if(focusMode)exitFocus();});"
    "document.addEventListener('keydown',function(e){"
    "if(e.key==='Escape'){exitFocus();return;}"
    "var t=document.activeElement;if(t&&(t.tagName==='INPUT'||t.tagName==='TEXTAREA'))return;"
    "var cmd=null;if(e.key==='w'||e.key==='W')cmd='ACT_UP';else if(e.key==='s'||e.key==='S')cmd='ACT_DOWN';else if(e.key==='a'||e.key==='A')cmd='ACT_LEFT';"
    "else if(e.key==='d'||e.key==='D')cmd='ACT_RIGHT';else if(e.key==='ArrowUp')cmd='ACT_UP';else if(e.key==='ArrowDown')cmd='ACT_DOWN';"
    "else if(e.key==='ArrowLeft')cmd='ACT_LEFT';else if(e.key==='ArrowRight')cmd='ACT_RIGHT';"
    "else if(e.key===' ')cmd='ACT_ROTATE';else if(e.key==='Enter')cmd='ACT_START';"
    "if(cmd&&focusMode){e.preventDefault();sendCmd(cmd);"
    "if(cmd==='ACT_DOWN'&&(e.key==='s'||e.key==='S')&&!softDropIv){softDropIv=setInterval(function(){if(ws&&ws.readyState===1)ws.send('ACT_DOWN');},80);}}});"
    "document.addEventListener('keyup',function(e){if((e.key==='s'||e.key==='S')&&softDropIv){clearInterval(softDropIv);softDropIv=null;}});"
    "var msgList=document.getElementById('msg_list');var msgEmpty=document.getElementById('msg_empty');var pagerInput=document.getElementById('pager_input');var pagerSend=document.getElementById('pager_send');"
    "function addBubble(txt){if(msgEmpty)msgEmpty.style.display='none';if(!msgList)return;var b=document.createElement('div');b.className='msg-bubble';b.textContent=txt;msgList.appendChild(b);msgList.scrollTop=msgList.scrollHeight;}"
    "pagerSend.addEventListener('click',function(){var txt=(pagerInput.value||'').trim();if(!txt)return;pagerInput.value='';addBubble(txt);"
    "fetch('/api/pager',{method:'POST',headers:{'Content-Type':'text/plain; charset=utf-8'},body:txt}).then(function(r){return r.json();}).then(function(o){if(!o.ok)addBubble('[发送失败]');}).catch(function(){addBubble('[请求失败]');});});"
    "pagerInput.addEventListener('keydown',function(e){if(e.key==='Enter'){e.preventDefault();pagerSend.click();}});"
    "var aiHint=document.getElementById('ai_hint');var aiList=document.getElementById('ai_ask_list');var aiEmpty=document.getElementById('ai_ask_empty');var aiInput=document.getElementById('ai_ask_input');var aiSend=document.getElementById('ai_ask_send');"
    "function addAiBubble(txt){if(aiEmpty)aiEmpty.style.display='none';if(!aiList)return;var b=document.createElement('div');b.className='msg-bubble';b.textContent='问：'+txt;aiList.appendChild(b);aiList.scrollTop=aiList.scrollHeight;}"
    "function sendAiAsk(){var txt=(aiInput.value||'').trim();if(!txt)return;addAiBubble(txt);if(aiHint){aiHint.textContent='请求中...';aiHint.style.display='block';}"
    "fetch('/api/ai_ask',{method:'POST',headers:{'Content-Type':'application/json; charset=utf-8'},body:JSON.stringify({question:txt})}).then(function(r){return r.json();}).then(function(o){"
    "if(aiHint){aiHint.style.display='block';aiHint.textContent=o.ok?'已发送，请在设备「AI 回答」页查看':'发送失败: '+(o.err||'');}if(o.ok)aiInput.value='';}).catch(function(){if(aiHint){aiHint.style.display='block';aiHint.textContent='请求失败';}});}"
    "if(aiSend)aiSend.addEventListener('click',sendAiAsk);if(aiInput)aiInput.addEventListener('keydown',function(e){if(e.key==='Enter'){e.preventDefault();sendAiAsk();}});})();</script></body></html>";

static esp_err_t merged_page_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, MERGED_PAGE_HTML, HTTPD_RESP_USE_STRLEN);
}

/* ------------------------- /ws: WebSocket 手柄通道 ------------------------- */

static esp_err_t ws_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        /* WebSocket 握手由 HTTPD 内部完成，这里无需处理 */
        return ESP_OK;
    }

    httpd_ws_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.type = HTTPD_WS_TYPE_TEXT;

    /* 先探测长度 */
    esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);
    if (ret != ESP_OK || frame.len == 0) {
        return ret;
    }

    char buf[32] = {0};
    if (frame.len >= sizeof(buf)) {
        /* 指令过长直接丢弃，避免栈溢出 */
        return ESP_OK;
    }

    frame.payload = (uint8_t *)buf;
    ret = httpd_ws_recv_frame(req, &frame, frame.len);
    if (ret != ESP_OK) {
        return ret;
    }
    buf[frame.len] = '\0';

    /* 极简解析：根据字符串映射到 game_remote_input，不做日志打印以降低延迟 */
    game_remote_cmd_t cmd;
    if      (strcmp(buf, "ACT_UP")     == 0) cmd = GAME_REMOTE_CMD_UP;
    else if (strcmp(buf, "ACT_DOWN")   == 0) cmd = GAME_REMOTE_CMD_DOWN;
    else if (strcmp(buf, "ACT_LEFT")   == 0) cmd = GAME_REMOTE_CMD_LEFT;
    else if (strcmp(buf, "ACT_RIGHT")  == 0) cmd = GAME_REMOTE_CMD_RIGHT;
    else if (strcmp(buf, "ACT_ROTATE") == 0) cmd = GAME_REMOTE_CMD_ROTATE;
    else if (strcmp(buf, "ACT_START")  == 0) cmd = GAME_REMOTE_CMD_START;
    else return ESP_OK; /* 未知指令直接忽略 */

    game_remote_input(cmd);
    return ESP_OK;
}
/* ------------------------- 服务器启动 ------------------------- */

esp_err_t web_server_start(void)
{
    if (s_server != NULL) {
        /* 已经启动过，直接返回 */
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;

    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_WS, "Failed to start httpd: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }

    /* 注册 /api/status */
    httpd_uri_t api_status = {
        .uri      = "/api/status",
        .method   = HTTP_GET,
        .handler  = api_status_get_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &api_status);

    /* 注册 POST /api/pager：网页发消息到设备 */
    httpd_uri_t api_pager = {
        .uri      = "/api/pager",
        .method   = HTTP_POST,
        .handler  = api_pager_post_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &api_pager);

    /* 注册 POST /api/ai_ask：网页/App 发问题，设备调 DeepSeek 并写入 AI 回答 */
    httpd_uri_t api_ai_ask = {
        .uri      = "/api/ai_ask",
        .method   = HTTP_POST,
        .handler  = api_ai_ask_post_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &api_ai_ask);

    /* 合并页（监控+手柄+发消息）：仅根路径 /，访问地址统一为 http://<IP> */
    httpd_uri_t merged = {
        .uri      = "/",
        .method   = HTTP_GET,
        .handler  = merged_page_get_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &merged);

    /* 注册 /ws WebSocket 通道 */
    httpd_uri_t ws = {
        .uri        = "/ws",
        .method     = HTTP_GET,
        .handler    = ws_handler,
        .user_ctx   = NULL,
        .is_websocket = true,
    };
    httpd_register_uri_handler(s_server, &ws);

    ESP_LOGI(TAG_WS, "Web server started on port %d", config.server_port);
    ESP_LOGI(TAG_WS, "Console: GET / (visit http://<IP> only)");
    ESP_LOGI(TAG_WS, "API: GET /api/status, POST /api/pager, POST /api/ai_ask");
    return ESP_OK;
}

