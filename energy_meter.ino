#include <WiFi.h>
#include <Firebase_ESP_Client.h>
// Your Firebase credentials
#define WIFI_SSID      "AREA 51"
#define WIFI_PASSWORD  "waitforpassword@17"
#define API_KEY        "AIzaSyDJ2ldG82A5e4udyLdXmk6WFWmf0o24aX0"        // Firebase Web API key
#define DATABASE_URL   "https://energy-meter-48add-default-rtdb.firebaseio.com/"        // Realtime Database URL

// Firebase objects
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

bool signupOK = false;
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <driver/adc.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

// -------------------- PIN DEFINITIONS --------------------
#define VOLTAGE_PIN 34    
#define CURRENT_PIN 35    

// -------------------- CALIBRATION ------------------------
float voltageCalibration = 232.0;  
float noiseThreshold = 15.0;       

// ACS712 sensitivity:
// 0.185 → 5A model
// 0.100 → 20A model
// 0.066 → 30A model
float SENSOR_SENS = 0.185;         

// -------------------- ENERGY VARIABLES --------------------
double energy_Wh = 0;     // watt-hour accumulator
unsigned long lastMillis = 0;

// ----------------------------------------------------------

void setup() {
  Serial.begin(115200);

  // ---- Wifi Setup ----
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(400);
  }
  Serial.println();
  Serial.println("Connected!");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  // ---- Firebase Setup ----
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase sign-up OK");
    signupOK = true;
  } else {
    Serial.printf("Firebase sign-up failed: %s\n",
                  config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  analogSetAttenuation(ADC_11db);
  analogReadResolution(12);

  Wire.begin(21, 22);
  lcd.begin();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Energy Meter");
  delay(1000);

  lastMillis = millis();
}

// -------------------- RMS VOLTAGE --------------------
float readACVoltage() {
  const int samples = 2000;
  float sumSq = 0, offset = 0;

  for (int i = 0; i < samples; i++) offset += analogRead(VOLTAGE_PIN);
  offset /= samples;

  for (int i = 0; i < samples; i++) {
    float centered = analogRead(VOLTAGE_PIN) - offset;
    sumSq += centered * centered;
  }

  float rmsRaw = sqrt(sumSq / samples);
  float sensorRMS = (rmsRaw / 4095.0) * 3.3;
  float mainsVoltage = sensorRMS * voltageCalibration;

  if (mainsVoltage < noiseThreshold) mainsVoltage = 0;

  return mainsVoltage;
}

// -------------------- RMS CURRENT --------------------
float readACCurrent() {
  const int samples = 2000;
  float sumSq = 0, offset = 0;

  for (int i = 0; i < samples; i++) offset += analogRead(CURRENT_PIN);
  offset /= samples;

  for (int i = 0; i < samples; i++) {
    float centered = analogRead(CURRENT_PIN) - offset;
    sumSq += centered * centered;
  }

  float rmsRaw = sqrt(sumSq / samples);
  float sensorVoltage = (rmsRaw / 4095.0) * 3.3;

  float current = sensorVoltage / SENSOR_SENS;

  // -------- FIX CONSTANT OFFSET --------
  current -= 0.05;   // subtract your measured offset
  if (current < 0) current = 0;

  return current;
}


// ----------------------------- LOOP -----------------------------
void loop() {
  float Vrms = readACVoltage();
  float Irms = readACCurrent();
  float Power = Vrms * Irms;    // Watts

  // time delta for energy integration
  unsigned long now = millis();
  float dt_hours = (now - lastMillis) / 3600000.0;
  lastMillis = now;

  // integrate Wh
  energy_Wh += Power * dt_hours;

  // ---- Serial Debug ----
  Serial.print("V: "); Serial.print(Vrms, 1);
  Serial.print("  I: "); Serial.print(Irms, 3);
  Serial.print("  P: "); Serial.print(Power, 1);
  Serial.print(" W  |  E: ");
  Serial.print(energy_Wh, 1);
  Serial.println(" Wh");

  // -------- LCD DISPLAY --------
  lcd.clear();

  lcd.setCursor(0,0);
  lcd.print("V:");
  lcd.print(Vrms, 0);
  lcd.print(" I:");
  lcd.print(Irms, 2);

  lcd.setCursor(0,1);
  lcd.print("P:");
  lcd.print(Power, 0);
  lcd.print("W E:");
  lcd.print(energy_Wh, 2);
  lcd.print("Wh");

  delay(600);
  
  // ---- Upload to Firebase ----
  if (Firebase.ready() && signupOK) {

    // Upload voltage
    if (Firebase.RTDB.setInt(&fbdo,
        "/energy_meter/voltage",
        Vrms)) {
      Serial.println("Voltage updated");
    } else {
      Serial.println(fbdo.errorReason());
    }

    // Upload current
    if (Firebase.RTDB.setFloat(&fbdo,
        "/energy_meter/current",
        Irms)) {
      Serial.println("Current Updated");
    } else {
      Serial.println(fbdo.errorReason());
    }

    // Upload power
    if (Firebase.RTDB.setInt(&fbdo,
        "/energy_meter/power",
        Power)) {
      Serial.println("power updated");
    } else {
      Serial.println(fbdo.errorReason());
    }

    // Upload energy
    if (Firebase.RTDB.setInt(&fbdo,
        "/energy_meter/energy",
        energy_Wh)) {
      Serial.println("energy updated");
    } else {
      Serial.println(fbdo.errorReason());
    }

  }
}
