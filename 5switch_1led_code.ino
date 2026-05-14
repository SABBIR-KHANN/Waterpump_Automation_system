#include <Arduino.h>
#include "RMaker.h"
#include "WiFi.h"
#include "WiFiProv.h"
#include <Preferences.h>
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include <Adafruit_NeoPixel.h>

#define DEFAULT_STATE false
#define RESET_BUTTON_GPIO 0
#define RESET_HOLD_TIME 5000

// ─── Relay GPIO pins ───────────────────────────────────────────────
static int gpio_relay1 = 18;
static int gpio_relay2 = 19;
static int gpio_relay3 = 21;
static int gpio_relay4 = 23;

// ─── Physical switch GPIO pins ─────────────────────────────────────
#define SW1_GPIO 32
#define SW2_GPIO 33
#define SW3_GPIO 27
#define SW4_GPIO 26

// ─── RGB LED + Switch 5 ────────────────────────────────────────────
#define RGB_LED_GPIO 14
#define SW5_GPIO     25
#define NUM_LEDS     1

Adafruit_NeoPixel strip(NUM_LEDS, RGB_LED_GPIO, NEO_GRB + NEO_KHZ800);

// ─── Relay states ──────────────────────────────────────────────────
bool state1 = false;
bool state2 = false;
bool state3 = false;
bool state4 = false;

// ─── Last switch states for change detection ───────────────────────
bool lastSW1State = false;
bool lastSW2State = false;
bool lastSW3State = false;
bool lastSW4State = false;
bool lastSW5State = false;

bool resetInProgress = false;

static Switch *relay1 = NULL;
static Switch *relay2 = NULL;
static Switch *relay3 = NULL;
static Switch *relay4 = NULL;
static Switch *relay5 = NULL;   // GPIO 25 button in RainMaker app

const char *service_name = "RoomRelays";
const char *pop = "12345678";

// ─── Apply relay state to GPIO ─────────────────────────────────────
void applyRelay(int gpio, bool state) {
    digitalWrite(gpio, state ? LOW : HIGH);  // Active-LOW relay module
}

// ─── Update RGB LED based on Switch 5 state ────────────────────────
// SW5 ON  (GPIO 25 → GND) = RED
// SW5 OFF (GPIO 25 high)  = GREEN
void applyRGB(bool state) {
    if (state) {
        strip.setPixelColor(0, strip.Color(255, 0, 0));   // RED
    } else {
        strip.setPixelColor(0, strip.Color(0, 255, 0));   // GREEN
    }
    strip.show();
}

// ─── Report to app only if WiFi connected ──────────────────────────
void reportToApp(Switch *relay, bool state) {
    if (WiFi.isConnected()) {
        relay->updateAndReportParam("Power", state);
    }
}

// ─── Provisioning events ───────────────────────────────────────────
void sysProvEvent(arduino_event_t *sys_event) {
    switch (sys_event->event_id) {
        case ARDUINO_EVENT_PROV_START:
            Serial.printf("\nProvisioning Started! Name: %s, PoP: %s\n", service_name, pop);
            WiFiProv.printQR(service_name, pop, "ble");
            break;
        case ARDUINO_EVENT_PROV_CRED_RECV:
            Serial.println("WiFi credentials received");
            break;
        case ARDUINO_EVENT_PROV_CRED_SUCCESS:
            Serial.println("Provisioning successful");
            break;
        case ARDUINO_EVENT_PROV_CRED_FAIL:
            Serial.println("Provisioning failed - check WiFi credentials");
            break;
        case ARDUINO_EVENT_PROV_END:
            Serial.println("Provisioning ended");
            break;
    }
}

// ─── RainMaker app command callback ────────────────────────────────
void write_callback(Device *device, Param *param, const param_val_t val, void *priv_data, write_ctx_t *ctx) {
    const char *param_name = param->getParamName();
    bool new_state = val.val.b;

    if (strcmp(param_name, "Power") == 0) {
        String dev_name = device->getDeviceName();

        if (dev_name == "Relay1") {
            state1 = new_state;
            applyRelay(gpio_relay1, state1);
        } else if (dev_name == "Relay2") {
            state2 = new_state;
            applyRelay(gpio_relay2, state2);
        } else if (dev_name == "Relay3") {
            state3 = new_state;
            applyRelay(gpio_relay3, state3);
        } else if (dev_name == "Relay4") {
            state4 = new_state;
            applyRelay(gpio_relay4, state4);
        } else if (dev_name == "Switch5") {
            // App toggled Switch5 — update RGB accordingly
            //applyRGB(new_state);
            //Serial.printf("[APP] Switch5 → %s\n", new_state ? "ON (RED)" : "OFF (GREEN)");
            reportToApp(relay5,lastSW5State);       
            return;
        }

        param->updateAndReport(val);
        Serial.printf("[APP] %s → %s\n", dev_name.c_str(), new_state ? "ON" : "OFF");
    }
}

// ─── Physical switch handler ────────────────────────────────────────
void handlePhysicalSwitches() {

    bool sw1 = (digitalRead(SW1_GPIO) == LOW);
    bool sw2 = (digitalRead(SW2_GPIO) == LOW);
    bool sw3 = (digitalRead(SW3_GPIO) == LOW);
    bool sw4 = (digitalRead(SW4_GPIO) == LOW);
    bool sw5 = (digitalRead(SW5_GPIO) == LOW);   // GPIO 25

    if (sw1 != lastSW1State) {
        state1 = sw1;
        applyRelay(gpio_relay1, state1);
        reportToApp(relay1, state1);
        Serial.printf("[SW1] Relay1 → %s\n", state1 ? "ON" : "OFF");
        lastSW1State = sw1;
    }

    if (sw2 != lastSW2State) {
        state2 = sw2;
        applyRelay(gpio_relay2, state2);
        reportToApp(relay2, state2);
        Serial.printf("[SW2] Relay2 → %s\n", state2 ? "ON" : "OFF");
        lastSW2State = sw2;
    }

    if (sw3 != lastSW3State) {
        state3 = sw3;
        applyRelay(gpio_relay3, state3);
        reportToApp(relay3, state3);
        Serial.printf("[SW3] Relay3 → %s\n", state3 ? "ON" : "OFF");
        lastSW3State = sw3;
    }

    if (sw4 != lastSW4State) {
        state4 = sw4;
        applyRelay(gpio_relay4, state4);
        reportToApp(relay4, state4);
        Serial.printf("[SW4] Relay4 → %s\n", state4 ? "ON" : "OFF");
        lastSW4State = sw4;
    }

    // Switch 5 — GPIO 25 → controls RGB LED + reports to app
    if (sw5 != lastSW5State) {
        applyRGB(sw5);
        reportToApp(relay5, sw5);
        Serial.printf("[SW5] Switch5 → %s\n", sw5 ? "ON (RED)" : "OFF (GREEN)");
        lastSW5State = sw5;
    }
}

// ─── Factory reset ──────────────────────────────────────────────────
void resetToProvisioningMode() {
    if (resetInProgress) return;
    resetInProgress = true;

    Serial.println("\n===== RESETTING TO PROVISIONING MODE =====");

    if (WiFi.isConnected()) {
        Serial.println("Stopping RainMaker...");
        RMaker.stop();
        delay(1000);
    }

    Serial.println("Shutting down WiFi...");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(1000);

    Serial.println("Erasing all NVS flash data...");
    nvs_flash_erase();
    nvs_flash_init();
    delay(500);

    esp_wifi_restore();
    delay(300);

    Serial.println("Blinking relays — reset confirmed...");
    // for (int i = 0; i < 5; i++) {
    //     digitalWrite(gpio_relay1, LOW);
    //     digitalWrite(gpio_relay2, LOW);
    //     digitalWrite(gpio_relay3, LOW);
    //     digitalWrite(gpio_relay4, LOW);
    //     delay(200);
    //     digitalWrite(gpio_relay1, HIGH);
    //     digitalWrite(gpio_relay2, HIGH);
    //     digitalWrite(gpio_relay3, HIGH);
    //     digitalWrite(gpio_relay4, HIGH);
    //     delay(200);
    // }

    Serial.println("\n✅ Full reset done!");
    Serial.println("📱 Open ESP RainMaker app → Add Device → scan QR code");
    Serial.println("⏱️  Rebooting in 2 seconds...\n");
    delay(2000);

    esp_restart();
}

// ───────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n===== DEVICE STARTING =====");

    pinMode(RESET_BUTTON_GPIO, INPUT_PULLUP);

    pinMode(SW1_GPIO, INPUT_PULLUP);
    pinMode(SW2_GPIO, INPUT_PULLUP);
    pinMode(SW3_GPIO, INPUT_PULLUP);
    pinMode(SW4_GPIO, INPUT_PULLUP);
    pinMode(SW5_GPIO, INPUT_PULLUP);   // GPIO 25

    pinMode(gpio_relay1, OUTPUT);
    pinMode(gpio_relay2, OUTPUT);
    pinMode(gpio_relay3, OUTPUT);
    pinMode(gpio_relay4, OUTPUT);

    // Force ALL relays OFF on every boot
    digitalWrite(gpio_relay1, HIGH);
    digitalWrite(gpio_relay2, HIGH);
    digitalWrite(gpio_relay3, HIGH);
    digitalWrite(gpio_relay4, HIGH);
    Serial.println("All relays OFF.");

    // Sync last switch states to current physical state on boot
    // This prevents relays firing if switches are already held ON at power-up
    lastSW1State = (digitalRead(SW1_GPIO) == LOW);
    lastSW2State = (digitalRead(SW2_GPIO) == LOW);
    lastSW3State = (digitalRead(SW3_GPIO) == LOW);
    lastSW4State = (digitalRead(SW4_GPIO) == LOW);

    // ─── NeoPixel init ────────────────────────────────────────────
    strip.begin();
    strip.setBrightness(80);
    applyRGB(false);   // Start GREEN (OFF)

    Node my_node = RMaker.initNode("My Room Relays");

    relay1 = new Switch("Relay1", &gpio_relay1);
    relay2 = new Switch("Relay2", &gpio_relay2);
    relay3 = new Switch("Relay3", &gpio_relay3);
    relay4 = new Switch("Relay4", &gpio_relay4);
    relay5 = new Switch("Switch5", NULL);   // GPIO 25 — no relay, just app button + RGB

    relay1->addCb(write_callback);
    relay2->addCb(write_callback);
    relay3->addCb(write_callback);
    relay4->addCb(write_callback);
    relay5->addCb(write_callback);

    my_node.addDevice(*relay1);
    my_node.addDevice(*relay2);
    my_node.addDevice(*relay3);
    my_node.addDevice(*relay4);
    my_node.addDevice(*relay5);

    RMaker.enableTZService();
    RMaker.enableSchedule();
    RMaker.enableScenes();

    WiFi.onEvent(sysProvEvent);
    RMaker.start();

    relay1->updateAndReportParam("Power", false);
    relay2->updateAndReportParam("Power", false);
    relay3->updateAndReportParam("Power", false);
    relay4->updateAndReportParam("Power", false);
    relay5->updateAndReportParam("Power", false);

    if (!WiFi.isConnected()) {
        Serial.println("No WiFi — starting BLE provisioning...");
        WiFiProv.beginProvision(NETWORK_PROV_SCHEME_BLE,
                                NETWORK_PROV_SCHEME_HANDLER_FREE_BTDM,
                                NETWORK_PROV_SECURITY_1,
                                pop,
                                service_name);
    } else {
        Serial.print("WiFi connected. IP: ");
        Serial.println(WiFi.localIP());
    }
}

// ───────────────────────────────────────────────────────────────────
void loop() {
    handlePhysicalSwitches();

    // Reset button — hold 5 seconds
    static unsigned long buttonPressTime = 0;
    static bool buttonPressed = false;
    static bool resetTriggered = false;

    if (digitalRead(RESET_BUTTON_GPIO) == LOW) {
        if (!buttonPressed) {
            buttonPressed = true;
            buttonPressTime = millis();
            resetTriggered = false;
            Serial.println("Reset button pressed — hold 5s to factory reset...");
        }

        if (!resetTriggered) {
            unsigned long held = (millis() - buttonPressTime) / 1000;
            static unsigned long lastPrint = 0;
            if (millis() - lastPrint > 1000) {
                if (held > 0) Serial.printf("Holding... %d/5s\n", held);
                lastPrint = millis();
            }
        }

        if (!resetTriggered && (millis() - buttonPressTime) > RESET_HOLD_TIME) {
            Serial.println("5s reached — factory reset starting!");
            resetToProvisioningMode();
            resetTriggered = true;
        }
    } else {
        if (buttonPressed) {
            if (!resetTriggered) Serial.println("Released early — no reset.");
            buttonPressed = false;
        }
    }

    delay(50);
}