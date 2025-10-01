#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>

// Configuration
#define BUTTON_PIN 0  // GPIO0 (typically the BOOT button)
#define LED_PIN 2     // GPIO2 (built-in LED)

void loadWiFiCredentials();
void checkButtonPress();
void startConfigMode();
void connectToWiFi();
void setupServerRoutes();

// Global objects
WebServer server(80);
Preferences preferences;

// WiFi credentials
String wifi_ssid = "";
String wifi_password = "";

// States
bool configMode = false;
unsigned long configStartTime = 0;
const unsigned long CONFIG_TIMEOUT = 5 * 60 * 1000; // 5 minutes

void setup() {
    Serial.begin(115200);
    
    // Initialize pins
    pinMode(BUTTON_PIN, INPUT_PULLUP);
    pinMode(LED_PIN, OUTPUT);
    
    // Initialize file system
    if (!LittleFS.begin(true)) {
        Serial.println("LittleFS Mount Failed");
        return;
    }
    
    // Initialize preferences
    preferences.begin("wifi-config", false);
    
    // Load saved WiFi credentials
    loadWiFiCredentials();
    
    // Check if button is pressed on startup
    checkButtonPress();
    
    // If no credentials saved or button pressed, start config mode
    if (wifi_ssid == "" || configMode) {
        startConfigMode();
    } else {
        connectToWiFi();
    }
}

void loop() {
    if (configMode) {
        server.handleClient();
        
        // Check for config mode timeout
        if (millis() - configStartTime > CONFIG_TIMEOUT) {
            Serial.println("Config mode timeout");
            if (wifi_ssid != "") {
                connectToWiFi();
            } else {
                ESP.restart();
            }
        }
        
        // Blink LED slowly in config mode
        digitalWrite(LED_PIN, (millis() / 1000) % 2);
    } else {
        // Check WiFi connection status
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("WiFi connection lost. Reconnecting...");
            connectToWiFi();
        }
        
        // Solid LED when connected
        digitalWrite(LED_PIN, HIGH);
    }
    
    // Check for button press during operation
    if (digitalRead(BUTTON_PIN) == LOW) {
        delay(50); // Debounce
        if (digitalRead(BUTTON_PIN) == LOW) {
            Serial.println("Button pressed - entering config mode");
            startConfigMode();
            while (digitalRead(BUTTON_PIN) == LOW) {
                delay(10);
            }
        }
    }
}

void checkButtonPress() {
    // Check if button is pressed during startup (hold for 3 seconds)
    if (digitalRead(BUTTON_PIN) == LOW) {
        Serial.println("Button held during startup");
        delay(3000);
        if (digitalRead(BUTTON_PIN) == LOW) {
            configMode = true;
            Serial.println("Entering config mode by button press");
        }
    }
}

void loadWiFiCredentials() {
    wifi_ssid = preferences.getString("ssid", "");
    wifi_password = preferences.getString("password", "");
    
    Serial.println("Loaded WiFi credentials:");
    Serial.println("SSID: " + wifi_ssid);
    Serial.println("Password: " + String(wifi_password.length() > 0 ? "***" : ""));
}

void saveWiFiCredentials(const String& ssid, const String& password) {
    preferences.putString("ssid", ssid);
    preferences.putString("password", password);
    wifi_ssid = ssid;
    wifi_password = password;
    Serial.println("WiFi credentials saved");
}

void startConfigMode() {
    configMode = true;
    configStartTime = millis();
    
    // Disconnect from WiFi if connected
    WiFi.disconnect();
    delay(1000);
    
    // Start SoftAP
    String ap_ssid = "ESP32-Config-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    WiFi.softAP(ap_ssid.c_str());
    
    Serial.println("Configuration Mode Started");
    Serial.println("AP SSID: " + ap_ssid);
    Serial.println("AP IP: " + WiFi.softAPIP().toString());
    
    // Setup web server routes
    setupServerRoutes();
    server.begin();
    
    Serial.println("HTTP server started");
}

void connectToWiFi() {
    configMode = false;
    
    Serial.println("Connecting to WiFi: " + wifi_ssid);
    WiFi.begin(wifi_ssid.c_str(), wifi_password.c_str());
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        Serial.print(".");
        attempts++;
        digitalWrite(LED_PIN, !digitalRead(LED_PIN)); // Blink during connection attempt
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi connected!");
        Serial.println("IP address: " + WiFi.localIP().toString());
        digitalWrite(LED_PIN, HIGH); // Solid LED when connected
    } else {
        Serial.println("\nFailed to connect to WiFi");
        startConfigMode(); // Fall back to config mode
    }
}

void setupServerRoutes() {
    // Serve static files
    server.on("/", HTTP_GET, []() {
        File file = LittleFS.open("/index.html", "r");
        if (file) {
            server.streamFile(file, "text/html");
            file.close();
        } else {
            server.send(404, "text/plain", "File not found");
        }
    });
    
    server.on("/style.css", HTTP_GET, []() {
        File file = LittleFS.open("/style.css", "r");
        if (file) {
            server.streamFile(file, "text/css");
            file.close();
        } else {
            server.send(404, "text/plain", "File not found");
        }
    });
    
    server.on("/script.js", HTTP_GET, []() {
        File file = LittleFS.open("/script.js", "r");
        if (file) {
            server.streamFile(file, "application/javascript");
            file.close();
        } else {
            server.send(404, "text/plain", "File not found");
        }
    });
    
    // Scan for WiFi networks
    server.on("/scan", HTTP_GET, []() {
        Serial.println("Scanning WiFi networks...");
        
        int numNetworks = WiFi.scanNetworks();
        DynamicJsonDocument doc(4096);
        JsonArray networks = doc.to<JsonArray>();
        
        for (int i = 0; i < numNetworks; i++) {
            JsonObject network = networks.createNestedObject();
            network["ssid"] = WiFi.SSID(i);
            network["rssi"] = WiFi.RSSI(i);
            network["encryption"] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
        }
        
        String response;
        serializeJson(doc, response);
        server.send(200, "application/json", response);
        
        WiFi.scanDelete();
    });
    
    // Configure WiFi
    server.on("/configure", HTTP_POST, []() {
        if (server.hasArg("plain")) {
            String body = server.arg("plain");
            DynamicJsonDocument doc(512);
            DeserializationError error = deserializeJson(doc, body);
            
            if (error) {
                server.send(400, "application/json", "{\"success\":false,\"message\":\"Invalid JSON\"}");
                return;
            }
            
            String ssid = doc["ssid"].as<String>();
            String password = doc["password"].as<String>();
            
            if (ssid.length() == 0) {
                server.send(400, "application/json", "{\"success\":false,\"message\":\"SSID required\"}");
                return;
            }
            
            // Save credentials
            saveWiFiCredentials(ssid, password);
            
            server.send(200, "application/json", "{\"success\":true,\"message\":\"Credentials saved\"}");
            
            // Delay before restart to allow response to be sent
            delay(1000);
            ESP.restart();
            
        } else {
            server.send(400, "application/json", "{\"success\":false,\"message\":\"No data received\"}");
        }
    });
}