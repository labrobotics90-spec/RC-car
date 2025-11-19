#include <WiFi.h>
#include <WebServer.h>

// WiFi Credentials
const char* ssid = "Car_WiFi";
const char* password = "12345678";

WebServer server(80);

// Motor Pins - Single L298N Driver (6 pins)
#define ENA 13  // Enable A - Left Motors PWM
#define IN1 12  // Motor A Forward
#define IN2 14  // Motor A Backward
#define IN3 27  // Motor B Forward  
#define IN4 26  // Motor B Backward
#define ENB 25  // Enable B - Right Motors PWM

// Lighting Pins
#define HEADLIGHT_LEFT 18    // Front left headlight
#define HEADLIGHT_RIGHT 19   // Front right headlight  
#define TAIL_LIGHT_LEFT 21   // Rear left tail light
#define TAIL_LIGHT_RIGHT 33  // Rear right tail light
#define INDICATOR_LEFT 32    // Left turn indicator
#define INDICATOR_RIGHT 23   // Right turn indicator

// Servo using LEDC
#define SERVO_PIN 22
#define SERVO_CHANNEL 0
#define SERVO_FREQ 50
#define SERVO_RESOLUTION 16

// Ultrasonic Pins
#define TRIG_PIN 5
#define ECHO_PIN 4

// Control Settings
bool autoMode = false;
bool buttonPressed = false;
const int OBSTACLE_DISTANCE = 20;
int currentServoAngle = 90;

// Speed Control Settings
int carSpeed = 150;
const int MAX_SPEED = 255;
const int MIN_SPEED = 80;
unsigned long lastCommandTime = 0;
const unsigned long COMMAND_TIMEOUT = 300;

// Lighting Control
bool headlightsOn = false;
bool taillightsOn = false;
bool leftIndicatorOn = false;
bool rightIndicatorOn = false;
bool hazardsOn = false;
unsigned long lastBlinkTime = 0;
const unsigned long BLINK_INTERVAL = 500;

// Joystick control variables
String currentDirection = "";
unsigned long lastJoystickUpdate = 0;
const unsigned long JOYSTICK_UPDATE_INTERVAL = 100;

void setup() {
  Serial.begin(115200);
  Serial.println("🚗 ESP32 Smart Car Starting...");

  // Motor pins setup
  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(ENB, OUTPUT);

  // Lighting pins setup
  pinMode(HEADLIGHT_LEFT, OUTPUT);
  pinMode(HEADLIGHT_RIGHT, OUTPUT);
  pinMode(TAIL_LIGHT_LEFT, OUTPUT);
  pinMode(TAIL_LIGHT_RIGHT, OUTPUT);
  pinMode(INDICATOR_LEFT, OUTPUT);
  pinMode(INDICATOR_RIGHT, OUTPUT);

  // Set initial speed
  setSpeed(carSpeed);

  // Servo setup
  setupServo();
  
  // Test servo immediately
  Serial.println("🎯 Testing Servo...");
  moveServo(90);
  delay(500);

  // Ultrasonic setup
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // Create WiFi Access Point
  Serial.println("📡 Creating WiFi Access Point...");
  WiFi.softAP(ssid, password);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("🌐 AP IP address: ");
  Serial.println(IP);

  // Web Server Routes
  server.on("/", handleRoot);
  server.on("/control", handleControl);
  server.on("/stop", handleStop);
  server.on("/distance", handleDistance);
  server.on("/mode", handleMode);
  server.on("/servo", handleServoControl);
  server.on("/speed", handleSpeedControl);
  server.on("/lights", handleLightsControl);

  server.begin();
  Serial.println("✅ Web server started");
  stopMotors();
  updateLights();
}

void loop() {
  server.handleClient();

  // Auto stop if no joystick command for timeout period
  if (!autoMode && buttonPressed && (millis() - lastCommandTime > COMMAND_TIMEOUT)) {
    stopMotors();
    buttonPressed = false;
    currentDirection = "";
    Serial.println("⏹️ Auto-stop: No joystick input");
  }

  // Handle indicator blinking
  handleIndicatorBlinking();

  // Continuous joystick control
  if (buttonPressed && !autoMode && (millis() - lastJoystickUpdate > JOYSTICK_UPDATE_INTERVAL)) {
    executeDirection(currentDirection);
    lastJoystickUpdate = millis();
  }

  if (autoMode) {
    obstacleAvoidance();
  }
}

void handleIndicatorBlinking() {
  if (millis() - lastBlinkTime > BLINK_INTERVAL) {
    if (hazardsOn) {
      // Hazard lights - both indicators blink together
      digitalWrite(INDICATOR_LEFT, !digitalRead(INDICATOR_LEFT));
      digitalWrite(INDICATOR_RIGHT, digitalRead(INDICATOR_LEFT));
    } else if (leftIndicatorOn) {
      // Left indicator blinking
      digitalWrite(INDICATOR_LEFT, !digitalRead(INDICATOR_LEFT));
      digitalWrite(INDICATOR_RIGHT, LOW);
    } else if (rightIndicatorOn) {
      // Right indicator blinking
      digitalWrite(INDICATOR_RIGHT, !digitalRead(INDICATOR_RIGHT));
      digitalWrite(INDICATOR_LEFT, LOW);
    } else {
      // All indicators off
      digitalWrite(INDICATOR_LEFT, LOW);
      digitalWrite(INDICATOR_RIGHT, LOW);
    }
    lastBlinkTime = millis();
  }
}

void updateLights() {
  // Headlights
  digitalWrite(HEADLIGHT_LEFT, headlightsOn);
  digitalWrite(HEADLIGHT_RIGHT, headlightsOn);
  
  // Taillights
  digitalWrite(TAIL_LIGHT_LEFT, taillightsOn);
  digitalWrite(TAIL_LIGHT_RIGHT, taillightsOn);
  
  Serial.print("💡 Lights - Head: ");
  Serial.print(headlightsOn ? "ON" : "OFF");
  Serial.print(" | Tail: ");
  Serial.print(taillightsOn ? "ON" : "OFF");
  Serial.print(" | Indicators: ");
  if (hazardsOn) Serial.println("HAZARD");
  else if (leftIndicatorOn) Serial.println("LEFT");
  else if (rightIndicatorOn) Serial.println("RIGHT");
  else Serial.println("OFF");
}

// Servo setup
void setupServo() {
  ledcAttach(SERVO_PIN, SERVO_FREQ, SERVO_RESOLUTION);
  Serial.println("✅ Servo initialized");
}

// Servo control
void moveServo(int angle) {
  if (angle >= 0 && angle <= 180) {
    int pulseWidth = map(angle, 0, 180, 500, 2400);
    uint32_t duty = (pulseWidth * (1 << SERVO_RESOLUTION)) / 20000;
    ledcWrite(SERVO_PIN, duty);
    currentServoAngle = angle;
    
    Serial.print("🎯 Servo moved to: ");
    Serial.println(angle);
  }
}

// Set speed for all motors
void setSpeed(int speed) {
  speed = constrain(speed, MIN_SPEED, MAX_SPEED);
  carSpeed = speed;

  analogWrite(ENA, carSpeed);
  analogWrite(ENB, carSpeed);

  Serial.print("🎚️ Speed set to: ");
  Serial.println(carSpeed);
}

// Execute direction command
void executeDirection(String direction) {
  if (direction == "forward") {
    moveForward();
  } else if (direction == "backward") {
    moveBackward();
  } else if (direction == "left") {
    turnLeft();
  } else if (direction == "right") {
    turnRight();
  } else if (direction == "stop") {
    stopMotors();
  }
}

// Motor Control Functions
void moveForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  // Auto turn off tail lights when moving forward
  taillightsOn = false;
  updateLights();

  buttonPressed = true;
  lastCommandTime = millis();
  Serial.println("🔼 MOVING FORWARD");
}

void moveBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);

  // Auto turn on tail lights when reversing
  taillightsOn = true;
  updateLights();

  buttonPressed = true;
  lastCommandTime = millis();
  Serial.println("🔽 MOVING BACKWARD");
}

void turnLeft() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);

  // Activate left indicator
  leftIndicatorOn = true;
  rightIndicatorOn = false;
  hazardsOn = false;
  updateLights();

  buttonPressed = true;
  lastCommandTime = millis();
  Serial.println("↩️ TURNING LEFT");
}

void turnRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);

  // Activate right indicator
  rightIndicatorOn = true;
  leftIndicatorOn = false;
  hazardsOn = false;
  updateLights();

  buttonPressed = true;
  lastCommandTime = millis();
  Serial.println("↪️ TURNING RIGHT");
}

void stopMotors() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);

  // Turn off indicators when stopped (unless hazards are on)
  if (!hazardsOn) {
    leftIndicatorOn = false;
    rightIndicatorOn = false;
  }
  
  // Turn off tail lights when stopped (unless manually turned on)
  if (!headlightsOn) { // If headlights are off, assume it's daytime - turn off tail lights
    taillightsOn = false;
  }
  
  updateLights();

  buttonPressed = false;
  currentDirection = "";
  Serial.println("🛑 ALL MOTORS STOPPED");
}

void stopIndicators() {
  leftIndicatorOn = false;
  rightIndicatorOn = false;
  hazardsOn = false;
  updateLights();
}

// Get Distance from Ultrasonic
float getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0) return 999;

  float distance = duration * 0.034 / 2;
  return distance;
}

// Scan area with servo
float scanArea(int angle) {
  moveServo(angle);
  delay(500);
  return getDistance();
}

// Obstacle Avoidance Algorithm
void obstacleAvoidance() {
  float centerDist = scanArea(90);

  if (centerDist > OBSTACLE_DISTANCE) {
    moveForward();
    delay(300);
  } else {
    stopMotors();
    delay(200);

    float leftDist = scanArea(150);
    float rightDist = scanArea(30);

    if (leftDist > rightDist && leftDist > OBSTACLE_DISTANCE) {
      turnLeft();
      delay(400);
      stopMotors();
    } else if (rightDist > OBSTACLE_DISTANCE) {
      turnRight();
      delay(400);
      stopMotors();
    } else {
      moveBackward();
      delay(600);
      stopMotors();
      turnLeft();
      delay(500);
      stopMotors();
    }
  }
  moveServo(90);
}

// 🌐 Fixed Joystick Dashboard
void handleRoot() {
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html>
  <head>
    <title>🚗 Smart Car Remote</title>
    <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
    <style>
      * {
        margin: 0;
        padding: 0;
        box-sizing: border-box;
        -webkit-user-select: none;
        -webkit-touch-callout: none;
        -webkit-tap-highlight-color: transparent;
      }
      
      body {
        font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
        background: linear-gradient(135deg, #1e3c72, #2a5298);
        color: white;
        overflow: hidden;
        width: 100vw;
        height: 100vh;
        touch-action: none;
      }
      
      .dashboard {
        width: 100vw;
        height: 100vh;
        display: flex;
        flex-direction: column;
        padding: 10px;
        background: rgba(0, 0, 0, 0.7);
      }
      
      .status-bar {
        display: flex;
        justify-content: space-between;
        align-items: center;
        padding: 10px;
        background: rgba(255, 255, 255, 0.1);
        border-radius: 15px;
        margin-bottom: 10px;
      }
      
      .status-item {
        display: flex;
        align-items: center;
        gap: 8px;
        font-size: 14px;
      }
      
      .status-dot {
        width: 10px;
        height: 10px;
        border-radius: 50%;
      }
      
      .connected { background: #00ff88; box-shadow: 0 0 10px #00ff88; }
      .disconnected { background: #ff4444; }
      
      .main-content {
        flex: 1;
        display: flex;
        gap: 10px;
      }
      
      .joystick-panel {
        flex: 2;
        display: flex;
        flex-direction: column;
        align-items: center;
        justify-content: center;
        background: rgba(255, 255, 255, 0.1);
        border-radius: 20px;
        padding: 20px;
      }
      
      .joystick-area {
        width: 280px;
        height: 280px;
        background: rgba(0, 0, 0, 0.5);
        border-radius: 50%;
        position: relative;
        border: 3px solid #444;
        touch-action: none;
      }
      
      .joystick-handle {
        width: 80px;
        height: 80px;
        background: linear-gradient(145deg, #ff6b6b, #ff8e8e);
        border-radius: 50%;
        position: absolute;
        top: 50%;
        left: 50%;
        transform: translate(-50%, -50%);
        cursor: pointer;
        box-shadow: 0 4px 15px rgba(0,0,0,0.3);
        border: 3px solid #fff;
        transition: all 0.1s;
      }
      
      .control-panel {
        flex: 1;
        display: flex;
        flex-direction: column;
        gap: 10px;
      }
      
      .control-section {
        background: rgba(255, 255, 255, 0.1);
        border-radius: 15px;
        padding: 15px;
      }
      
      .section-title {
        font-size: 16px;
        margin-bottom: 10px;
        color: #00ff88;
        text-align: center;
      }
      
      .speed-control {
        text-align: center;
      }
      
      .speed-slider {
        width: 100%;
        margin: 10px 0;
        -webkit-appearance: none;
        height: 8px;
        border-radius: 4px;
        background: #333;
        outline: none;
      }
      
      .speed-slider::-webkit-slider-thumb {
        -webkit-appearance: none;
        width: 20px;
        height: 20px;
        border-radius: 50%;
        background: #ff9800;
        cursor: pointer;
        box-shadow: 0 0 10px #ff9800;
      }
      
      .light-controls {
        display: grid;
        grid-template-columns: 1fr 1fr;
        gap: 8px;
      }
      
      .light-btn {
        padding: 10px;
        border: none;
        border-radius: 10px;
        color: white;
        font-size: 12px;
        cursor: pointer;
        transition: all 0.3s;
      }
      
      .btn-headlight { background: #2196F3; }
      .btn-taillight { background: #f44336; }
      .btn-left-indicator { background: #FF9800; }
      .btn-right-indicator { background: #FF9800; }
      .btn-hazard { background: #FF5722; }
      .btn-lights-off { background: #666; }
      
      .light-btn.active {
        transform: scale(1.05);
        box-shadow: 0 0 15px currentColor;
      }
      
      .mode-controls {
        display: flex;
        gap: 8px;
      }
      
      .mode-btn {
        flex: 1;
        padding: 12px;
        border: none;
        border-radius: 10px;
        color: white;
        font-weight: bold;
        cursor: pointer;
      }
      
      .btn-manual { background: #4CAF50; }
      .btn-auto { background: #9C27B0; }
      
      .mode-btn.active {
        transform: scale(1.05);
        box-shadow: 0 0 15px currentColor;
      }
      
      .sensor-data {
        text-align: center;
      }
      
      .data-value {
        font-size: 24px;
        font-weight: bold;
        color: #00ff88;
        text-shadow: 0 0 10px #00ff88;
      }
      
      .gauge {
        width: 100%;
        height: 20px;
        background: #333;
        border-radius: 10px;
        overflow: hidden;
        margin: 10px 0;
      }
      
      .gauge-fill {
        height: 100%;
        background: linear-gradient(90deg, #00ff88, #00cc66);
        border-radius: 10px;
        transition: width 0.3s;
      }
      
      .direction-labels {
        position: absolute;
        width: 100%;
        height: 100%;
        pointer-events: none;
      }
      
      .direction-label {
        position: absolute;
        color: rgba(255, 255, 255, 0.7);
        font-size: 14px;
        font-weight: bold;
      }
      
      .label-forward { top: 10%; left: 50%; transform: translateX(-50%); }
      .label-backward { bottom: 10%; left: 50%; transform: translateX(-50%); }
      .label-left { top: 50%; left: 10%; transform: translateY(-50%); }
      .label-right { top: 50%; right: 10%; transform: translateY(-50%); }
      
      @keyframes pulse {
        0%, 100% { opacity: 1; }
        50% { opacity: 0.5; }
      }
      
      .blinking {
        animation: pulse 1s infinite;
      }
      
      .joystick-active {
        background: linear-gradient(145deg, #ff4444, #ff8e8e) !important;
        transform: scale(1.1) !important;
      }
    </style>
  </head>
  <body>
    <div class="dashboard">
      <div class="status-bar">
        <div class="status-item">
          <div class="status-dot connected" id="connectionDot"></div>
          <span id="connectionStatus">CONNECTED</span>
        </div>
        <div class="status-item">
          <span>🚗 Mode:</span>
          <span id="modeText">MANUAL</span>
        </div>
        <div class="status-item">
          <span>⚡ Speed:</span>
          <span id="speedValue">150</span>
        </div>
        <div class="status-item">
          <span>📶 192.168.4.1</span>
        </div>
      </div>
      
      <div class="main-content">
        <div class="joystick-panel">
          <h3 style="margin-bottom: 20px; color: #fff;">🎮 JOYSTICK CONTROL</h3>
          <div class="joystick-area" id="joystickArea">
            <div class="direction-labels">
              <div class="direction-label label-forward">↑ FORWARD</div>
              <div class="direction-label label-backward">↓ REVERSE</div>
              <div class="direction-label label-left">← LEFT</div>
              <div class="direction-label label-right">→ RIGHT</div>
            </div>
            <div class="joystick-handle" id="joystickHandle"></div>
          </div>
          <div style="margin-top: 20px; text-align: center;">
            <div id="currentDirection" style="margin-bottom: 10px; font-size: 18px; color: #00ff88;">STOPPED</div>
            <button onclick="emergencyStop()" style="
              padding: 12px 24px;
              background: #f44336;
              color: white;
              border: none;
              border-radius: 10px;
              font-size: 16px;
              font-weight: bold;
              cursor: pointer;
            ">🛑 EMERGENCY STOP</button>
          </div>
        </div>
        
        <div class="control-panel">
          <div class="control-section speed-control">
            <div class="section-title">🚀 SPEED CONTROL</div>
            <div class="data-value" id="speedDisplay">150</div>
            <input type="range" min="80" max="255" value="150" class="speed-slider" 
                   oninput="setSpeed(this.value)" id="speedSlider">
            <div class="gauge">
              <div class="gauge-fill" id="speedGauge" style="width: 58.8%"></div>
            </div>
          </div>
          
          <div class="control-section">
            <div class="section-title">💡 LIGHTING CONTROL</div>
            <div class="light-controls">
              <button class="light-btn btn-headlight" onclick="toggleLight('headlight')">HEADLIGHTS</button>
              <button class="light-btn btn-taillight" onclick="toggleLight('taillight')">TAIL LIGHTS</button>
              <button class="light-btn btn-left-indicator" onclick="toggleLight('left')">← INDICATOR</button>
              <button class="light-btn btn-right-indicator" onclick="toggleLight('right')">→ INDICATOR</button>
              <button class="light-btn btn-hazard" onclick="toggleLight('hazard')">🚨 HAZARD</button>
              <button class="light-btn btn-lights-off" onclick="toggleLight('off')">LIGHTS OFF</button>
            </div>
          </div>
          
          <div class="control-section">
            <div class="section-title">🤖 DRIVING MODE</div>
            <div class="mode-controls">
              <button class="mode-btn btn-manual active" onclick="setMode('manual')">🎮 MANUAL</button>
              <button class="mode-btn btn-auto" onclick="setMode('auto')">🤖 AUTO</button>
            </div>
          </div>
          
          <div class="control-section sensor-data">
            <div class="section-title">📡 SENSOR DATA</div>
            <div>Distance: <span class="data-value" id="distance">--</span> cm</div>
            <div class="gauge">
              <div class="gauge-fill" id="distanceGauge" style="width: 0%"></div>
            </div>
            <div style="margin-top: 10px;">Servo: <span class="data-value" id="servoAngle">90</span>°</div>
          </div>
        </div>
      </div>
    </div>

    <script>
      let isConnected = true;
      let joystickActive = false;
      let currentMode = 'manual';
      let currentDirection = 'stop';
      let joystickInterval;
      
      // Joystick functionality
      const joystickArea = document.getElementById('joystickArea');
      const joystickHandle = document.getElementById('joystickHandle');
      const directionDisplay = document.getElementById('currentDirection');
      const centerX = joystickArea.offsetWidth / 2;
      const centerY = joystickArea.offsetHeight / 2;
      const maxDistance = 100;
      
      function updateJoystick(x, y) {
        const rect = joystickArea.getBoundingClientRect();
        const dx = x - rect.left - centerX;
        const dy = y - rect.top - centerY;
        const distance = Math.sqrt(dx * dx + dy * dy);
        const angle = Math.atan2(dy, dx);
        
        let limitedX, limitedY;
        if (distance > maxDistance) {
          limitedX = centerX + (dx / distance) * maxDistance;
          limitedY = centerY + (dy / distance) * maxDistance;
        } else {
          limitedX = centerX + dx;
          limitedY = centerY + dy;
        }
        
        joystickHandle.style.left = limitedX + 'px';
        joystickHandle.style.top = limitedY + 'px';
        
        // Determine direction based on angle and distance
        let newDirection = 'stop';
        let directionText = 'STOPPED';
        
        if (distance > 30) {
          if (angle > -Math.PI/4 && angle < Math.PI/4) {
            newDirection = 'right';
            directionText = '→ TURNING RIGHT';
          } else if (angle > Math.PI/4 && angle < 3*Math.PI/4) {
            newDirection = 'backward';
            directionText = '↓ MOVING BACKWARD';
          } else if (angle < -Math.PI/4 && angle > -3*Math.PI/4) {
            newDirection = 'forward';
            directionText = '↑ MOVING FORWARD';
          } else {
            newDirection = 'left';
            directionText = '← TURNING LEFT';
          }
        }
        
        if (newDirection !== currentDirection) {
          currentDirection = newDirection;
          directionDisplay.textContent = directionText;
          sendCommand(currentDirection);
        }
        
        // Visual feedback
        if (currentDirection !== 'stop') {
          joystickHandle.classList.add('joystick-active');
        } else {
          joystickHandle.classList.remove('joystick-active');
        }
      }
      
      function resetJoystick() {
        joystickHandle.style.left = '50%';
        joystickHandle.style.top = '50%';
        joystickHandle.classList.remove('joystick-active');
        currentDirection = 'stop';
        directionDisplay.textContent = 'STOPPED';
        sendCommand('stop');
      }
      
      // Touch events for mobile
      joystickArea.addEventListener('touchstart', (e) => {
        e.preventDefault();
        joystickActive = true;
        const touch = e.touches[0];
        updateJoystick(touch.clientX, touch.clientY);
      });
      
      joystickArea.addEventListener('touchmove', (e) => {
        e.preventDefault();
        if (joystickActive) {
          const touch = e.touches[0];
          updateJoystick(touch.clientX, touch.clientY);
        }
      });
      
      joystickArea.addEventListener('touchend', (e) => {
        e.preventDefault();
        joystickActive = false;
        resetJoystick();
      });
      
      joystickArea.addEventListener('touchcancel', (e) => {
        e.preventDefault();
        joystickActive = false;
        resetJoystick();
      });
      
      // Mouse events for desktop
      joystickArea.addEventListener('mousedown', (e) => {
        joystickActive = true;
        updateJoystick(e.clientX, e.clientY);
      });
      
      document.addEventListener('mousemove', (e) => {
        if (joystickActive) {
          updateJoystick(e.clientX, e.clientY);
        }
      });
      
      document.addEventListener('mouseup', () => {
        if (joystickActive) {
          joystickActive = false;
          resetJoystick();
        }
      });
      
      function sendCommand(command) {
        fetch('/control?cmd=' + command)
          .catch(error => console.log('Command error:', error));
      }
      
      function emergencyStop() {
        resetJoystick();
      }
      
      function setSpeed(speed) {
        document.getElementById('speedDisplay').textContent = speed;
        document.getElementById('speedValue').textContent = speed;
        let speedPercent = ((speed - 80) / (255 - 80)) * 100;
        document.getElementById('speedGauge').style.width = speedPercent + '%';
        
        fetch('/speed?value=' + speed)
          .catch(error => console.log('Speed error:', error));
      }
      
      function setMode(mode) {
        fetch('/mode?m=' + mode)
          .then(() => {
            currentMode = mode;
            document.getElementById('modeText').textContent = mode.toUpperCase();
            document.querySelector('.btn-manual').classList.toggle('active', mode === 'manual');
            document.querySelector('.btn-auto').classList.toggle('active', mode === 'auto');
            resetJoystick();
          })
          .catch(error => console.log('Mode error:', error));
      }
      
      function toggleLight(light) {
        fetch('/lights?light=' + light)
          .then(() => {
            // Update button states
            document.querySelectorAll('.light-btn').forEach(btn => {
              btn.classList.remove('active', 'blinking');
            });
            
            if (light === 'off') {
              // All lights off
            } else if (light === 'hazard') {
              document.querySelector('.btn-hazard').classList.add('active', 'blinking');
            } else if (light === 'left') {
              document.querySelector('.btn-left-indicator').classList.add('active', 'blinking');
            } else if (light === 'right') {
              document.querySelector('.btn-right-indicator').classList.add('active', 'blinking');
            } else {
              document.querySelector('.btn-' + light).classList.add('active');
            }
          })
          .catch(error => console.log('Light error:', error));
      }
      
      function updateStatus() {
        fetch('/distance')
          .then(response => response.text())
          .then(distance => {
            document.getElementById('distance').textContent = distance;
            let gaugeWidth = Math.min((distance / 200) * 100, 100);
            document.getElementById('distanceGauge').style.width = gaugeWidth + '%';
          })
          .catch(error => {
            console.log('Status update error:', error);
            isConnected = false;
            document.getElementById('connectionStatus').textContent = 'DISCONNECTED';
            document.getElementById('connectionDot').className = 'status-dot disconnected';
          });
      }
      
      // Update status every second
      setInterval(updateStatus, 1000);
      updateStatus();
      
      // Prevent default behaviors
      document.addEventListener('touchmove', (e) => {
        if (e.target === joystickArea || e.target === joystickHandle) {
          e.preventDefault();
        }
      }, { passive: false });
      
      document.addEventListener('contextmenu', (e) => e.preventDefault());
    </script>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

// Web Handlers
void handleControl() {
  if (server.hasArg("cmd")) {
    String command = server.arg("cmd");
    currentDirection = command;
    
    if (command == "forward") {
      moveForward();
    } else if (command == "backward") {
      moveBackward();
    } else if (command == "left") {
      turnLeft();
    } else if (command == "right") {
      turnRight();
    } else if (command == "stop") {
      stopMotors();
    }
    
    server.send(200, "text/plain", "OK: " + command);
  }
}

void handleStop() {
  stopMotors();
  stopIndicators();
  server.send(200, "text/plain", "Stopped");
}

void handleMode() {
  if (server.hasArg("m")) {
    String mode = server.arg("m");
    autoMode = (mode == "auto");
    
    if (autoMode) {
      Serial.println("🤖 AUTONOMOUS MODE ACTIVATED");
    } else {
      Serial.println("🎮 MANUAL MODE ACTIVATED");
      stopMotors();
    }
    
    server.send(200, "text/plain", "Mode: " + mode);
  }
}

void handleServoControl() {
  if (server.hasArg("angle")) {
    int angle = server.arg("angle").toInt();
    moveServo(angle);
    server.send(200, "text/plain", "Servo: " + String(angle));
  }
}

void handleSpeedControl() {
  if (server.hasArg("value")) {
    int speed = server.arg("value").toInt();
    setSpeed(speed);
    server.send(200, "text/plain", String(carSpeed));
  }
}

void handleLightsControl() {
  if (server.hasArg("light")) {
    String light = server.arg("light");
    
    if (light == "headlight") {
      headlightsOn = !headlightsOn;
      // If headlights are turned off, also turn off tail lights
      if (!headlightsOn) {
        taillightsOn = false;
      }
    } else if (light == "taillight") {
      taillightsOn = !taillightsOn;
    } else if (light == "left") {
      leftIndicatorOn = !leftIndicatorOn;
      rightIndicatorOn = false;
      hazardsOn = false;
    } else if (light == "right") {
      rightIndicatorOn = !rightIndicatorOn;
      leftIndicatorOn = false;
      hazardsOn = false;
    } else if (light == "hazard") {
      hazardsOn = !hazardsOn;
      leftIndicatorOn = false;
      rightIndicatorOn = false;
    } else if (light == "off") {
      headlightsOn = false;
      taillightsOn = false;
      leftIndicatorOn = false;
      rightIndicatorOn = false;
      hazardsOn = false;
    }
    
    updateLights();
    server.send(200, "text/plain", "Light: " + light);
  }
}

void handleDistance() {
  float dist = getDistance();
  server.send(200, "text/plain", String(dist));
}