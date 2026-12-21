#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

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

uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

volatile bool espNowConnected = false;
volatile bool connectButtonPressed = false;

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

bool connectEspNow() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    esp_err_t result = esp_now_init();
    if (result != ESP_OK) {
        Serial.printf("ESP-NOW init failed: 0x%x\n", result);
        return false;
    }

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, broadcastAddress, sizeof(broadcastAddress));
    peer.channel = 0;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;

    result = esp_now_add_peer(&peer);
    if (result != ESP_OK) {
        Serial.printf("ESP-NOW peer setup failed: 0x%x\n", result);
        esp_now_deinit();
        return false;
    }

    espNowConnected = true;
    Serial.println("ESP-NOW ready");
    return true;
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

void ledEspNowConnectBlink() {
    for (int i = 0; i < 4; i++) {
        digitalWrite(LED, HIGH);
        delay(125);
        digitalWrite(LED, LOW);
        delay(125);
    }
}

void ledSafetyBlink() {
    digitalWrite(LED, HIGH);
    delay(125);
    digitalWrite(LED, LOW);
}

void sendSignal(const char* signal) {
    if (espNowConnected) {
        esp_err_t result = esp_now_send(
            broadcastAddress,
            reinterpret_cast<const uint8_t*>(signal),
            strlen(signal) + 1);

        if (result != ESP_OK) {
            Serial.printf("ESP-NOW send failed: 0x%x\n", result);
        }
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
        if (espNowConnected) {
            Serial.println("Disconnecting ESP-NOW");
            esp_now_deinit();
            WiFi.disconnect();
            espNowConnected = false;
            ledDisconnectBlink();
            connectButtonPressed = true;
            return;
        }
        Serial.println("Connect button pressed when not connected");
        connectButtonPressed = true;

        if (!connectEspNow()) {
            ledConnectFailedBlink();
        }
        else {
            ledConnectBlink();
            ledEspNowConnectBlink();
        }
    } else if (connectButtonState == HIGH && connectButtonPressed) {
        Serial.println("Connect button released");
        connectButtonPressed = false;
    }

    if (!espNowConnected) {
        noInterrupts();
        encoderSteps = 0;
        interrupts();

        if (!notConnectedReported) {
            Serial.println("ESP-NOW not connected");
            notConnectedReported = true;
        }
        lastCommand = "";
    } else {
        notConnectedReported = false;

        const char* command = readCommand();

        if (millis() - lastCommandSentAt >= COMMAND_INTERVAL_MS) {
            lastCommandSentAt = millis();
            sendSignal(command);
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
