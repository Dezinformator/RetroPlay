#include <Arduino.h>

#if __has_include("config_wifi.h")
#include "config_wifi.h"
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>
#include "wifi_upload.h"

// ============================================================
//  wifi_upload.cpp — файловый менеджер SD карты по WiFi
//
//  ИСПРАВЛЕНО:
//    - Убран баг с raw string R"()" — символ ) в "SD Card)"
//      преждевременно закрывал строку, HTML ломался,
//      загрузка файлов работала некорректно и могла
//      повредить файловую систему SD карты
//    - Добавлена обработка ошибок записи
//    - Файл гарантированно закрывается при обрыве соединения
//    - Неполный файл удаляется при прерванной загрузке
//    - Проверка размера файла после записи
// ============================================================

static WebServer server(80);

// ── Вспомогательные ──────────────────────────────────────────

static String formatSize(size_t bytes) {
    if (bytes < 1024)        return String(bytes) + " B";
    if (bytes < 1024*1024)   return String(bytes / 1024) + " KB";
    return String(bytes / (1024*1024)) + " MB";
}

static String buildFileList() {
    String rows = "";
    File root = SD.open("/");
    if (!root) return "<tr><td colspan='3' style='color:#555;text-align:center'>SD не доступна</td></tr>";
    File f = root.openNextFile();
    while (f) {
        if (!f.isDirectory()) {
            String name = String(f.name());
            if (name.startsWith("/")) name = name.substring(1);
            String sz = formatSize(f.size());
            rows += "<tr>";
            rows += "<td><a href='/download?f=/" + name + "' style='color:#0ff'>" + name + "</a></td>";
            rows += "<td style='text-align:right;color:#888'>" + sz + "</td>";
            rows += "<td style='text-align:center'>";
            rows += "<a href='/delete?f=/" + name + "' ";
            rows += "onclick=\"return confirm('Удалить " + name + "?')\" ";
            rows += "style='color:#f44;text-decoration:none'>&#x2715;</a>";
            rows += "</td></tr>";
        }
        f.close();
        f = root.openNextFile();
    }
    root.close();
    if (rows.isEmpty())
        rows = "<tr><td colspan='3' style='color:#555;text-align:center'>Карта пуста</td></tr>";
    return rows;
}

// Строим HTML без R"()" — только конкатенация строк
// Это исключает баг с символом ) в тексте
static String buildPage(String message = "", bool isError = false) {
    String sdInfo = (SD.cardSize() > 0)
        ? formatSize(SD.usedBytes()) + " / " + formatSize(SD.totalBytes())
        : "SD недоступна";

    String msgBlock = "";
    if (message.length() > 0) {
        String cls = isError ? "msg err" : "msg";
        msgBlock = "<div class='" + cls + "'>" + message + "</div>";
    }

    String h = "";
    h += "<!DOCTYPE html><html><head>";
    h += "<meta charset='utf-8'>";
    h += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
    h += "<title>RETRO PLAY - SD Manager</title>";
    h += "<style>";
    h += "*{box-sizing:border-box;margin:0;padding:0}";
    h += "body{font-family:monospace;background:#0a0a0a;color:#ccc;max-width:600px;margin:0 auto;padding:1em}";
    h += "h1{color:#ff0;text-align:center;margin:0.5em 0;font-size:1.4em;letter-spacing:2px}";
    h += "h2{color:#0f0;font-size:0.9em;margin:1em 0 0.4em;text-transform:uppercase;letter-spacing:1px}";
    h += ".msg{background:#1a2a1a;color:#0f0;padding:0.6em;border:1px solid #0f0;border-radius:4px;margin:0.5em 0;font-size:0.9em;text-align:center}";
    h += ".err{background:#2a1a1a;color:#f44;border-color:#f44}";
    h += "table{width:100%;border-collapse:collapse}";
    h += "tr:hover td{background:#1a1a1a}";
    h += "td{padding:0.4em 0.5em;border-bottom:1px solid #222;font-size:0.85em}";
    h += "td:first-child{word-break:break-all}";
    h += ".upload{background:#111;border:1px solid #333;border-radius:6px;padding:1em;margin-top:1em}";
    h += "input[type=file]{color:#ccc;width:100%;padding:0.3em 0;font-size:0.85em}";
    h += ".btn{display:inline-block;padding:0.5em 1.5em;background:#0f0;color:#000;border:none;";
    h += "border-radius:4px;cursor:pointer;font-family:monospace;font-size:0.9em;font-weight:bold;margin-top:0.5em}";
    h += ".btn:hover{background:#ff0}";
    h += ".note{color:#555;font-size:0.75em;margin-top:0.4em}";
    h += "</style></head><body>";
    h += "<h1>&#9830; RETRO PLAY</h1>";
    h += "<h2>&#9658; SD Card: " + sdInfo + "</h2>";
    h += msgBlock;
    h += "<table>";
    h += "<tr style='color:#555;font-size:0.75em'><td>FILE</td><td style='text-align:right'>SIZE</td><td style='text-align:center'>DEL</td></tr>";
    h += buildFileList();
    h += "</table>";
    h += "<div class='upload'>";
    h += "<h2>&#9658; Upload file</h2>";
    h += "<form method='POST' action='/upload' enctype='multipart/form-data'>";
    h += "<input type='file' name='file'><br>";
    h += "<button class='btn' type='submit'>UPLOAD</button>";
    h += "<div class='note'>Файл с тем же именем будет перезаписан.<br>";
    h += "Дождитесь страницы подтверждения перед закрытием вкладки.</div>";
    h += "</form></div>";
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
    server.sendHeader("Content-Length", String(f.size()));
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
        server.send(200, "text/html; charset=utf-8", buildPage("Удалён: " + name));
    } else {
        server.send(404, "text/html; charset=utf-8", buildPage("Файл не найден: " + name, true));
    }
}

// ── Загрузка файла ────────────────────────────────────────────

static File   uploadFile;
static bool   uploadOk    = false;
static size_t uploadTotal = 0;
static String uploadName  = "";

static void handleUploadDone() {
    if (uploadOk) {
        String msg = "Загружен: " + uploadName + " (" + formatSize(uploadTotal) + ")";
        server.send(200, "text/html; charset=utf-8", buildPage(msg));
        Serial.printf("[WiFi] OK: %s\n", msg.c_str());
    } else {
        String msg = "Ошибка записи: " + uploadName;
        server.send(500, "text/html; charset=utf-8", buildPage(msg, true));
        Serial.printf("[WiFi] FAIL: %s\n", msg.c_str());
    }
}

static void handleFileUpload() {
    HTTPUpload& upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        uploadOk    = false;
        uploadTotal = 0;
        uploadName  = upload.filename;
        String path = "/" + upload.filename;

        // Закрываем предыдущий файл на случай незакрытого от прошлой сессии
        if (uploadFile) uploadFile.close();

        if (SD.exists(path)) SD.remove(path);
        uploadFile = SD.open(path, FILE_WRITE);
        if (!uploadFile) {
            Serial.printf("[WiFi] Ошибка открытия файла: %s\n", path.c_str());
        } else {
            Serial.printf("[WiFi] Начало загрузки: %s\n", path.c_str());
        }

    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile) {
            size_t written = uploadFile.write(upload.buf, upload.currentSize);
            if (written != upload.currentSize) {
                // Ошибка записи — закрываем файл немедленно
                Serial.printf("[WiFi] Ошибка записи: %d из %d байт\n",
                              written, upload.currentSize);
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
                size_t savedSize = check.size();
                check.close();
                if (savedSize == upload.totalSize) {
                    uploadOk = true;
                    Serial.printf("[WiFi] Записан: %s (%d байт) — OK\n",
                                  path.c_str(), savedSize);
                } else {
                    Serial.printf("[WiFi] Размер не совпадает: %d != %d\n",
                                  savedSize, upload.totalSize);
                }
            }
        }

    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        // Загрузка прервана — удаляем неполный файл чтобы не портить FAT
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
        Serial.println("\n[WiFi] Не подключились — работаем без WiFi");
        return;
    }
    Serial.printf("\n[WiFi] IP: %s\n", WiFi.localIP().toString().c_str());
    server.on("/",         HTTP_GET,  handleRoot);
    server.on("/download", HTTP_GET,  handleDownload);
    server.on("/delete",   HTTP_GET,  handleDelete);
    server.on("/upload",   HTTP_POST, handleUploadDone, handleFileUpload);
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