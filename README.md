# **Water Flow Controller – ESP32-S3 (RTOS + Stepper + LCD)**

Project ini adalah sistem **pengontrol aliran air otomatis** berbasis **ESP32-S3**, menggunakan **FreeRTOS dual-core**, **stepper motor**, **relay**, sensor input (potensiometer & rotary encoder), serta LCD I2C 20x4.
Proyek dikembangkan menggunakan **VSCode + PlatformIO**, dan menyediakan simulasi hardware melalui **Wokwi**.

Wokwi Project: https://wokwi.com/projects/449098085916620801

---

### **Fitur Utama**

* Penghitungan volume air real-time (L/s)
* Pengaturan target liter via potensiometer
* Pengaturan debit aliran via rotary encoder (menggerakkan stepper sebagai valve)
* Tombol rotary encoder untuk START dan reset
* Emergency stop dengan interrupt
* Tampilan lengkap pada LCD 20x4 (status, flow rate, volume)
* Multitasking menggunakan FreeRTOS (Sensor Control Task & Display Task)

---

### **Komponen:**

* ESP32-S3 DevKitC-1
* LCD 20x4 I2C (0x27)
* Rotary Encoder KY-040
* Stepper Motor + Driver A4988
* Potensiometer
* Relay Module
* LED indikator
* Emergency Button

---
## **Pin Mapping (ESP32-S3)**

| Fungsi           | Pin     |
| ---------------- | ------- |
| Potensiometer    | GPIO 4  |
| Relay            | GPIO 5  |
| Rotary CLK       | GPIO 19 |
| Rotary DT        | GPIO 20 |
| Rotary SW        | GPIO 21 |
| Emergency Button | GPIO 2  |
| LED Indikator    | GPIO 1  |
| Stepper STEP     | GPIO 48 |
| Stepper DIR      | GPIO 47 |
| I2C SDA (LCD)    | GPIO 8  |
| I2C SCL (LCD)    | GPIO 9  |

---

## **Wiring Diagram**

<img width="1201" height="584" alt="Screenshot 2025-12-01 150721" src="https://github.com/user-attachments/assets/2ae23c78-0e2c-45d5-b2a9-8d786e0aed04" />

#### Wiring Wokwi juga dapat dilihat pada file: **`diagram.json`**.

---

## **Arsitektur Program**

Program menggunakan **FreeRTOS** dengan dua task:

### **1. Sensor & Control Task (Core 0)**

* Membaca potensiometer → menetapkan target liter
* Menghitung debit berdasarkan rotary encoder
* Mengatur stepper motor (posisi valve)
* Mengatur relay (pompa)
* Menghitung volume air per detik
* Menangani emergency stop (interrupt)
* Mengirim data flow rate ke queue

### **2. Display & Input Task (Core 1)**

* Menampilkan status sistem ke LCD
* Menampilkan target, flow rate, volume, dan status running
* Tampilan untuk beberapa kondisi:

  * standby
  * running
  * target selesai
  * emergency stop

---

## **Menjalankan Project**


### **1. Clone Repository**
   ```bash
   git clone https://github.com/Ryhan535/RTOS-mini-project-Waterflow.git
```

   ```bash
   cd RTOS-mini-project-Waterflow  

```

### **2. Build program**

### **3. Simulasi di Wokwi**

* Buka file `diagram.json` pada editor Wokwi
* Upload file `main.cpp`
* Jalankan simulasi

---

## **Cara Menggunakan Sistem**

1. Putar **potensiometer** → atur target liter
2. Putar **rotary encoder** → atur debit (valve/posisi stepper)
3. Tekan tombol encoder → mulai pengisian
4. Sistem menghitung volume otomatis
5. Jika volume mencapai target → pompa mati otomatis
6. Tekan lagi tombol encoder → reset
7. Tekan tombol **Emergency** → pompa berhenti & sistem terkunci
8. Tekan tombol encoder → reset emergency

---

## **Video Demo**

https://github.com/user-attachments/assets/a0052421-9b12-460b-8f70-995290d451d0



