#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFiManager.h>
#include <driver/i2s.h>

#define I2S_PORT I2S_NUM_0

// Recommended safe GPIOs on ESP32-C3 Super Mini
static const int PIN_I2S_SCK = 3;   // INMP441 SCK/BCLK
static const int PIN_I2S_WS  = 1;   // INMP441 WS/LRCLK
static const int PIN_I2S_SD  = 0;   // INMP441 SD/DOUT
static const int PIN_LED     = 8;   // onboard LED, optional

static const int SAMPLE_RATE = 16000;
static const int BITS_PER_SAMPLE = 32;
static const int BUFFER_SAMPLES = 256;
static const int WS_PORT = 81;

WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(WS_PORT);

const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>ESP32-C3 Mic Stream</title>
  <style>
    body { font-family: system-ui, sans-serif; margin: 0; padding: 1rem; background: #111; color: #eee; }
    .card { max-width: 760px; margin: 0 auto; background: #1b1b1b; border: 1px solid #333; border-radius: 12px; padding: 1rem; }
    code { background: #222; padding: .15rem .35rem; border-radius: 6px; }
    button { padding: .8rem 1rem; border: 0; border-radius: 10px; background: #0a7; color: white; font-weight: 700; cursor: pointer; }
    button.stop { background: #933; }
    .row { display: flex; gap: .75rem; flex-wrap: wrap; align-items: center; }
    #log { white-space: pre-wrap; font-family: ui-monospace, monospace; background: #0c0c0c; padding: 1rem; border-radius: 10px; min-height: 10rem; }
    .small { color: #bbb; font-size: .95rem; }
  </style>
</head>
<body>
  <div class="card">
    <h1>ESP32-C3 INMP441 Audio</h1>
    <p class="small">Press start, allow audio playback, and the browser will play mono PCM streamed over WebSocket.</p>
    <div class="row">
      <button id="startBtn">Start audio</button>
      <button id="stopBtn" class="stop">Stop audio</button>
      <span id="state">Idle</span>
    </div>
    <p class="small">HTTP: <code>/</code> &nbsp; WebSocket: <code>:81</code> &nbsp; Format: <code>16 kHz mono PCM16</code></p>
    <div id="log"></div>
  </div>
<script>
let ws, audioCtx, nextTime = 0;
const logEl = document.getElementById('log');
const stateEl = document.getElementById('state');
function log(msg){ logEl.textContent += msg + "\n"; logEl.scrollTop = logEl.scrollHeight; }
function pcm16ToFloat32(buffer){
  const view = new DataView(buffer);
  const len = buffer.byteLength / 2;
  const out = new Float32Array(len);
  for(let i=0;i<len;i++) out[i] = Math.max(-1, view.getInt16(i*2, true) / 32768);
  return out;
}
async function startAudio(){
  if(!audioCtx) audioCtx = new (window.AudioContext || window.webkitAudioContext)({sampleRate:16000});
  await audioCtx.resume();
  if(ws && ws.readyState === 1) return;
  const proto = location.protocol === 'https:' ? 'wss://' : 'ws://';
  ws = new WebSocket(proto + location.hostname + ':81/');
  ws.binaryType = 'arraybuffer';
  ws.onopen = () => { stateEl.textContent = 'Streaming'; log('WebSocket connected'); nextTime = audioCtx.currentTime + 0.1; ws.send('start'); };
  ws.onclose = () => { stateEl.textContent = 'Closed'; log('WebSocket closed'); };
  ws.onerror = () => { stateEl.textContent = 'Error'; log('WebSocket error'); };
  ws.onmessage = (ev) => {
    if(typeof ev.data === 'string'){ log(ev.data); return; }
    const samples = pcm16ToFloat32(ev.data);
    const audioBuffer = audioCtx.createBuffer(1, samples.length, 16000);
    audioBuffer.copyToChannel(samples, 0);
    const src = audioCtx.createBufferSource();
    src.buffer = audioBuffer;
    src.connect(audioCtx.destination);
    if(nextTime < audioCtx.currentTime) nextTime = audioCtx.currentTime + 0.02;
    src.start(nextTime);
    nextTime += audioBuffer.duration;
  };
}
function stopAudio(){
  if(ws && ws.readyState === 1) ws.send('stop');
  if(ws) ws.close();
  stateEl.textContent = 'Stopped';
  log('Stopped');
}
document.getElementById('startBtn').onclick = startAudio;
document.getElementById('stopBtn').onclick = stopAudio;
log('Ready');
</script>
</body>
</html>
)HTML";

bool streamEnabled = false;
uint32_t lastBroadcast = 0;

void setupI2S() {
  i2s_config_t i2s_config = {};
  i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  i2s_config.sample_rate = SAMPLE_RATE;
  i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  i2s_config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  i2s_config.intr_alloc_flags = 0;
  i2s_config.dma_buf_count = 6;
  i2s_config.dma_buf_len = BUFFER_SAMPLES;
  i2s_config.use_apll = false;
  i2s_config.tx_desc_auto_clear = false;
  i2s_config.fixed_mclk = 0;

  i2s_pin_config_t pin_config = {};
  pin_config.bck_io_num = PIN_I2S_SCK;
  pin_config.ws_io_num = PIN_I2S_WS;
  pin_config.data_out_num = I2S_PIN_NO_CHANGE;
  pin_config.data_in_num = PIN_I2S_SD;

  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
  i2s_zero_dma_buffer(I2S_PORT);
  i2s_start(I2S_PORT);
}

void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleStatus() {
  String json = "{";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"ssid\":\"" + WiFi.SSID() + "\",";
  json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  json += "\"clients\":" + String(webSocket.connectedClients()) + ",";
  json += "\"streaming\":" + String(streamEnabled ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void onWsEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch(type) {
    case WStype_CONNECTED:
      webSocket.sendTXT(num, "connected");
      break;
    case WStype_TEXT: {
      String msg = String((char*)payload).substring(0, length);
      msg.trim();
      if (msg == "start") {
        streamEnabled = true;
        webSocket.sendTXT(num, "stream start requested");
      } else if (msg == "stop") {
        streamEnabled = false;
        webSocket.sendTXT(num, "stream stopped");
      }
      break;
    }
    case WStype_DISCONNECTED:
      if (webSocket.connectedClients() == 0) streamEnabled = false;
      break;
    default:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  Serial.println();
  Serial.println("ESP32-C3 + INMP441 web audio streamer");
  Serial.println("Pin map:");
  Serial.printf("  INMP441 SCK -> GPIO%d\n", PIN_I2S_SCK);
  Serial.printf("  INMP441 WS  -> GPIO%d\n", PIN_I2S_WS);
  Serial.printf("  INMP441 SD  -> GPIO%d\n", PIN_I2S_SD);
  Serial.println("  INMP441 L/R -> GND for LEFT channel (matches sketch)");
  Serial.println("  INMP441 VDD/VOD -> 3V3");
  Serial.println("  INMP441 GND -> GND");

  setupI2S();

  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  bool ok = wm.autoConnect("ESP32C3-MicSetup", "configureme");
  if (!ok) {
    Serial.println("WiFi not configured, rebooting...");
    delay(3000);
    ESP.restart();
  }

  Serial.print("Connected. IP: ");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/status", handleStatus);
  server.begin();

  webSocket.begin();
  webSocket.onEvent(onWsEvent);

  digitalWrite(PIN_LED, HIGH);
}

void loop() {
  server.handleClient();
  webSocket.loop();

  if (!streamEnabled || webSocket.connectedClients() == 0) {
    delay(2);
    return;
  }

  static int32_t i2sRaw[BUFFER_SAMPLES];
  static int16_t pcm16[BUFFER_SAMPLES];
  size_t bytesRead = 0;

  esp_err_t res = i2s_read(I2S_PORT, (void*)i2sRaw, sizeof(i2sRaw), &bytesRead, portMAX_DELAY);
  if (res != ESP_OK || bytesRead == 0) {
    return;
  }

  size_t samplesRead = bytesRead / sizeof(int32_t);
  for (size_t i = 0; i < samplesRead; i++) {
    int32_t v = i2sRaw[i] >> 14;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    pcm16[i] = (int16_t)v;
  }

  webSocket.broadcastBIN((uint8_t*)pcm16, samplesRead * sizeof(int16_t));

  uint32_t now = millis();
  if (now - lastBroadcast > 1000) {
    lastBroadcast = now;
    digitalWrite(PIN_LED, !digitalRead(PIN_LED));
  }
}
