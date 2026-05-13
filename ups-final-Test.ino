#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_INA219.h>

// ===== WiFi Credentials =====

const char* ssid = "COFE_Link";
const char* password = "Cofe@123";

// ===== Hardware Pins =====

#define AC_DETECT_PIN 26  // AC presence detection
#define BUZZER_PIN 25

// ===== Global Objects =====
WebServer server(80);
Adafruit_INA219 ina219;

// ===== Global Variables =====
float batteryVoltage = 0;
float batteryCurrent = 0;
float loadCurrent = 0;
float loadPower = 0;
float batteryPercent = 0;
bool acPresent = false;
unsigned long startTime = 0;
float minVoltage = 99;
float maxCurrent = 0;
float temperature = 25;  // Default if no sensor

// ===== Battery Percentage Calculation (12V Lead Acid) =====
float calculateBatteryPercent(float voltage)
{
  if (voltage >= 12.6) return 100;
  if (voltage >= 12.4) return 90;
  if (voltage >= 12.2) return 80;
  if (voltage >= 12.0) return 70;
  if (voltage >= 11.8) return 60;
  if (voltage >= 11.6) return 50;
  if (voltage >= 11.4) return 40;
  if (voltage >= 11.2) return 30;
  if (voltage >= 11.0) return 20;
  if (voltage >= 10.5) return 10;
  return 0;
}

// ===== Read Sensors =====
void readSensors()
{
  // Read INA219
  float shuntVoltage_mV = ina219.getShuntVoltage_mV();
  float busVoltage = ina219.getBusVoltage_V();
  float current_mA = ina219.getCurrent_mA();
  
  // Calculate actual values
  batteryVoltage = busVoltage + (shuntVoltage_mV / 1000.0);
  batteryCurrent = current_mA / 1000.0;
  
  // Load current is absolute value
  loadCurrent = abs(batteryCurrent);
  loadPower = batteryVoltage * loadCurrent;
  
  // Calculate battery percentage
  batteryPercent = calculateBatteryPercent(batteryVoltage);
  
  // Read AC presence (adjust based on your sensor)
  acPresent = digitalRead(AC_DETECT_PIN);
  
  // Track min/max
  if (batteryVoltage < minVoltage && batteryVoltage > 9) minVoltage = batteryVoltage;
  if (loadCurrent > maxCurrent) maxCurrent = loadCurrent;
  
  // Simple debounce for AC detection
  static int acCounter = 0;
  static bool lastAC = false;
  if (acPresent != lastAC) {
    acCounter++;
    if (acCounter > 3) {
      lastAC = acPresent;
      acCounter = 0;
    }
  } else {
    acCounter = 0;
  }
  acPresent = lastAC;
}

// ===== JSON Response Handler =====
void handleData() {
  StaticJsonDocument<512> doc;
  
  // Basic readings
  doc["voltage"] = batteryVoltage;
  doc["current"] = batteryCurrent;
  doc["load_current"] = loadCurrent;
  doc["power"] = loadPower;
  doc["battery"] = batteryPercent;
  doc["acPresent"] = acPresent;
  doc["temperature"] = temperature;
  
  // Additional info
  doc["load_status"] = (loadCurrent > 0.1) ? "LOAD CONNECTED" : "NO LOAD";
  doc["charge_status"] = (batteryCurrent > 0.05) ? "CHARGING" : (batteryCurrent < -0.05) ? "DISCHARGING" : "IDLE";
  doc["min_voltage"] = minVoltage;
  doc["max_current"] = maxCurrent;
  
  // Uptime
  doc["uptime"] = (millis() - startTime) / 1000;
  
  // String responses
  String response;
  serializeJson(doc, response);
  
  // Set CORS headers
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.send(200, "application/json", response);
}

// ===== Handle CORS Preflight =====
void handleOptions() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.send(204);
}

// ===== Root Page (Redirect to dashboard) =====
void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta http-equiv='refresh' content='0;url=/dashboard'></head><body>Redirecting to dashboard...</body></html>";
  server.send(200, "text/html", html);
}

// ===== Dashboard Page =====
void handleDashboard() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/html", getDashboardHTML());
}

// ===== Dashboard HTML Generator =====
String getDashboardHTML() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
<title>UPS Power Monitor - ESP32</title>
<style>
  * { margin: 0; padding: 0; box-sizing: border-box; }
  body {
    font-family: 'Segoe UI', 'Space Grotesk', system-ui, -apple-system, sans-serif;
    background: linear-gradient(135deg, #0a0e1a 0%, #0f172a 100%);
    min-height: 100vh;
    padding: 20px;
    color: #e2e8f0;
  }
  
  .container { max-width: 1400px; margin: 0 auto; }
  
  /* Header */
  .header {
    background: rgba(15, 23, 42, 0.8);
    backdrop-filter: blur(10px);
    border-radius: 20px;
    padding: 20px 30px;
    margin-bottom: 25px;
    border: 1px solid rgba(56, 189, 248, 0.2);
    display: flex;
    justify-content: space-between;
    align-items: center;
    flex-wrap: wrap;
    gap: 15px;
  }
  
  .title h1 {
    font-size: 1.8rem;
    background: linear-gradient(135deg, #38bdf8, #818cf8);
    -webkit-background-clip: text;
    -webkit-text-fill-color: transparent;
    background-clip: text;
  }
  
  .title p { color: #94a3b8; font-size: 0.85rem; margin-top: 5px; }
  
  .status-card {
    background: #1e293b;
    padding: 10px 20px;
    border-radius: 12px;
    text-align: center;
    border-left: 3px solid;
  }
  
  .status-card.online { border-left-color: #22c55e; }
  .status-card.offline { border-left-color: #ef4444; }
  
  /* Grid Layout */
  .grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
    gap: 20px;
    margin-bottom: 25px;
  }
  
  /* Cards */
  .card {
    background: rgba(15, 23, 42, 0.8);
    backdrop-filter: blur(10px);
    border-radius: 20px;
    padding: 20px;
    border: 1px solid rgba(56, 189, 248, 0.15);
    transition: transform 0.2s, border-color 0.2s;
  }
  
  .card:hover { border-color: rgba(56, 189, 248, 0.4); transform: translateY(-2px); }
  
  .card-title {
    font-size: 0.75rem;
    text-transform: uppercase;
    letter-spacing: 1px;
    color: #94a3b8;
    margin-bottom: 12px;
  }
  
  .card-value {
    font-size: 2.5rem;
    font-weight: 700;
    font-family: 'Courier New', monospace;
  }
  
  .card-unit { font-size: 1rem; color: #94a3b8; margin-left: 5px; }
  .card-sub { font-size: 0.75rem; color: #64748b; margin-top: 8px; }
  
  /* Battery Specific */
  .battery-bar {
    background: #1e293b;
    border-radius: 10px;
    height: 20px;
    overflow: hidden;
    margin: 15px 0;
  }
  
  .battery-fill {
    height: 100%;
    background: linear-gradient(90deg, #22c55e, #fbbf24, #ef4444);
    width: 0%;
    transition: width 0.5s ease;
    border-radius: 10px;
  }
  
  /* AC Status */
  .ac-status {
    display: flex;
    align-items: center;
    gap: 15px;
    padding: 15px;
    border-radius: 12px;
    background: #1e293b;
  }
  
  .ac-indicator {
    width: 12px;
    height: 12px;
    border-radius: 50%;
    animation: pulse 1.5s infinite;
  }
  
  .ac-indicator.on { background: #22c55e; box-shadow: 0 0 8px #22c55e; }
  .ac-indicator.off { background: #ef4444; animation: none; }
  
  @keyframes pulse {
    0%, 100% { opacity: 1; transform: scale(1); }
    50% { opacity: 0.5; transform: scale(1.2); }
  }
  
  /* Load Status Special */
  .load-active {
    background: linear-gradient(135deg, rgba(34,197,94,0.1), rgba(34,197,94,0.05));
    border: 1px solid #22c55e;
  }
  
  .load-inactive {
    background: linear-gradient(135deg, rgba(100,116,139,0.1), rgba(100,116,139,0.05));
    border: 1px solid #64748b;
  }
  
  /* Charts */
  .chart-container {
    background: rgba(15, 23, 42, 0.8);
    border-radius: 20px;
    padding: 20px;
    margin-bottom: 25px;
    border: 1px solid rgba(56, 189, 248, 0.15);
  }
  
  canvas { max-height: 300px; width: 100%; }
  
  /* Stats Row */
  .stats-row {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
    gap: 15px;
    margin-bottom: 25px;
  }
  
  .stat-item {
    background: #1e293b;
    padding: 12px;
    border-radius: 12px;
    text-align: center;
  }
  
  .stat-label { font-size: 0.7rem; color: #94a3b8; margin-bottom: 5px; }
  .stat-value { font-size: 1.1rem; font-weight: 600; font-family: monospace; }
  
  /* Footer */
  .footer {
    text-align: center;
    padding: 20px;
    color: #64748b;
    font-size: 0.75rem;
    border-top: 1px solid rgba(56, 189, 248, 0.1);
    margin-top: 25px;
  }
  
  @media (max-width: 640px) {
    body { padding: 10px; }
    .card-value { font-size: 1.8rem; }
  }
</style>
<script src="https://cdn.jsdelivr.net/npm/chart.js@4.4.0/dist/chart.umd.min.js"></script>
</head>
<body>
<div class="container">
  <div class="header">
    <div class="title">
      <h1>⚡ UPS Power Monitor</h1>
      <p>Real-time Battery & Load Monitoring | INA219 Sensor</p>
    </div>
    <div class="status-card online" id="connStatus">
      <div id="connText">🟢 CONNECTED</div>
      <div style="font-size:10px" id="lastUpdate">Waiting for data...</div>
    </div>
  </div>
  
  <div class="grid">
    <!-- Voltage Card -->
    <div class="card">
      <div class="card-title">🔋 BATTERY VOLTAGE</div>
      <div class="card-value"><span id="voltage">--</span><span class="card-unit">V</span></div>
      <div class="card-sub" id="voltageStatus">--</div>
    </div>
    
    <!-- Current Card -->
    <div class="card">
      <div class="card-title">⚡ BATTERY CURRENT</div>
      <div class="card-value"><span id="current">--</span><span class="card-unit">A</span></div>
      <div class="card-sub" id="currentStatus">--</div>
    </div>
    
    <!-- Load Card -->
    <div class="card" id="loadCard">
      <div class="card-title">📊 LOAD STATUS</div>
      <div class="card-value" id="loadValue">--<span class="card-unit">A</span></div>
      <div class="card-sub" id="loadText">--</div>
    </div>
    
    <!-- Power Card -->
    <div class="card">
      <div class="card-title">💪 LOAD POWER</div>
      <div class="card-value"><span id="power">--</span><span class="card-unit">W</span></div>
      <div class="card-sub">Instantaneous power draw</div>
    </div>
  </div>
  
  <!-- Battery Percentage Card -->
  <div class="card" style="margin-bottom:25px">
    <div class="card-title">🔋 BATTERY STATE OF CHARGE</div>
    <div class="battery-bar">
      <div class="battery-fill" id="batteryFill"></div>
    </div>
    <div style="display: flex; justify-content: space-between; margin-top: 10px">
      <span id="batteryPercent">--%</span>
      <span id="batteryDetail">--</span>
    </div>
  </div>
  
  <!-- AC Status -->
  <div class="card" style="margin-bottom:25px">
    <div class="ac-status" id="acStatusCard">
      <div class="ac-indicator" id="acIndicator"></div>
      <div>
        <div style="font-weight:600" id="acText">AC Power Status</div>
        <div style="font-size:12px; color:#94a3b8" id="acDetail">Checking...</div>
      </div>
    </div>
  </div>
  
  <!-- Chart -->
  <div class="chart-container">
    <div class="card-title">📈 VOLTAGE & CURRENT HISTORY</div>
    <canvas id="historyChart"></canvas>
  </div>
  
  <!-- Additional Stats -->
  <div class="stats-row">
    <div class="stat-item">
      <div class="stat-label">📉 MIN VOLTAGE</div>
      <div class="stat-value" id="minVoltage">-- V</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">📈 MAX CURRENT</div>
      <div class="stat-value" id="maxCurrent">-- A</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">⏱️ ESP32 UPTIME</div>
      <div class="stat-value" id="uptime">--</div>
    </div>
    <div class="stat-item">
      <div class="stat-label">🌡️ TEMPERATURE</div>
      <div class="stat-value" id="temp">-- °C</div>
    </div>
  </div>
  
  <div class="footer">
    <span>UPS Monitor v2.0 | INA219 | Real-time Updates Every 2 Seconds</span>
  </div>
</div>

<script>
  // Chart setup
  const ctx = document.getElementById('historyChart').getContext('2d');
  const maxPoints = 30;
  let voltageHistory = [];
  let currentHistory = [];
  let timeLabels = [];
  
  const chart = new Chart(ctx, {
    type: 'line',
    data: {
      labels: timeLabels,
      datasets: [
        {
          label: 'Voltage (V)',
          data: voltageHistory,
          borderColor: '#38bdf8',
          backgroundColor: 'rgba(56, 189, 248, 0.1)',
          yAxisID: 'y',
          tension: 0.3,
          fill: true,
          pointRadius: 0
        },
        {
          label: 'Load Current (A)',
          data: currentHistory,
          borderColor: '#22c55e',
          backgroundColor: 'rgba(34, 197, 94, 0.1)',
          yAxisID: 'y1',
          tension: 0.3,
          fill: true,
          pointRadius: 0
        }
      ]
    },
    options: {
      responsive: true,
      maintainAspectRatio: true,
      interaction: { mode: 'index', intersect: false },
      plugins: {
        legend: { position: 'top', labels: { color: '#e2e8f0', font: { size: 11 } } },
        tooltip: { mode: 'index', intersect: false }
      },
      scales: {
        x: { ticks: { color: '#94a3b8', maxRotation: 45, autoSkip: true, maxTicksLimit: 8 } },
        y: { 
          title: { display: true, text: 'Voltage (V)', color: '#38bdf8' },
          ticks: { color: '#38bdf8', callback: v => v + 'V' },
          grid: { color: 'rgba(56, 189, 248, 0.1)' }
        },
        y1: {
          position: 'right',
          title: { display: true, text: 'Current (A)', color: '#22c55e' },
          ticks: { color: '#22c55e', callback: v => v + 'A' },
          grid: { display: false }
        }
      }
    }
  });
  
  // Update history
  function updateHistory(voltage, current) {
    const now = new Date().toLocaleTimeString();
    timeLabels.push(now);
    voltageHistory.push(voltage);
    currentHistory.push(current);
    
    if (timeLabels.length > maxPoints) {
      timeLabels.shift();
      voltageHistory.shift();
      currentHistory.shift();
    }
    
    chart.update();
  }
  
  // Update UI with data
  function updateUI(data) {
    // Voltage
    document.getElementById('voltage').innerHTML = data.voltage.toFixed(2);
    document.getElementById('voltageStatus').innerHTML = 
      data.voltage >= 12.6 ? '⚡ Full / Charging' : 
      data.voltage >= 12.0 ? '✅ Normal' : 
      data.voltage >= 11.0 ? '⚠️ Low' : '🔴 Critical';
    
    // Current
    document.getElementById('current').innerHTML = Math.abs(data.current).toFixed(3);
    document.getElementById('currentStatus').innerHTML = 
      data.current > 0.05 ? '🔋 CHARGING' : 
      data.current < -0.05 ? '🔌 DISCHARGING' : '⏸️ IDLE';
    
    // Load
    const loadVal = Math.abs(data.load_current || Math.abs(data.current));
    document.getElementById('loadValue').innerHTML = loadVal.toFixed(3);
    
    const loadCard = document.getElementById('loadCard');
    if (loadVal > 0.1) {
      loadCard.classList.add('load-active');
      loadCard.classList.remove('load-inactive');
      document.getElementById('loadText').innerHTML = '✅ LOAD CONNECTED - ' + loadVal.toFixed(2) + 'A';
    } else {
      loadCard.classList.add('load-inactive');
      loadCard.classList.remove('load-active');
      document.getElementById('loadText').innerHTML = '❌ NO LOAD DETECTED';
    }
    
    // Power
    document.getElementById('power').innerHTML = data.power.toFixed(1);
    
    // Battery Percent
    const pct = data.battery;
    document.getElementById('batteryPercent').innerHTML = pct + '%';
    document.getElementById('batteryFill').style.width = pct + '%';
    
    // Battery fill color based on percentage
    if (pct > 50) document.getElementById('batteryFill').style.background = 'linear-gradient(90deg, #22c55e, #16a34a)';
    else if (pct > 20) document.getElementById('batteryFill').style.background = 'linear-gradient(90deg, #fbbf24, #f59e0b)';
    else document.getElementById('batteryFill').style.background = 'linear-gradient(90deg, #ef4444, #dc2626)';
    
    document.getElementById('batteryDetail').innerHTML = 
      pct > 80 ? '🎯 Excellent' : 
      pct > 50 ? '👍 Good' : 
      pct > 20 ? '⚠️ Low - Consider Charging' : '🚨 Critical - Charge Immediately';
    
    // AC Status
    const acIndicator = document.getElementById('acIndicator');
    const acText = document.getElementById('acText');
    const acDetail = document.getElementById('acDetail');
    
    if (data.acPresent) {
      acIndicator.className = 'ac-indicator on';
      acText.innerHTML = '✅ AC MAINS PRESENT';
      acDetail.innerHTML = 'Grid power OK - Battery charging if needed';
    } else {
      acIndicator.className = 'ac-indicator off';
      acText.innerHTML = '❌ AC MAINS LOST';
      acDetail.innerHTML = 'Running on BATTERY power - Conserve energy!';
    }
    
    // Additional stats
    document.getElementById('minVoltage').innerHTML = (data.min_voltage || data.voltage).toFixed(2) + ' V';
    document.getElementById('maxCurrent').innerHTML = (data.max_current || loadVal).toFixed(3) + ' A';
    document.getElementById('uptime').innerHTML = formatUptime(data.uptime || 0);
    document.getElementById('temp').innerHTML = (data.temperature || 25).toFixed(1) + ' °C';
    
    // Update history chart
    updateHistory(data.voltage, loadVal);
    
    // Connection status
    document.getElementById('lastUpdate').innerHTML = 'Last update: ' + new Date().toLocaleTimeString();
    document.getElementById('connText').innerHTML = '🟢 LIVE DATA';
  }
  
  // Format uptime
  function formatUptime(seconds) {
    const h = Math.floor(seconds / 3600);
    const m = Math.floor((seconds % 3600) / 60);
    const s = seconds % 60;
    if (h > 0) return `${h}h ${m}m`;
    if (m > 0) return `${m}m ${s}s`;
    return `${s}s`;
  }
  
  // Fetch data from ESP32
  async function fetchData() {
    try {
      const response = await fetch('/data', {
        method: 'GET',
        headers: { 'Content-Type': 'application/json' }
      });
      
      if (!response.ok) throw new Error('HTTP ' + response.status);
      
      const data = await response.json();
      updateUI(data);
      
      document.getElementById('connStatus').className = 'status-card online';
    } catch (error) {
      console.error('Fetch error:', error);
      document.getElementById('connStatus').className = 'status-card offline';
      document.getElementById('connText').innerHTML = '🔴 CONNECTION LOST';
      document.getElementById('lastUpdate').innerHTML = 'Error: ' + error.message;
    }
  }
  
  // Auto-refresh every 2 seconds
  setInterval(fetchData, 2000);
  fetchData();
</script>
</body>
</html>
  )rawliteral";
  return html;
}

// ===== Setup =====
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== UPS Power Monitor Starting ===");
  
  // Initialize pins
  pinMode(AC_DETECT_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  // Initialize I2C
  Wire.begin(21, 22);
  Wire.setClock(100000);
  
  // Initialize INA219
  if (!ina219.begin()) {
    Serial.println("❌ INA219 NOT FOUND!");
    Serial.println("Check wiring: VCC→5V, GND→GND, SDA→21, SCL→22");
    while(1) {
      delay(1000);
      Serial.println("Waiting for INA219...");
    }
  }
  
  // Configure INA219
  ina219.setCalibration_32V_2A();
  Serial.println("✅ INA219 initialized");
  
  // Connect WiFi
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ WiFi Connected!");
    Serial.print("📡 ESP32 IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n❌ WiFi Failed! Running in AP mode...");
    WiFi.softAP("UPS_Monitor", "12345678");
    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());
  }
  
  // Setup web server routes
  server.on("/", handleRoot);
  server.on("/dashboard", handleDashboard);
  server.on("/data", HTTP_GET, handleData);
  server.on("/data", HTTP_OPTIONS, handleOptions);
  
  server.begin();
  Serial.println("✅ Web server started");
  Serial.println("🌐 Open browser at: http://" + WiFi.localIP().toString() + "/dashboard");
  
  startTime = millis();
  
  // Initial sensor read
  delay(100);
  readSensors();
}

// ===== Main Loop =====
void loop() {
  server.handleClient();
  
  static unsigned long lastRead = 0;
  if (millis() - lastRead > 500) {
    readSensors();
    lastRead = millis();
  }
  
  // Buzzer alert for critical battery
  if (batteryPercent < 15 && !acPresent) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(100);
    digitalWrite(BUZZER_PIN, LOW);
    delay(900);
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }
  
  delay(10);
}