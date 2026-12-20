#include <Arduino.h>
#include <WiFi.h>
#include <tuple>

#define CONNECTBUTTON 34
#define BACKWARDDBUTTON 35
#define FORWARDBUTTON 26
#define LEFTBUTTON 25
#define RIGHTBUTTON 32
#define SAFETYBUTTON 33

#define SW 13
#define DT 14
#define CLK 27

#define LED 12

#define CONNECTBUTTON_DEBOUNCE_MS 50
#define SAFETYBUTTON_DEBOUNCE_MS 50
#define COMMAND_INTERVAL_MS 50
#define ENCODER_DEBOUNCE_US 2000
#define SERVER_CONNECT_TIMEOUT_MS 3000

const char* ssid = "Blobland";
const char* password = "theresapassword?";

volatile bool wifiConnected = false;
volatile bool serverConnected = false;
volatile bool connectButtonPressed = false;

WiFiClient client;

volatile int encoderSteps = 0;
volatile unsigned long lastEncoderEdge = 0;

int lastClickState = HIGH;
unsigned long clickDebounceAt = 0;
int connectButtonState = HIGH;
int lastConnectButtonReading = HIGH;
unsigned long connectButtonDebounceAt = 0;
int safetyButtonState = HIGH;
int lastSafetyButtonReading = HIGH;
unsigned long safetyButtonDebounceAt = 0;

unsigned long lastCommandSentAt = 0;
const char* lastCommand = "";
bool notConnectedReported = false;

std::tuple<wl_status_t, bool> connectWifi() {
    client.stop();

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);

    unsigned long timeStarted = millis();

    while (WiFi.status() != WL_CONNECTED) {
        delay(100);
        unsigned long timePassed = millis() - timeStarted;

        if (timePassed > 10000) {
            Serial.println("Failed to connect to Blobland");
            WiFi.disconnect();
            return std::make_tuple(WL_CONNECT_FAILED, false);
        }

    }

    wifiConnected = true;
    Serial.println("Connected to Blobland");

    bool connected = client.connect("192.168.4.1", 80, SERVER_CONNECT_TIMEOUT_MS);

    if (connected) {
        client.setNoDelay(true);
    }

    return std::make_tuple(WL_CONNECTED, connected);
}

void ledConnectBlink() {
    digitalWrite(LED, HIGH);
    delay(1500);
    digitalWrite(LED, LOW);
}

void ledConnectFailedBlink() {
    for (int i = 0; i < 2; i++) {
        digitalWrite(LED, HIGH);
        delay(500);
        digitalWrite(LED, LOW);
        delay(500);
    }
}

void ledDisconnectBlink() {
    for (int i = 0; i < 3; i++) {
        digitalWrite(LED, HIGH);
        delay(250);
        digitalWrite(LED, LOW);
        delay(250);
    }
}

void ledServerConnectBlink() {
    for (int i = 0; i < 4; i++) {
        digitalWrite(LED, HIGH);
        delay(125);
        digitalWrite(LED, LOW);
        delay(125);
    }
}

void ledServerDisconnectBlink() {
    for (int i = 0; i < 3; i++) {
        digitalWrite(LED, HIGH);
        delay(1000);
        digitalWrite(LED, LOW);
        delay(1000);
    }
}

void ledServerConnectFailedBlink() {
    for (int i = 0; i < 2; i++) {
        digitalWrite(LED, HIGH);
        delay(250);
        digitalWrite(LED, LOW);
        delay(250);
    }
}

void ledSafetyBlink() {
    digitalWrite(LED, HIGH);
    delay(125);
    digitalWrite(LED, LOW);
}

void sendSignal(const char* signal) {
    if (client.connected()) {
        client.println(signal);
    }
    Serial.println(signal);
}

void IRAM_ATTR onEncoderClock() {
    unsigned long now = micros();
    if (now - lastEncoderEdge < ENCODER_DEBOUNCE_US) {
        return;
    }
    lastEncoderEdge = now;

    if (digitalRead(DT) != LOW) {
        encoderSteps++;
    } else {
        encoderSteps--;
    }
}

void handleEncoder() {
    noInterrupts();
    int steps = encoderSteps;
    encoderSteps = 0;
    interrupts();

    while (steps > 0) {
        sendSignal("INCREASE");
        steps--;
    }
    while (steps < 0) {
        sendSignal("DECREASE");
        steps++;
    }

    int clickState = digitalRead(SW);
    if (clickState != lastClickState && millis() - clickDebounceAt > 50) {
        lastClickState = clickState;
        clickDebounceAt = millis();

        if (clickState == LOW) {
            sendSignal("CLICK");
        }
    }
}

void handleSafetyButton() {
    int reading = digitalRead(SAFETYBUTTON);
    if (reading != lastSafetyButtonReading) {
        lastSafetyButtonReading = reading;
        safetyButtonDebounceAt = millis();
    }

    if (millis() - safetyButtonDebounceAt >= SAFETYBUTTON_DEBOUNCE_MS
        && reading != safetyButtonState) {
        safetyButtonState = reading;

        if (safetyButtonState == LOW) {
            sendSignal("ENABLE_SAFETY");
            ledSafetyBlink();
        }
    }
}

const char* readCommand() {
    // Forward button
    if (digitalRead(FORWARDBUTTON) == LOW) {
        return "FORWARD";
    }
    // Backward button
    if (digitalRead(BACKWARDDBUTTON) == LOW) {
        return "BACKWARD";
    }
    // Left button
    if (digitalRead(LEFTBUTTON) == LOW) {
        return "LEFT";
    }
    // Right button
    if (digitalRead(RIGHTBUTTON) == LOW) {
        return "RIGHT";
    }
    return "STOP";
}

void setup() {
    Serial.begin(115200);

    pinMode(CONNECTBUTTON, INPUT);
    pinMode(BACKWARDDBUTTON, INPUT);

    pinMode(RIGHTBUTTON, INPUT_PULLUP);
    pinMode(FORWARDBUTTON, INPUT_PULLUP);
    pinMode(LEFTBUTTON, INPUT_PULLUP);
    pinMode(SAFETYBUTTON, INPUT_PULLUP);

    pinMode(LED, OUTPUT);

    pinMode(SW, INPUT_PULLUP);
    pinMode(DT, INPUT_PULLUP);
    pinMode(CLK, INPUT_PULLUP);

    connectButtonState = digitalRead(CONNECTBUTTON);
    lastConnectButtonReading = connectButtonState;

    safetyButtonState = digitalRead(SAFETYBUTTON);
    lastSafetyButtonReading = safetyButtonState;

    lastClickState = digitalRead(SW);

    attachInterrupt(digitalPinToInterrupt(CLK), onEncoderClock, FALLING);

    Serial.println("Setup complete");
}

void loop() {
    static unsigned long lastDebug = 0;
if (millis() - lastDebug > 500) {
    lastDebug = millis();
    Serial.printf("CONNECT(34)=%d BACK(35)=%d FWD(26)=%d LEFT(25)=%d RIGHT(32)=%d SAFETY(33)=%d SW(13)=%d DT(14)=%d CLK(27)=%d\n",
        digitalRead(CONNECTBUTTON), digitalRead(BACKWARDDBUTTON), digitalRead(FORWARDBUTTON),
        digitalRead(LEFTBUTTON), digitalRead(RIGHTBUTTON), digitalRead(SAFETYBUTTON),
        digitalRead(SW), digitalRead(DT), digitalRead(CLK));
}

    // Connection button
    int connectButtonReading = digitalRead(CONNECTBUTTON);
    if (connectButtonReading != lastConnectButtonReading) {
        lastConnectButtonReading = connectButtonReading;
        connectButtonDebounceAt = millis();
    }

    if (millis() - connectButtonDebounceAt >= CONNECTBUTTON_DEBOUNCE_MS
        && connectButtonReading != connectButtonState) {
        connectButtonState = connectButtonReading;
    }

    if (connectButtonState == LOW && !connectButtonPressed) {
        if (wifiConnected) {
            Serial.println("Disconnecting from WiFi");
            client.stop();
            WiFi.disconnect();
            wifiConnected = false;
            serverConnected = false;
            ledDisconnectBlink();
            connectButtonPressed = true;
            return;
        }
        Serial.println("Connect button pressed when not connected");
        connectButtonPressed = true;

        std::tuple<wl_status_t, bool> wifiResult = connectWifi();

        wl_status_t wifiStatus = std::get<0>(wifiResult);
        bool serverStatus = std::get<1>(wifiResult);

        if (wifiStatus == WL_CONNECT_FAILED) {
            ledConnectFailedBlink();
        }
        else if (wifiStatus == WL_CONNECTED) {
            ledConnectBlink();

            if (serverStatus) {
                serverConnected = true;
                ledServerConnectBlink();
            }
            else {
                serverConnected = false;
                ledServerConnectFailedBlink();
            }
        }
    } else if (connectButtonState == HIGH && connectButtonPressed) {
        Serial.println("Connect button released");
        connectButtonPressed = false;
    }

    if (!wifiConnected) {
        noInterrupts();
        encoderSteps = 0;
        interrupts();

        if (!notConnectedReported) {
            Serial.println("Not connected to WiFi");
            notConnectedReported = true;
        }
        lastCommand = "";
    } else {
        notConnectedReported = false;

        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("WiFi disconnected");
            client.stop();
            wifiConnected = false;
            serverConnected = false;
            ledDisconnectBlink();
        } else if (!client.connected()) {
            Serial.println("Server disconnected");
            client.stop();
            WiFi.disconnect();
            wifiConnected = false;
            serverConnected = false;
            ledServerDisconnectBlink();
        } else {
            const char* command = readCommand();

            if (millis() - lastCommandSentAt >= COMMAND_INTERVAL_MS) {
                lastCommandSentAt = millis();
                client.println(command);
            }

            if (strcmp(command, lastCommand) != 0) {
                Serial.print("Command: ");
                Serial.println(command);
                lastCommand = command;
            }

            handleEncoder();
            handleSafetyButton();
        }
    }
}
