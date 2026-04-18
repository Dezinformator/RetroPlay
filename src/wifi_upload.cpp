#include <Arduino.h>

#if __has_include("config_wifi.h")
#include "config_wifi.h"
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>
#include "wifi_upload.h"

// ============================================================
//  wifi_upload.cpp — файловый менеджер SD по WiFi
//
//  Новое:
//    - Мультивыделение файлов (атрибут multiple на input)
//    - Прогресс-бар на каждый файл + общий прогресс
//    - Файлы грузятся последовательно через XHR в JS-цикле
//    - Прогресс считается браузером (xhr.upload.onprogress),
//      ESP32 просто принимает данные — нет WebSockets, нет нагрузки
//    - Отдельный endpoint POST /upload_single для каждого файла
//    - Кнопка "Выбрать всё" / снять выделение
// ============================================================

static WebServer server(80);

// ── Вспомогательные ──────────────────────────────────────────

static String formatSize(size_t bytes) {
    if (bytes < 1024)       return String(bytes) + " B";
    if (bytes < 1024*1024)  return String(bytes / 1024) + " KB";
    return String(bytes / (1024*1024)) + " MB";
}

static String buildFileRows() {
    String rows = "";
    File root = SD.open("/");
    if (!root) return "<tr><td colspan='4' class='empty'>SD недоступна</td></tr>";
    File f = root.openNextFile();
    while (f) {
        if (!f.isDirectory()) {
            String name = String(f.name());
            if (name.startsWith("/")) name = name.substring(1);
            String sz = formatSize(f.size());
            rows += "<tr>";
            // Чекбокс для мультивыделения
            rows += "<td class='chk'><input type='checkbox' class='fcheck' value='" + name + "'></td>";
            rows += "<td><a href='/download?f=/" + name + "' class='flink'>" + name + "</a></td>";
            rows += "<td class='sz'>" + sz + "</td>";
            rows += "<td class='del'><a href='/delete?f=/" + name + "' "
                    "onclick=\"return confirm('Удалить " + name + "?')\" "
                    "class='dbtn'>&#x2715;</a></td>";
            rows += "</tr>";
        }
        f.close();
        f = root.openNextFile();
    }
    root.close();
    if (rows.isEmpty())
        rows = "<tr><td colspan='4' class='empty'>Карта пуста</td></tr>";
    return rows;
}

// ── Главная страница ──────────────────────────────────────────

static String buildPage(String msg = "", bool isErr = false) {
    String sdInfo = (SD.cardSize() > 0)
        ? formatSize(SD.usedBytes()) + " / " + formatSize(SD.totalBytes())
        : "SD недоступна";

    String msgBlock = "";
    if (msg.length() > 0) {
        String cls = isErr ? "msg err" : "msg ok";
        msgBlock = "<div class='" + cls + "'>" + msg + "</div>";
    }

    String h = "";
    h += "<!DOCTYPE html><html><head>";
    h += "<meta charset='utf-8'>";
    h += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
    h += "<title>RETRO PLAY - SD</title>";
    h += "<style>";
    h += "*{box-sizing:border-box;margin:0;padding:0}";
    h += "body{font-family:monospace;background:#0a0a0a;color:#ccc;max-width:640px;margin:0 auto;padding:1em}";
    h += "h1{color:#ff0;text-align:center;margin:.5em 0;font-size:1.4em;letter-spacing:2px}";
    h += "h2{color:#0f0;font-size:.85em;margin:.8em 0 .3em;text-transform:uppercase;letter-spacing:1px}";
    h += ".msg{padding:.5em .8em;border-radius:4px;margin:.4em 0;font-size:.85em;text-align:center}";
    h += ".ok{background:#0a1a0a;color:#0f0;border:1px solid #0f0}";
    h += ".err{background:#1a0a0a;color:#f44;border:1px solid #f44}";
    // Таблица файлов
    h += "table{width:100%;border-collapse:collapse;margin-top:.3em}";
    h += "tr:hover td{background:#111}";
    h += "td{padding:.35em .4em;border-bottom:1px solid #1a1a1a;font-size:.82em;vertical-align:middle}";
    h += "td.chk{width:28px;text-align:center}";
    h += "td.sz{text-align:right;color:#666;white-space:nowrap;width:70px}";
    h += "td.del{text-align:center;width:30px}";
    h += "td.empty{text-align:center;color:#444;padding:1em}";
    h += "input[type=checkbox]{width:15px;height:15px;accent-color:#0f0;cursor:pointer}";
    h += ".flink{color:#0ff;text-decoration:none;word-break:break-all}";
    h += ".flink:hover{color:#ff0}";
    h += ".dbtn{color:#f44;text-decoration:none;font-size:1.1em}";
    h += ".dbtn:hover{color:#ff0}";
    // Панель действий над таблицей
    h += ".tbar{display:flex;gap:.5em;align-items:center;margin:.5em 0;flex-wrap:wrap}";
    h += ".tbtn{padding:.3em .9em;border:1px solid #333;background:#111;color:#aaa;"
         "font-family:monospace;font-size:.78em;cursor:pointer;border-radius:3px}";
    h += ".tbtn:hover{border-color:#f44;color:#f44}";
    // Зона загрузки
    h += ".upload{background:#0d0d0d;border:1px solid #222;border-radius:6px;padding:.9em;margin-top:.8em}";
    h += "input[type=file]{color:#ccc;width:100%;padding:.3em 0;font-size:.82em;cursor:pointer}";
    h += ".upbtn{display:inline-block;padding:.5em 1.4em;background:#0f0;color:#000;border:none;"
         "border-radius:4px;cursor:pointer;font-family:monospace;font-size:.9em;font-weight:bold;"
         "margin-top:.5em}";
    h += ".upbtn:hover{background:#ff0}";
    h += ".upbtn:disabled{background:#333;color:#666;cursor:not-allowed}";
    // Прогресс
    h += ".prog-wrap{margin-top:.7em;display:none}";
    h += ".prog-label{font-size:.78em;color:#aaa;margin-bottom:.25em}";
    h += ".prog-bar-bg{width:100%;height:14px;background:#1a1a1a;border-radius:3px;overflow:hidden;"
         "border:1px solid #333}";
    h += ".prog-bar{height:100%;width:0%;background:#0f0;transition:width .1s linear;border-radius:2px}";
    h += ".prog-status{font-size:.75em;color:#555;margin-top:.2em;min-height:1em}";
    h += ".prog-total-bg{width:100%;height:8px;background:#1a1a1a;border-radius:2px;overflow:hidden;"
         "margin-top:.5em;border:1px solid #222}";
    h += ".prog-total{height:100%;width:0%;background:#ff0;transition:width .15s linear}";
    h += ".note{color:#444;font-size:.72em;margin-top:.4em}";
    h += "</style></head><body>";

    h += "<h1>&#9830; RETRO PLAY</h1>";
    h += "<h2>&#9658; SD: " + sdInfo + "</h2>";
    h += msgBlock;

    // Таблица файлов с чекбоксами
    h += "<div class='tbar'>";
    h += "<button class='tbtn' onclick='selAll()'>&#9746; Выбрать все</button>";
    h += "<button class='tbtn' onclick='selNone()'>&#9744; Снять</button>";
    h += "<button class='tbtn' id='delbtn' onclick='delSelected()' style='display:none'>"
         "&#x2715; Удалить выбранные</button>";
    h += "</div>";

    h += "<table>";
    h += "<tr style='color:#333;font-size:.72em'>"
         "<td></td><td>FILE</td><td class='sz'>SIZE</td><td></td></tr>";
    h += buildFileRows();
    h += "</table>";

    // Зона загрузки
    h += "<div class='upload'>";
    h += "<h2>&#9658; Загрузить файлы</h2>";
    h += "<input type='file' id='fileinput' multiple><br>";
    h += "<button class='upbtn' id='upbtn' onclick='startUpload()'>UPLOAD</button>";

    // Прогресс текущего файла
    h += "<div class='prog-wrap' id='progwrap'>";
    h += "<div class='prog-label' id='proglabel'>Загрузка...</div>";
    h += "<div class='prog-bar-bg'><div class='prog-bar' id='progbar'></div></div>";
    h += "<div class='prog-status' id='progstatus'></div>";
    // Общий прогресс (все файлы)
    h += "<div style='font-size:.72em;color:#555;margin-top:.4em'>Общий прогресс:</div>";
    h += "<div class='prog-total-bg'><div class='prog-total' id='progtotal'></div></div>";
    h += "</div>";

    h += "<div class='note'>Выберите один или несколько файлов.<br>"
         "Файл с тем же именем будет перезаписан.</div>";
    h += "</div>";  // .upload

    // ── JavaScript ───────────────────────────────────────────
    h += "<script>";

    // Подсветка кнопки "Удалить выбранные" при изменении чекбоксов
    h += "document.addEventListener('change',function(e){"
         "if(e.target.classList.contains('fcheck')){"
         "var n=document.querySelectorAll('.fcheck:checked').length;"
         "document.getElementById('delbtn').style.display=n>0?'inline-block':'none';"
         "}});";

    // Выбрать все / снять
    h += "function selAll(){"
         "document.querySelectorAll('.fcheck').forEach(function(c){c.checked=true;});"
         "document.getElementById('delbtn').style.display='inline-block';}";
    h += "function selNone(){"
         "document.querySelectorAll('.fcheck').forEach(function(c){c.checked=false;});"
         "document.getElementById('delbtn').style.display='none';}";

    // Удалить выбранные — последовательные fetch-запросы
    h += "function delSelected(){"
         "var checked=Array.from(document.querySelectorAll('.fcheck:checked')).map(function(c){return c.value;});"
         "if(checked.length===0)return;"
         "if(!confirm('Удалить '+checked.length+' файл(ов)?'))return;"
         "var chain=Promise.resolve();"
         "checked.forEach(function(name){"
         "chain=chain.then(function(){"
         "return fetch('/delete?f=/'+encodeURIComponent(name)).then(function(){});});});"
         "chain.then(function(){location.reload();});}";

    // ── Главная функция загрузки ─────────────────────────────
    // Загружает файлы по одному через XHR.
    // Прогресс каждого файла отображается через xhr.upload.onprogress —
    // это стандартный браузерный механизм, ESP32 ничего дополнительного не делает.
    h += "function startUpload(){"
         "var files=document.getElementById('fileinput').files;"
         "if(files.length===0){alert('Выберите файлы');return;}"
         "document.getElementById('upbtn').disabled=true;"
         "document.getElementById('progwrap').style.display='block';"
         "uploadNext(files,0,files.length);}";

    h += "function uploadNext(files,idx,total){"
         "if(idx>=total){"
         // Все файлы загружены
         "document.getElementById('proglabel').textContent='Готово! '+total+' файл(ов) загружено';"
         "document.getElementById('progbar').style.width='100%';"
         "document.getElementById('progtotal').style.width='100%';"
         "document.getElementById('progstatus').textContent='';"
         "setTimeout(function(){location.reload();},1200);"
         "return;}"

         "var file=files[idx];"
         "var label=document.getElementById('proglabel');"
         "var bar=document.getElementById('progbar');"
         "var status=document.getElementById('progstatus');"
         "var total_bar=document.getElementById('progtotal');"

         // Обновляем метку текущего файла
         "label.textContent='('+(idx+1)+'/'+total+') '+file.name;"
         "bar.style.width='0%';"
         "bar.style.background='#0f0';"
         "status.textContent='';"

         // Общий прогресс по количеству файлов
         "total_bar.style.width=Math.round(idx/total*100)+'%';"

         "var xhr=new XMLHttpRequest();"

         // Прогресс текущего файла — браузер вычисляет сам по байтам
         "xhr.upload.onprogress=function(e){"
         "if(e.lengthComputable){"
         "var pct=Math.round(e.loaded/e.total*100);"
         "bar.style.width=pct+'%';"
         "var loaded=e.loaded<1048576?(Math.round(e.loaded/1024)+' KB'):(Math.round(e.loaded/1048576*10)/10+' MB');"
         "var total_sz=e.total<1048576?(Math.round(e.total/1024)+' KB'):(Math.round(e.total/1048576*10)/10+' MB');"
         "status.textContent=loaded+' / '+total_sz+' ('+pct+'%)';"
         "}};"

         "xhr.onload=function(){"
         "if(xhr.status===200){"
         "bar.style.background='#ff0';"  // жёлтый = файл принят
         "uploadNext(files,idx+1,total);"  // переходим к следующему
         "}else{"
         "bar.style.background='#f44';"
         "status.textContent='Ошибка: '+xhr.status;"
         "document.getElementById('upbtn').disabled=false;"
         "}};"

         "xhr.onerror=function(){"
         "bar.style.background='#f44';"
         "status.textContent='Ошибка соединения';"
         "document.getElementById('upbtn').disabled=false;};"

         "var fd=new FormData();"
         "fd.append('file',file);"
         "xhr.open('POST','/upload_single',true);"
         "xhr.send(fd);}";

    h += "</script>";
    h += "</body></html>";
    return h;
}

// ── Обработчики ──────────────────────────────────────────────

static void handleRoot() {
    server.send(200, "text/html; charset=utf-8", buildPage());
}

static void handleDownload() {
    if (!server.hasArg("f")) { server.send(400, "text/plain", "no file"); return; }
    String path = server.arg("f");
    if (!SD.exists(path)) { server.send(404, "text/plain", "not found"); return; }
    File f = SD.open(path, FILE_READ);
    if (!f) { server.send(500, "text/plain", "open failed"); return; }
    String name = path.substring(path.lastIndexOf('/') + 1);
    server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
    server.setContentLength(f.size());
    server.send(200, "application/octet-stream", "");
    uint8_t buf[4096];
    while (f.available()) {
        int n = f.read(buf, sizeof(buf));
        if (n > 0) server.sendContent((const char*)buf, n);
    }
    f.close();
}

static void handleDelete() {
    if (!server.hasArg("f")) { server.send(400, "text/plain", "no file"); return; }
    String path = server.arg("f");
    String name = path.substring(path.lastIndexOf('/') + 1);
    if (SD.exists(path)) {
        SD.remove(path);
        Serial.printf("[WiFi] Удалён: %s\n", path.c_str());
        // Если запрос от JS (fetch) — просто 200 OK
        // Если от браузера напрямую — редирект на главную,
        // чтобы URL сменился на / и обновление страницы не вызывало 404
        String accept = server.header("Accept");
        if (accept.indexOf("text/html") >= 0) {
            server.sendHeader("Location", "/");
            server.send(302, "text/plain", "");
        } else {
            server.send(200, "text/plain", "ok");
        }
    } else {
        server.send(404, "text/plain", "not found");
    }
}

// ── Загрузка одного файла (вызывается XHR для каждого файла) ─

static File   uploadFile;
static bool   uploadOk    = false;
static size_t uploadTotal = 0;
static String uploadName  = "";

static void handleUploadSingleDone() {
    if (uploadOk) {
        server.send(200, "text/plain", "ok:" + uploadName);
        Serial.printf("[WiFi] OK: %s (%u байт)\n", uploadName.c_str(), uploadTotal);
    } else {
        server.send(500, "text/plain", "fail:" + uploadName);
        Serial.printf("[WiFi] FAIL: %s\n", uploadName.c_str());
    }
}

static void handleFileUpload() {
    HTTPUpload& upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        uploadOk    = false;
        uploadTotal = 0;
        uploadName  = upload.filename;
        String path = "/" + upload.filename;

        if (uploadFile) uploadFile.close();
        if (SD.exists(path)) SD.remove(path);

        uploadFile = SD.open(path, FILE_WRITE);
        if (!uploadFile) {
            Serial.printf("[WiFi] Ошибка открытия: %s\n", path.c_str());
        } else {
            Serial.printf("[WiFi] Начало: %s\n", path.c_str());
        }

    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile) {
            size_t written = uploadFile.write(upload.buf, upload.currentSize);
            if (written != upload.currentSize) {
                Serial.printf("[WiFi] Ошибка записи: %d из %d\n", written, upload.currentSize);
                uploadFile.close();
            } else {
                uploadTotal += written;
            }
        }

    } else if (upload.status == UPLOAD_FILE_END) {
        if (uploadFile) {
            uploadFile.close();
            // Проверяем размер записанного файла
            String path = "/" + upload.filename;
            File check = SD.open(path, FILE_READ);
            if (check) {
                uploadOk = (check.size() == upload.totalSize);
                check.close();
                if (!uploadOk)
                    Serial.printf("[WiFi] Размер не совпадает: %u != %u\n",
                                  (unsigned)upload.totalSize, (unsigned)uploadTotal);
            }
        }

    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (uploadFile) {
            uploadFile.close();
            String path = "/" + upload.filename;
            SD.remove(path);
            Serial.printf("[WiFi] Прервано, файл удалён: %s\n", path.c_str());
        }
        uploadOk = false;
    }
}

// ── Публичные функции ─────────────────────────────────────────

void wifi_upload_start() {
    Serial.printf("[WiFi] Подключение к %s", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500); Serial.print("."); attempts++;
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("\n[WiFi] Не подключились — без WiFi");
        return;
    }
    Serial.printf("\n[WiFi] IP: %s\n", WiFi.localIP().toString().c_str());

    // Нужен заголовок Accept для различия fetch vs обычный браузер в handleDelete
    const char* headers[] = {"Accept"};
    server.collectHeaders(headers, 1);

    server.on("/",              HTTP_GET,  handleRoot);
    server.on("/download",      HTTP_GET,  handleDownload);
    server.on("/delete",        HTTP_GET,  handleDelete);
    // Отдельный endpoint для одиночной загрузки через XHR
    server.on("/upload_single", HTTP_POST, handleUploadSingleDone, handleFileUpload);
    server.begin();
    Serial.println("[WiFi] Файловый менеджер запущен");
}

void wifi_upload_loop() {
    if (WiFi.status() == WL_CONNECTED) server.handleClient();
}

#else
void wifi_upload_start() {}
void wifi_upload_loop()  {}
#endif