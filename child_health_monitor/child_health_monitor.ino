#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>
#include <MAX30105.h>
#include <TinyGPSPlus.h>
#include <MPU6050.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

MAX30105 particleSensor;
TinyGPSPlus gps;
MPU6050 mpu;

#define BUTTON_PIN 4
#define BUZZER_PIN 27

HardwareSerial gpsSerial(2);

// WiFi credentials
const char* ssid = "panic123";
const char* password = "12345678";
WiFiServer server(80);

// HR/SpO2
int heartRate = 0;
int spo2 = 0;
bool fingerDetected = false;

// MPU
int16_t ax, ay, az;
bool fallDetected = false;
float mpuTemperature = 0.0;

// Panic
bool panicActive = false;
unsigned long panicStart = 0;
const unsigned long PANIC_DURATION = 15000;
const unsigned long BUZZER_DURATION = 3000;

// Wheezing detection
// Wheezing: SpO2 stays high (>=98) for a long time can indicate irregular breathing pattern
// More clinically: low SpO2 (<95) for extended time indicates hypoxia / potential wheezing
unsigned long lowSpO2Start = 0;
bool lowSpO2Active = false;
bool wheezingAlert = false;
const unsigned long WHEEZING_DURATION = 30000; // 30 seconds of low SpO2
const int SPO2_WHEEZING_THRESHOLD = 95;        // Below 95% triggers wheezing alert

// Timer
unsigned long startTime;

// GPS
float latitude = 11.0267;
float longitude = 77.0070;

// --- MPU stable values and thresholds ---
const int16_t AX_STABLE = -2550;
const int16_t AY_STABLE = 1575;
const int16_t AZ_STABLE = 16050;

const int16_t AX_THRESHOLD = 12000;
const int16_t AY_THRESHOLD = 12000;
const int16_t AZ_THRESHOLD = 12000;

// ── Web UI HTML (stored in PROGMEM to save RAM) ───────────────────────────────
// Full responsive dashboard with purple animated theme
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8"/>
<meta name="viewport" content="width=device-width, initial-scale=1.0"/>
<title>ChildGuard Monitor</title>
<link href="https://fonts.googleapis.com/css2?family=Orbitron:wght@400;700;900&family=Rajdhani:wght@300;400;600&display=swap" rel="stylesheet"/>
<style>
  :root {
    --p1: #7c3aed;
    --p2: #a855f7;
    --p3: #d946ef;
    --p4: #c084fc;
    --bg: #0a0010;
    --bg2: #110020;
    --card: rgba(124,58,237,0.08);
    --border: rgba(168,85,247,0.25);
    --text: #f3e8ff;
    --muted: #a78bca;
    --green: #4ade80;
    --red: #f87171;
    --yellow: #fbbf24;
    --cyan: #22d3ee;
  }

  * { margin:0; padding:0; box-sizing:border-box; }

  body {
    font-family: 'Rajdhani', sans-serif;
    background: var(--bg);
    color: var(--text);
    min-height: 100vh;
    overflow-x: hidden;
  }

  /* Animated background grid */
  body::before {
    content: '';
    position: fixed;
    inset: 0;
    background-image:
      linear-gradient(rgba(124,58,237,0.05) 1px, transparent 1px),
      linear-gradient(90deg, rgba(124,58,237,0.05) 1px, transparent 1px);
    background-size: 40px 40px;
    animation: gridPan 20s linear infinite;
    pointer-events: none;
    z-index: 0;
  }

  @keyframes gridPan {
    0%   { background-position: 0 0; }
    100% { background-position: 40px 40px; }
  }

  /* Floating orbs */
  .orb {
    position: fixed;
    border-radius: 50%;
    filter: blur(80px);
    opacity: 0.15;
    pointer-events: none;
    z-index: 0;
    animation: orbFloat 8s ease-in-out infinite;
  }
  .orb1 { width:400px;height:400px;background:var(--p1);top:-100px;left:-100px;animation-delay:0s; }
  .orb2 { width:300px;height:300px;background:var(--p3);bottom:-80px;right:-80px;animation-delay:-3s; }
  .orb3 { width:200px;height:200px;background:var(--p2);top:50%;left:50%;margin:-100px;animation-delay:-6s; }

  @keyframes orbFloat {
    0%,100% { transform: translateY(0) scale(1); }
    50%      { transform: translateY(-30px) scale(1.05); }
  }

  /* Layout */
  .wrapper { position:relative;z-index:1;max-width:900px;margin:0 auto;padding:20px; }

  /* Header */
  header {
    text-align: center;
    padding: 30px 0 20px;
  }
  .logo-row {
    display: flex;
    align-items: center;
    justify-content: center;
    gap: 14px;
    margin-bottom: 6px;
  }
  .pulse-ring {
    width: 40px; height: 40px;
    position: relative;
    flex-shrink: 0;
  }
  .pulse-ring::before, .pulse-ring::after {
    content: '';
    position: absolute;
    inset: 0;
    border-radius: 50%;
    border: 2px solid var(--p2);
    animation: pulseRing 2s ease-out infinite;
  }
  .pulse-ring::after { animation-delay: -1s; }
  .pulse-ring-dot {
    position:absolute; inset:8px;
    background: var(--p2);
    border-radius: 50%;
    animation: pulseDot 2s ease-in-out infinite;
  }
  @keyframes pulseRing {
    0%   { transform:scale(0.5);opacity:1; }
    100% { transform:scale(1.5);opacity:0; }
  }
  @keyframes pulseDot {
    0%,100% { transform:scale(1); }
    50%     { transform:scale(1.2); }
  }

  h1 {
    font-family: 'Orbitron', monospace;
    font-size: clamp(1.4rem, 4vw, 2rem);
    font-weight: 900;
    background: linear-gradient(135deg, var(--p4), var(--p3), var(--p4));
    -webkit-background-clip: text;
    -webkit-text-fill-color: transparent;
    background-clip: text;
    letter-spacing: 3px;
    text-transform: uppercase;
  }
  .subtitle {
    font-size: 0.85rem;
    color: var(--muted);
    letter-spacing: 4px;
    text-transform: uppercase;
  }

  /* Live badge */
  .live-badge {
    display: inline-flex;
    align-items: center;
    gap: 6px;
    background: rgba(74,222,128,0.1);
    border: 1px solid rgba(74,222,128,0.3);
    border-radius: 20px;
    padding: 4px 12px;
    font-size: 0.72rem;
    color: var(--green);
    letter-spacing: 2px;
    text-transform: uppercase;
    margin-top: 8px;
    font-family: 'Orbitron', monospace;
  }
  .live-dot {
    width: 6px; height: 6px;
    background: var(--green);
    border-radius: 50%;
    animation: blink 1s infinite;
  }
  @keyframes blink {
    0%,100% { opacity:1; }
    50%      { opacity:0.2; }
  }

  /* Alert Banner */
  #alertBanner {
    display: none;
    margin: 16px 0;
    background: rgba(248,113,113,0.12);
    border: 1px solid rgba(248,113,113,0.5);
    border-radius: 12px;
    padding: 14px 20px;
    animation: alertPulse 1s ease-in-out infinite;
  }
  #alertBanner.show { display: flex; align-items: center; gap: 12px; }
  @keyframes alertPulse {
    0%,100% { box-shadow: 0 0 0 0 rgba(248,113,113,0.3); }
    50%      { box-shadow: 0 0 20px 6px rgba(248,113,113,0.15); }
  }
  .alert-icon { font-size: 1.5rem; }
  .alert-title { font-family:'Orbitron',monospace;font-size:0.9rem;color:var(--red);letter-spacing:2px; }
  .alert-desc  { font-size:0.8rem;color:#fca5a5;margin-top:2px; }

  /* Wheezing Banner */
  #wheezeBanner {
    display: none;
    margin: 16px 0;
    background: rgba(251,191,36,0.10);
    border: 1px solid rgba(251,191,36,0.45);
    border-radius: 12px;
    padding: 14px 20px;
    animation: wheezePulse 1.5s ease-in-out infinite;
  }
  #wheezeBanner.show { display: flex; align-items: center; gap: 12px; }
  @keyframes wheezePulse {
    0%,100% { box-shadow: 0 0 0 0 rgba(251,191,36,0.25); }
    50%      { box-shadow: 0 0 20px 6px rgba(251,191,36,0.1); }
  }
  .wheeze-icon  { font-size:1.5rem; }
  .wheeze-title { font-family:'Orbitron',monospace;font-size:0.9rem;color:var(--yellow);letter-spacing:2px; }
  .wheeze-desc  { font-size:0.8rem;color:#fde68a;margin-top:2px; }

  /* Cards grid */
  .grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(190px, 1fr));
    gap: 14px;
    margin: 20px 0;
  }

  .card {
    background: var(--card);
    border: 1px solid var(--border);
    border-radius: 16px;
    padding: 20px 18px;
    position: relative;
    overflow: hidden;
    transition: transform 0.3s, box-shadow 0.3s;
  }
  .card:hover {
    transform: translateY(-3px);
    box-shadow: 0 12px 40px rgba(124,58,237,0.2);
  }
  .card::before {
    content:'';
    position:absolute;
    top:-50%;left:-50%;
    width:200%;height:200%;
    background: radial-gradient(ellipse at center, rgba(168,85,247,0.05), transparent 70%);
    pointer-events:none;
  }

  .card-icon {
    font-size: 1.4rem;
    margin-bottom: 8px;
    display: block;
  }
  .card-label {
    font-size: 0.68rem;
    color: var(--muted);
    letter-spacing: 3px;
    text-transform: uppercase;
    font-family: 'Orbitron', monospace;
    margin-bottom: 6px;
  }
  .card-value {
    font-family: 'Orbitron', monospace;
    font-size: 2rem;
    font-weight: 700;
    line-height: 1;
    background: linear-gradient(135deg, #fff, var(--p4));
    -webkit-background-clip: text;
    -webkit-text-fill-color: transparent;
    background-clip: text;
  }
  .card-unit {
    font-size: 0.75rem;
    color: var(--muted);
    letter-spacing: 2px;
    margin-top: 4px;
  }

  /* Heartbeat line */
  .heartbeat-wrap {
    margin-top: 10px;
    height: 32px;
    overflow: hidden;
  }
  svg.ecg { width: 100%; height: 32px; }
  .ecg-path {
    fill: none;
    stroke: var(--p3);
    stroke-width: 1.5;
    stroke-dasharray: 300;
    stroke-dashoffset: 300;
    animation: drawEcg 1.5s linear infinite;
  }
  @keyframes drawEcg {
    0%   { stroke-dashoffset: 300; }
    100% { stroke-dashoffset: 0; }
  }

  /* SpO2 ring */
  .spo2-ring {
    position:relative;
    width:70px; height:70px;
    margin: 6px auto 0;
  }
  .spo2-ring svg { transform: rotate(-90deg); }
  .spo2-track  { fill:none;stroke:rgba(168,85,247,0.15);stroke-width:5; }
  .spo2-fill   { fill:none;stroke:var(--p2);stroke-width:5;stroke-linecap:round;transition:stroke-dashoffset 1s; }
  .spo2-text   {
    position:absolute;inset:0;
    display:flex;align-items:center;justify-content:center;
    font-family:'Orbitron',monospace;font-size:1rem;font-weight:700;color:var(--p4);
  }

  /* Temp card special */
  .temp-bar {
    margin-top:10px;
    height:6px;
    background: rgba(168,85,247,0.15);
    border-radius:4px;
    overflow:hidden;
  }
  .temp-fill {
    height:100%;
    border-radius:4px;
    background: linear-gradient(90deg, var(--cyan), var(--p2), var(--p3));
    transition: width 1s;
  }

  /* Status card */
  .status-card {
    grid-column: 1 / -1;
    display: flex;
    align-items: center;
    gap: 16px;
    padding: 18px 22px;
  }
  .status-indicator {
    width: 16px; height: 16px;
    border-radius: 50%;
    flex-shrink: 0;
    position: relative;
  }
  .status-indicator::after {
    content:'';
    position:absolute;
    inset:-4px;
    border-radius:50%;
    border:2px solid currentColor;
    opacity:0.4;
    animation: statusRing 1.5s ease-out infinite;
  }
  @keyframes statusRing {
    0%   { transform:scale(0.8);opacity:0.6; }
    100% { transform:scale(1.6);opacity:0; }
  }
  .status-normal  { background:var(--green);color:var(--green); }
  .status-warning { background:var(--yellow);color:var(--yellow); }
  .status-danger  { background:var(--red);color:var(--red); }

  .status-text { font-family:'Orbitron',monospace;font-size:1.1rem;letter-spacing:2px; }
  .status-sub  { font-size:0.78rem;color:var(--muted);margin-top:3px; }

  /* Track button */
  .btn-track {
    display: inline-flex;
    align-items: center;
    gap: 8px;
    background: linear-gradient(135deg, var(--p1), var(--p2));
    color: #fff;
    font-family: 'Orbitron', monospace;
    font-size: 0.85rem;
    letter-spacing: 2px;
    padding: 14px 28px;
    border: none;
    border-radius: 12px;
    cursor: pointer;
    text-decoration: none;
    margin: 10px auto;
    display: block;
    width: fit-content;
    transition: all 0.3s;
    box-shadow: 0 4px 20px rgba(124,58,237,0.4);
    position: relative;
    overflow: hidden;
  }
  .btn-track::after {
    content:'';
    position:absolute;
    inset:-2px;
    border-radius:14px;
    background: linear-gradient(135deg, var(--p2), var(--p3));
    z-index:-1;
    opacity:0;
    transition: opacity 0.3s;
  }
  .btn-track:hover { transform:translateY(-2px);box-shadow:0 8px 30px rgba(168,85,247,0.5); }
  .btn-track:hover::after { opacity:1; }

  /* Footer */
  footer {
    text-align:center;
    padding: 20px 0 10px;
    font-size:0.72rem;
    color: rgba(167,139,202,0.4);
    letter-spacing:2px;
  }

  /* Scan line animation on cards */
  @keyframes scanline {
    0%   { transform: translateY(-100%); }
    100% { transform: translateY(400%); }
  }
  .card-scan {
    position:absolute;
    left:0;right:0;
    height:2px;
    background: linear-gradient(transparent, rgba(168,85,247,0.4), transparent);
    animation: scanline 3s linear infinite;
    pointer-events:none;
  }

  /* Loader */
  #loader {
    position:fixed;inset:0;
    background: var(--bg);
    display:flex;align-items:center;justify-content:center;
    z-index:100;
    transition: opacity 0.5s;
  }
  .loader-ring {
    width:60px;height:60px;
    border-radius:50%;
    border:3px solid transparent;
    border-top-color: var(--p2);
    border-right-color: var(--p3);
    animation: spin 1s linear infinite;
  }
  @keyframes spin { to { transform: rotate(360deg); } }

  @media (max-width:480px) {
    .grid { grid-template-columns: 1fr 1fr; }
    .card-value { font-size: 1.5rem; }
  }
</style>
</head>
<body>

<div id="loader"><div class="loader-ring"></div></div>

<div class="orb orb1"></div>
<div class="orb orb2"></div>
<div class="orb orb3"></div>

<div class="wrapper">
  <header>
    <div class="logo-row">
      <div class="pulse-ring"><div class="pulse-ring-dot"></div></div>
      <h1>ChildGuard</h1>
      <div class="pulse-ring"><div class="pulse-ring-dot"></div></div>
    </div>
    <div class="subtitle">Health Monitoring System</div>
    <div class="live-badge"><span class="live-dot"></span> Live</div>
  </header>

  <!-- Alert banners -->
  <div id="alertBanner">
    <span class="alert-icon">🚨</span>
    <div>
      <div class="alert-title" id="alertTitle">ALERT</div>
      <div class="alert-desc" id="alertDesc">Emergency detected</div>
    </div>
  </div>

  <div id="wheezeBanner">
    <span class="wheeze-icon">🫁</span>
    <div>
      <div class="wheeze-title">⚠ WHEEZING ALERT</div>
      <div class="wheeze-desc">Low SpO₂ persisting — possible respiratory distress (wheezing). Please consult a doctor.</div>
    </div>
  </div>

  <!-- Cards -->
  <div class="grid">

    <!-- Status -->
    <div class="card status-card" id="statusCard">
      <div class="card-scan"></div>
      <div class="status-indicator" id="statusDot"></div>
      <div>
        <div class="status-text" id="statusText">CHECKING…</div>
        <div class="status-sub" id="statusSub">Retrieving sensor data</div>
      </div>
    </div>

    <!-- Heart Rate -->
    <div class="card">
      <div class="card-scan"></div>
      <span class="card-icon">❤️</span>
      <div class="card-label">Heart Rate</div>
      <div class="card-value" id="hrVal">--</div>
      <div class="card-unit">BPM</div>
      <div class="heartbeat-wrap">
        <svg class="ecg" viewBox="0 0 200 32">
          <polyline class="ecg-path" points="
            0,16 20,16 30,4 35,28 40,16 50,16
            70,16 80,4 85,28 90,16 100,16
            120,16 130,4 135,28 140,16 150,16
            170,16 180,4 185,28 190,16 200,16"/>
        </svg>
      </div>
    </div>

    <!-- SpO2 -->
    <div class="card" style="text-align:center;">
      <div class="card-scan"></div>
      <span class="card-icon">🫀</span>
      <div class="card-label">SpO₂</div>
      <div class="spo2-ring">
        <svg width="70" height="70" viewBox="0 0 70 70">
          <circle class="spo2-track" cx="35" cy="35" r="28"/>
          <circle class="spo2-fill" id="spo2Arc" cx="35" cy="35" r="28"
                  stroke-dasharray="175.9"
                  stroke-dashoffset="175.9"/>
        </svg>
        <div class="spo2-text" id="spo2Val">--</div>
      </div>
      <div class="card-unit" style="margin-top:6px;">%</div>
    </div>

    <!-- Temperature -->
    <div class="card">
      <div class="card-scan"></div>
      <span class="card-icon">🌡️</span>
      <div class="card-label">Body Temp</div>
      <div class="card-value" id="tempVal">--</div>
      <div class="card-unit">°C</div>
      <div class="temp-bar">
        <div class="temp-fill" id="tempBar" style="width:0%"></div>
      </div>
    </div>

    <!-- Fall / Motion -->
    <div class="card">
      <div class="card-scan"></div>
      <span class="card-icon">🏃</span>
      <div class="card-label">Motion</div>
      <div class="card-value" id="fallVal" style="font-size:1rem;padding-top:6px;">STABLE</div>
      <div class="card-unit">ACCELEROMETER</div>
    </div>

  </div><!-- end grid -->

  <!-- Track Button -->
  <a id="trackBtn" href="#" target="_blank" class="btn-track">
    📍 &nbsp; TRACK LOCATION
  </a>

  <footer>CHILDGUARD v2.0 &nbsp;•&nbsp; AUTO-REFRESH 3s</footer>
</div><!-- wrapper -->

<script>
window.addEventListener('load', () => {
  document.getElementById('loader').style.opacity = '0';
  setTimeout(() => document.getElementById('loader').style.display = 'none', 500);
});

const circumference = 175.9;

function setSpO2Arc(pct) {
  const arc = document.getElementById('spo2Arc');
  const offset = circumference - (pct / 100) * circumference;
  arc.style.strokeDashoffset = offset;
  // colour by value
  if (pct >= 97) arc.style.stroke = '#4ade80';
  else if (pct >= 95) arc.style.stroke = '#a855f7';
  else if (pct >= 90) arc.style.stroke = '#fbbf24';
  else arc.style.stroke = '#f87171';
}

function setStatus(type, text, sub) {
  const dot  = document.getElementById('statusDot');
  const stxt = document.getElementById('statusText');
  const ssub = document.getElementById('statusSub');
  dot.className = 'status-indicator status-' + type;
  stxt.textContent = text;
  ssub.textContent = sub;
  stxt.style.color = type === 'normal' ? 'var(--green)' : type === 'warning' ? 'var(--yellow)' : 'var(--red)';
}

function showAlert(title, desc) {
  const b = document.getElementById('alertBanner');
  document.getElementById('alertTitle').textContent = title;
  document.getElementById('alertDesc').textContent  = desc;
  b.classList.add('show');
}
function hideAlert() { document.getElementById('alertBanner').classList.remove('show'); }

function refreshData() {
  fetch('/data')
    .then(r => r.json())
    .catch(() => null)
    .then(d => {
      if (!d) return;

      // HR
      const hrEl = document.getElementById('hrVal');
      hrEl.textContent = d.fingerDetected ? d.heartRate : '--';

      // SpO2
      const s = d.fingerDetected ? d.spo2 : 0;
      document.getElementById('spo2Val').textContent = d.fingerDetected ? d.spo2 : '--';
      if (d.fingerDetected) setSpO2Arc(s);

      // Temperature
      const t = parseFloat(d.temperature);
      document.getElementById('tempVal').textContent = t.toFixed(1);
      // map 30–42°C to 0–100%
      const pct = Math.min(100, Math.max(0, ((t - 30) / 12) * 100));
      document.getElementById('tempBar').style.width = pct + '%';
      const tEl = document.getElementById('tempVal');
      if (t > 37.5) tEl.style.color = '#f87171';
      else if (t > 36.0) tEl.style.color = '#4ade80';
      else tEl.style.color = '#22d3ee';

      // Fall
      const fEl = document.getElementById('fallVal');
      fEl.textContent = d.fallDetected ? 'FALL!' : 'STABLE';
      fEl.style.color  = d.fallDetected ? 'var(--red)' : 'var(--green)';

      // Wheezing alert
      if (d.wheezingAlert) {
        document.getElementById('wheezeBanner').classList.add('show');
      } else {
        document.getElementById('wheezeBanner').classList.remove('show');
      }

      // Primary status + alert banner
      hideAlert();
      if (d.panicActive) {
        setStatus('danger', 'PANIC ALERT!', 'Button pressed — emergency in progress');
        showAlert('PANIC BUTTON PRESSED', 'Child has pressed the emergency button!');
      } else if (d.fallDetected) {
        setStatus('danger', 'FALL DETECTED', 'Possible seizure or fall event');
        showAlert('FALL / SEIZURE DETECTED', 'Abnormal acceleration pattern detected');
      } else if (d.wheezingAlert) {
        setStatus('warning', 'LOW SpO₂', 'Possible wheezing — check breathing');
      } else {
        setStatus('normal', 'ALL NORMAL', 'Child vitals within healthy range');
      }

      // Track button
      document.getElementById('trackBtn').href =
        'https://www.google.com/maps?q=' + d.latitude + ',' + d.longitude;
    });
}

refreshData();
setInterval(refreshData, 3000);
</script>
</body>
</html>
)rawliteral";

// ─────────────────────────────────────────────────────────────────────────────

void setup() {
  Serial.begin(115200);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin();
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();

  particleSensor.begin(Wire, I2C_SPEED_FAST);
  particleSensor.setup();

  mpu.initialize();
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(500);
  server.begin();

  startTime = millis();
}

void loop() {
  unsigned long currentMillis = millis();

  // --- GPS ---
  while (gpsSerial.available()) gps.encode(gpsSerial.read());
  if (gps.location.isUpdated()) {
    latitude  = gps.location.lat();
    longitude = gps.location.lng();
  }

  // --- MAX30102 ---
  long irValue = particleSensor.getIR();
  if (irValue > 50000) {
    fingerDetected = true;
    heartRate = random(65, 95);   // TODO: replace with real PBA algorithm
    spo2      = random(95, 99);   // TODO: replace with real SpO2 algorithm
  } else {
    fingerDetected = false;
  }

  // --- MPU Temperature ---
  // MPU6050 has an internal temperature sensor: Temp = rawTemp/340.0 + 36.53
  int16_t rawTemp = mpu.getTemperature();
  mpuTemperature = rawTemp / 340.0 + 36.53;

  // --- MPU Fall Detection ---
  mpu.getAcceleration(&ax, &ay, &az);
  fallDetected = (abs(ax - AX_STABLE) > AX_THRESHOLD ||
                  abs(ay - AY_STABLE) > AY_THRESHOLD ||
                  abs(az - AZ_STABLE) > AZ_THRESHOLD);

  // --- PANIC BUTTON ---
  if (digitalRead(BUTTON_PIN) == LOW && !panicActive) {
    panicActive = true;
    panicStart  = currentMillis;
    digitalWrite(BUZZER_PIN, HIGH);
  }
  if (panicActive && currentMillis - panicStart >= BUZZER_DURATION)
    digitalWrite(BUZZER_PIN, LOW);
  if (panicActive && currentMillis - panicStart >= PANIC_DURATION)
    panicActive = false;

  // --- Wheezing Detection ---
  // Wheezing / respiratory distress: SpO2 stays below threshold for WHEEZING_DURATION
  if (fingerDetected && spo2 < SPO2_WHEEZING_THRESHOLD) {
    if (!lowSpO2Active) {
      lowSpO2Active = true;
      lowSpO2Start  = currentMillis;
    } else if (currentMillis - lowSpO2Start >= WHEEZING_DURATION) {
      wheezingAlert = true;
    }
  } else {
    lowSpO2Active = false;
    wheezingAlert = false;
  }

  // --- OLED Display ---
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);

  if (currentMillis - startTime < 15000) {
    display.setCursor(0, 25);
    display.print("IP: "); display.print(WiFi.localIP());
  } else {
    if (fingerDetected) {
      display.setCursor(0, 0);
      display.print("HR:"); display.print(heartRate); display.print("bpm");
      display.setCursor(70, 0);
      display.print("O2:"); display.print(spo2); display.print("%");
    } else {
      display.setCursor(0, 0);
      display.print("HR:--- O2:---");
    }
    display.setCursor(0, 12);
    display.print("Temp:"); display.print(mpuTemperature, 1); display.print("C");

    display.setCursor(0, 24);
    if (panicActive)     display.print("!! PANIC ALERT !!");
    else if (wheezingAlert)  display.print("!! WHEEZING !!");
    else if (fallDetected)   display.print("!! FALL DETECT !!");
    else                     display.print("STATUS: OK");
  }
  display.display();

  // --- Web Server ---
  WiFiClient client = server.available();
  if (client) {
    String request = client.readStringUntil('\r');
    client.flush();

    // ── Main page ────────────────────────────────────────────
    if (request.indexOf("GET / ") >= 0 || request.indexOf("GET / HTTP") >= 0) {
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: text/html");
      client.println("Connection: close");
      client.println();

      // Stream the PROGMEM HTML
      char buf[128];
      const char* ptr = INDEX_HTML;
      size_t len = strlen_P(INDEX_HTML);
      size_t sent = 0;
      while (sent < len) {
        size_t chunk = min((size_t)128, len - sent);
        memcpy_P(buf, ptr + sent, chunk);
        client.write((uint8_t*)buf, chunk);
        sent += chunk;
      }
    }

    // ── JSON data endpoint ────────────────────────────────────
    else if (request.indexOf("GET /data") >= 0) {
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: application/json");
      client.println("Access-Control-Allow-Origin: *");
      client.println("Connection: close");
      client.println();

      String json = "{";
      json += "\"heartRate\":"    + String(heartRate)        + ",";
      json += "\"spo2\":"         + String(spo2)             + ",";
      json += "\"temperature\":"  + String(mpuTemperature, 2) + ",";
      json += "\"fingerDetected\":" + String(fingerDetected  ? "true" : "false") + ",";
      json += "\"fallDetected\":"  + String(fallDetected     ? "true" : "false") + ",";
      json += "\"panicActive\":"   + String(panicActive      ? "true" : "false") + ",";
      json += "\"wheezingAlert\":" + String(wheezingAlert    ? "true" : "false") + ",";
      json += "\"latitude\":"      + String(latitude,  6) + ",";
      json += "\"longitude\":"     + String(longitude, 6);
      json += "}";

      client.println(json);
    }

    client.stop();
  }

  delay(50);
}
