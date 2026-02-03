#include <Arduino.h>
#include <WiFi.h>
#include "sensesp_app.h"
#include "sensesp_app_builder.h"
#include "sensesp/sensors/digital_input.h"
#include "sensesp/signalk/signalk_output.h"
#include "sensesp/transforms/frequency.h"

using namespace sensesp;

// --- Configuration des GPIO ---
const uint8_t PIN_FLOW_SENSOR = 14;
const uint8_t PIN_RELAY = 13; // À adapter selon ton module ESP32/Relais

//gestion de la reconnexion au Wifi
#define INTERVAL_WIFI_CHECK 300000
long previousMillisWifiCheck = 0;

void setup() {
  WiFi.setSleep(false);
  
  // Construct the global SensESPApp() object
  SensESPAppBuilder builder;
  sensesp_app = (&builder)
                    // Set a custom hostname for the app.
                    ->set_hostname("CompteurEau")
                    ->set_wifi_access_point("CompteurEau", "12345678")
                    // Optionally, hard-code the WiFi and Signal K server
                    // settings. This is normally not needed.
                    //->set_wifi("My WiFi SSID", "my_wifi_password")
                    ->set_sk_server("192.168.5.5", 3000)
                    ->enable_ota("12345678")
                    ->get_app();

  // 1. Capteur de débit (Fréquence en Hz)
  auto* sensor_input = new DigitalInputCounter(PIN_FLOW_SENSOR, INPUT_PULLUP, RISING, 500);

  // 2. Conversion Fréquence -> Débit (Litre/min)
  // Formule typique YF-S201 : F (Hz) = 7.5 * Q (L/min) => Q = F / 7.5
  auto* flow_rate = new Frequency(1.0 / 7.5);

  // 3. Sortie vers Signal K
  flow_rate->connect_to(new SKOutputFloat("vessels.self.environment.water.flowRate"));

  // 4. Sortie Relais pour l'électrovanne
  //auto* relay_output = new DigitalOutput(PIN_RELAY);

  // --- LOGIQUE DE DÉTECTION DE FUITE ---
  // On surveille le débit. Si > 0.1 L/min pendant plus de 30 minutes, on coupe.
  // Note : C'est une logique simplifiée, SensESP permet des transformations complexes.
  
  flow_rate->connect_to(new LambdaConsumer<float>([](float current_flow) {
    static unsigned long leak_start_time = 0;
    const float LEAK_THRESHOLD = 0.1; // Seuil de détection
    const unsigned long MAX_FLOW_TIME = 1800000; // 30 minutes en ms

    if (current_flow > LEAK_THRESHOLD) {
      if (leak_start_time == 0) leak_start_time = millis();
      
      if (millis() - leak_start_time > MAX_FLOW_TIME) {
        // FUITE DÉTECTÉE
        // On pourrait envoyer un signal de fermeture ici
        // sensesp_app->get_system_status_controller()->set_state(SystemStatus::Error);
      }
    } else {
      leak_start_time = 0;
    }
  }));

  sensesp_app->start();
}

void loop() {
    event_loop()->tick(); 

    unsigned long currentMillis = millis();
    if ((WiFi.status() != WL_CONNECTED) && (currentMillis - previousMillisWifiCheck >=INTERVAL_WIFI_CHECK)) {
        Serial.print(millis());
        Serial.println("Reconnecting to WiFi...");
        WiFi.disconnect();
        WiFi.scanNetworks();
        WiFi.reconnect();
        previousMillisWifiCheck = currentMillis;
    }
}