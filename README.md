# 🚀 Smart Health Monitor (Valentine Edition)

## 📝 Overview
✨ **AI Generated** ✨

The **Smart Health Monitor (Valentine Edition)** is a visually stunning, comprehensive IoT health tracking system built on the ESP8266. Going beyond basic sensor readings, it features a beautifully styled, animated web dashboard that tracks real-time vital signs.

Utilizing a high-precision MAX30102 sensor for Heart Rate (BPM) and Blood Oxygen Saturation (SpO2), alongside a DHT11 for ambient/body temperature and humidity, the system provides a holistic view of the user's condition. The standout feature is its responsive local web server, which not only displays metrics in sleek, glowing UI cards but also renders a live, dynamic ECG waveform based on the user's pulse. 

Safety is built-in: if the system detects abnormal readings (such as low SpO2, high fever, or irregular heart rates), it immediately triggers a local buzzer alarm and displays warning banners on the web dashboard. A local 16x2 I2C LCD ensures that critical data is also available directly on the device.

## 🛠️ Tech Stack
- **Type:** Health Tech / IoT Dashboard
- **Microcontroller:** ESP8266 (NodeMCU)
- **Hardware:** MAX30102 Pulse Oximeter, DHT11 Sensor, 16x2 I2C LCD, Active Buzzer
- **Libraries:** `ESP8266WiFi`, `ESP8266WebServer`, `MAX30105` (SparkFun/Adafruit), `DHT`, `LiquidCrystal_I2C`
- **Web UI:** Embedded HTML/CSS with JavaScript (Canvas-based ECG simulation, Fetch API polling, dynamic CSS animations).

## ⚙️ Setup & Usage
- **Hardware Wiring:**
  - **MAX30102 (I2C):** SDA \u2192 D2, SCL \u2192 D1. *(Note: Ensure the sensor is powered by 3.3V)*
  - **LCD (I2C):** SDA \u2192 D2, SCL \u2192 D1 (Shares I2C bus with MAX30102)
  - **DHT11:** DATA \u2192 D4
  - **Buzzer:** \u2192 D5
- **Configuration:** Open the `.ino` sketch and update the WiFi credentials:
  ```cpp
  const char* WIFI_SSID     = "YOUR_WIFI_SSID";
  const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
  ```
  You can also adjust the alert thresholds (`TEMP_HIGH`, `HR_HIGH`, `SPO2_LOW`, etc.) at the top of the file.
- **Deployment:** Compile and upload to the ESP8266. Ensure all required libraries are installed via the Arduino IDE Library Manager.
- **Operation:**
  1. Power the device. The LCD will display the connection status and emit a startup tone.
  2. Once connected to WiFi, the LCD will display the assigned IP address.
  3. Enter this IP address in any web browser on the same network to open the Valentine Health Dashboard.
  4. Place your finger firmly but gently on the MAX30102 sensor. The LCD and Web UI will begin displaying your Heart Rate, SpO2, and update the ECG animation.

---
<div align="center">
  <h3>Developed by <b>Pixio Innovation</b></h3>
  <p><i>Coded By Navii</i></p>
</div>
