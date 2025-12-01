#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <AccelStepper.h>
#include <queue>

// === LCD I2C ===
LiquidCrystal_I2C lcd(0x27, 20, 4);

// === PIN ASSIGNMENT ===
#define POT_PIN     4
#define RELAY_PIN   5
#define ENC_CLK     19
#define ENC_DT      20
#define ENC_SW      21
#define STEP_PIN    48
#define DIR_PIN     47
#define EMERGENCY_BTN 2
#define LED_PIN     1  // LED indicator

// === STEPPER ===
AccelStepper stepper(AccelStepper::DRIVER, STEP_PIN, DIR_PIN);

// === SHARED VARIABLES dengan Mutex ===
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
volatile float totalVolume = 0;
volatile int pumpSpeed = 0;

// === QUEUE untuk komunikasi antar core ===
std::queue<float> flowQueue;
SemaphoreHandle_t queueMutex;

// === SEMAPHORE ===
SemaphoreHandle_t displaySemaphore;
SemaphoreHandle_t emergencySemaphore;

// === VARIABLES ===
volatile int encoderPos = 0;
int lastClk = 0;
float targetLiter = 0;
float debit = 1.0;
float currentFlowRate = 0.0;
unsigned long startTime = 0;
bool running = false;
bool emergencyStop = false;
bool targetReached = false;

// ====== INTERRUPT ROTARY ENCODER ======
void IRAM_ATTR readEncoder() {
  int clkState = digitalRead(ENC_CLK);
  int dtState  = digitalRead(ENC_DT);

  if (clkState != lastClk) {
    if (dtState != clkState) encoderPos++;
    else encoderPos--;
    encoderPos = constrain(encoderPos, 0, 800);
  }
  lastClk = clkState;
}

// === INTERRUPT EMERGENCY BUTTON ===
void IRAM_ATTR emergencyButton() {
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(emergencySemaphore, &xHigherPriorityTaskWoken);
  if (xHigherPriorityTaskWoken) {
    portYIELD_FROM_ISR();
  }
}

// === TASK CORE 0: Sensor & Control ===
void sensorControlTask(void * parameter) {
  unsigned long lastVolumeUpdate = 0;
  
  while (1) {
    // Cek emergency stop
    if (xSemaphoreTake(emergencySemaphore, 0)) {
      emergencyStop = true;
      digitalWrite(RELAY_PIN, LOW);
      digitalWrite(LED_PIN, LOW); // Matikan LED
      running = false;
      targetReached = false;
      encoderPos = 0;
      stepper.moveTo(0);
      currentFlowRate = 0.0;
      
      // Reset volume
      portENTER_CRITICAL(&mux);
      totalVolume = 0;
      portEXIT_CRITICAL(&mux);
      
      // Kirim flow rate 0 ke queue
      if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
        flowQueue.push(0.0);
        xSemaphoreGive(queueMutex);
      }
    }

    // Baca potensiometer → Target Liter
    int potValue = analogRead(POT_PIN);
    targetLiter = map(potValue, 0, 4029, 0, 100);

    // Hitung Debit berdasar posisi valve (1.0 → 0.2 L/s)
    debit = map(encoderPos, 0, 800, 1000, 200) / 1000.0;

    // Flow rate aktual = debit
    currentFlowRate = debit;

    // Stepper mengikuti posisi valve
    stepper.moveTo(encoderPos);
    stepper.run();

    // Tekan encoder untuk mulai (kecuali emergency)
    if (!digitalRead(ENC_SW) && !running && !emergencyStop && !targetReached) {
      running = true;
      targetReached = false;
      startTime = millis();
      digitalWrite(RELAY_PIN, HIGH);
      digitalWrite(LED_PIN, HIGH); // Nyalakan LED
      
      // Reset volume
      portENTER_CRITICAL(&mux);
      totalVolume = 0;
      portEXIT_CRITICAL(&mux);
      
      // Kirim flow rate awal ke queue
      if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
        flowQueue.push(currentFlowRate);
        xSemaphoreGive(queueMutex);
      }
      
      delay(300); // Debouncing
    }

    // Update volume jika running
    if (running && !emergencyStop) {
      unsigned long currentTime = millis();
      if (currentTime - lastVolumeUpdate >= 1000) { // Update setiap 1 DETIK
        // Hitung volume increment: flowRate (L/s) × 1 detik
        float volumeIncrement = currentFlowRate; // currentFlowRate sudah dalam L/s
        
        portENTER_CRITICAL(&mux);
        totalVolume += volumeIncrement;
        float currentVolume = totalVolume;
        portEXIT_CRITICAL(&mux);

        // Kirim data flow rate ke queue
        if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
          flowQueue.push(currentFlowRate);
          xSemaphoreGive(queueMutex);
        }

        // Cek jika target tercapai
        if (currentVolume >= targetLiter && !targetReached) {
          digitalWrite(RELAY_PIN, LOW);
          digitalWrite(LED_PIN, LOW); // Matikan LED
          running = false;
          targetReached = true;
          encoderPos = 1000;
          stepper.moveTo(1000);
          currentFlowRate = 0.0;
          
          // Kirim flow rate 0 ke queue
          if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
            flowQueue.push(0.0);
            xSemaphoreGive(queueMutex);
          }
        }
        
        lastVolumeUpdate = currentTime;
      }
    }

    // Reset emergency stop jika encoder ditekan
    if (!digitalRead(ENC_SW) && emergencyStop) {
      emergencyStop = false;
      targetReached = false;
      currentFlowRate = 0.0;
      digitalWrite(LED_PIN, LOW);
      delay(300);
    }

    // Reset setelah target tercapai
    if (!digitalRead(ENC_SW) && targetReached) {
      targetReached = false;
      currentFlowRate = 0.0;
      digitalWrite(LED_PIN, LOW);
      // Reset volume
      portENTER_CRITICAL(&mux);
      totalVolume = 0;
      portEXIT_CRITICAL(&mux);
      
      // Kirim flow rate 0 ke queue
      if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
        flowQueue.push(0.0);
        xSemaphoreGive(queueMutex);
      }
      delay(300);
    }

    delay(10);
  }
}

// === TASK CORE 1: Display & Input ===
void displayInputTask(void * parameter) {
  float currentFlow = 0;
  while (1) {
    
    // Tunggu semaphore untuk update display
    if (xSemaphoreTake(displaySemaphore, portMAX_DELAY)) {
      lcd.clear();
      
      if (emergencyStop) {
        // Tampilan Emergency Stop
        lcd.setCursor(0, 0);
        lcd.print("   EMERGENCY STOP  ");
        lcd.setCursor(0, 1);
        lcd.print("  Press SW to reset");
        lcd.setCursor(0, 3);
        lcd.print("Vol:0.0L Flow:0.0L/s");
        
      } else if (targetReached) {
        // Tampilan Target Tercapai
        lcd.setCursor(0, 0);
        lcd.print("*** TARGET ***");
        lcd.setCursor(0, 1);
        lcd.print("   TERCAPAI!   ");
        lcd.setCursor(0, 2);
        lcd.print("Press SW to reset");
        lcd.setCursor(0, 3);
        
        float currentVolume;
        portENTER_CRITICAL(&mux);
        currentVolume = totalVolume;
        portEXIT_CRITICAL(&mux);
        
        lcd.print("Vol:");
        lcd.print(currentVolume, 1);
        lcd.print("L Flow:0.0L/s");
        
      } else if (!running) {
        // Tampilan SEBELUM START
        lcd.setCursor(0, 0);
        lcd.print("Target:");
        lcd.print(targetLiter, 0);
        lcd.print("L    ");
        
        lcd.setCursor(0, 1);
        lcd.print("Valve:");
        lcd.print(encoderPos);
        lcd.print(" D:");
        lcd.print(debit, 2);
        lcd.print("L/s");
        
        lcd.setCursor(0, 3);
        lcd.print("   SW START...    ");
        
      } else {
        // Tampilan SAAT RUNNING
        lcd.setCursor(0, 0);
        lcd.print("Target:");
        lcd.print(targetLiter, 0);
        lcd.print("L    ");
        
        // Baris 2: Flow Rate
        lcd.setCursor(0, 1);
        lcd.print("Flow:");
        
        
        if (xSemaphoreTake(queueMutex, portMAX_DELAY)) {
          if (!flowQueue.empty()) {
            currentFlow = flowQueue.front();
            flowQueue.pop();
          }
          xSemaphoreGive(queueMutex);
        }
        
        lcd.print(currentFlow, 2);
        lcd.print("L/s     ");

        // Baris 3: Volume
        lcd.setCursor(0, 2);
        lcd.print("Vol:");
        
        float currentVolume;
        portENTER_CRITICAL(&mux);
        currentVolume = totalVolume;
        portEXIT_CRITICAL(&mux);
        
        lcd.print(currentVolume, 1);
        lcd.print("L     ");
        
        // Baris 4: Status Running + LED indicator
        lcd.setCursor(0, 3);
        lcd.print("*** RUNNING ***");
      }

      xSemaphoreGive(displaySemaphore);
    }
    
    delay(200); // Update display setiap 200ms
  }
}

// ================= SETUP ==================
void setup() {
  Serial.begin(115200);

  lcd.init();
  lcd.backlight();

  pinMode(POT_PIN, INPUT);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT); // Set LED pin as output
  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(EMERGENCY_BTN, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(ENC_CLK), readEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(EMERGENCY_BTN), emergencyButton, FALLING);

  stepper.setMaxSpeed(800);
  stepper.setAcceleration(1000);
  digitalWrite(RELAY_PIN, LOW);
  digitalWrite(LED_PIN, LOW); // Pastikan LED mati saat start

  // Buat semaphore dan mutex
  queueMutex = xSemaphoreCreateMutex();
  displaySemaphore = xSemaphoreCreateBinary();
  emergencySemaphore = xSemaphoreCreateBinary();
  xSemaphoreGive(displaySemaphore); // Beri semaphore awal

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(" WATER FLOW CTRL ");
  lcd.setCursor(0, 1);
  lcd.print("  DUAL-CORE RTOS  ");
  delay(2000);
  lcd.clear();

  // Jalankan tasks di core berbeda
  xTaskCreatePinnedToCore(
    sensorControlTask,   // Function
    "SensorControl",     // Name
    4096,               // Stack size
    NULL,               // Parameter
    1,                  // Priority
    NULL,               // Handle
    0                   // Core 0
  );

  xTaskCreatePinnedToCore(
    displayInputTask,    // Function
    "DisplayInput",      // Name
    4096,               // Stack size
    NULL,               // Parameter
    1,                  // Priority
    NULL,               // Handle
    1                   // Core 1
  );
}

// =============== MAIN LOOP =================
void loop() {
  // Kosongkan main loop, semua dipindah ke tasks
  delay(1000);
}