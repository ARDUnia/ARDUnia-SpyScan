/*
 * ARDUnia SpyScan 1.3.0
 * Arduino Nano ATmega328P (16 MHz, 5 V), SSD1306 128x64 I2C
 * Magnetic field detector, two-stage LM358 amplifier, nominal gain 47.
 * A0 = amplifier output (about VCC/2 DC), A1 = B10K wiper
 * D7 = red LED, D8 = green LED, D9 = passive piezo via 1k
 * D4 = normally-open pushbutton to GND, internal INPUT_PULLUP.
 * Click: SCAN -> LOCATE -> ULTRA -> AC50 -> SCAN.
 * Double-click: lock/unlock fresh measured frequency (enters LOCATE).
 * Hold 2..5 s then release: recalibrate; hold >=5 s: reset to SCAN + calibrate.
 * OLED SDA=A4, SCL=A5; automatically tries 0x3C and 0x3D.
 *
 * Compact build: built-in SSD1306 driver for AVR hardware TWI (A4/A5).
 * No Wire, Adafruit GFX or Adafruit SSD1306 libraries are required.
 * A single static 1024-byte buffer serves both display and FFT; its
 * RAM usage is visible in the compiler report rather than hidden in malloc.
 * Intended target: classic ATmega328P architecture (Uno / Nano, 16 MHz).
 * This measures relative LF magnetic activity, not RF, calibrated uT,
 * or the identity of an electronic device. Frequency is an approximate dominant sampled spectral peak (20-1000 Hz).
 * Approximate range 20-1000 Hz (2 Hz endpoint tolerance).
 * Not a certified frequency meter; analog aliasing remains possible.
 * HZ is approximate, PCT = local peak energy share, M50/M100 = estimated
 * components near 50/100 Hz, SPEC = signal class, POT = ADC pot reading.
 * LIMIT is a conservative LM358 headroom flag, NOT a confirmed clip.
 * LOCATE tracks the power of the locked frequency band, not bearing.
 * ULTRA: 68 signed byte spectral groups, averaging calibrated band RMS
 * excess across 6 windows. AC50: narrow 45..55 Hz magnetic-field filter,
 * with 3-window confirmation. AC50 is NOT a non-contact voltage tester
 * and must never be used to verify a circuit is safe or de-energized.
 * Weak-tone detection uses a calibration spectral envelope and repeat
 * confirmation. All readings are relative, not device identification.
 * Firmware parameters need validation on the actual prototype.
 */
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include <avr/pgmspace.h>
#include <avr/io.h>
#include <util/twi.h>

const uint8_t PIN_SIGNAL = A0;
const uint8_t PIN_SENS   = A1;
const uint8_t PIN_BUTTON = 4;
const uint8_t PIN_RED    = 7;
const uint8_t PIN_GREEN  = 8;
const uint8_t PIN_BUZZER = 9;

const bool BUZZER_ENABLED = true;
const bool REVERSE_SENS = false;  // set true if clockwise reduces sensitivity
const bool SERIAL_DEBUG = true;
const uint16_t BEEP_HZ = 3200;    // tune to passive piezo resonance if needed
const uint8_t BEEP_DURATION_MS = 80;  // longer, more audible alert; no voltage boost
const uint8_t BEEP_SETTLE_MS = 20;
const uint16_t SAMPLE_US = 250;   // target 4000 samples/s
const uint16_t SAMPLE_N = 1280;   // about 320 ms/window
const uint8_t CAL_WINDOWS = 10;   // about 3.2 s, plus display time
const uint16_t FFT_N = 512;           // 128 ms at 4 kHz; bin width 7.8125 Hz
const uint16_t FFT_BYTES = FFT_N * 2;  // borrow SSD1306's 1024-byte framebuffer
const uint16_t FFT_START = (SAMPLE_N - FFT_N) / 2;
const uint8_t ALARM_ON_WINDOWS = 2;
const uint8_t ALARM_OFF_WINDOWS = 2;
const uint8_t STARTUP_GUARD_WINDOWS = 2;
const float SPECTRAL_MIN_SHARE = 0.32f;  // 3-bin fraction of sampled AC power
const uint16_t PROFILE_LAST = 136; // bins 1..136 cover search band at permitted Fs
const uint8_t PROFILE_SCALE = 8;   // calibrated 3-bin RMS in eighths of ADC count
const float FFT_POWER_TO_RMS2 = 768.0f; // 512-point Hann, input x32, FFT /256
const uint8_t WEAK_CONFIRM = 3;
const uint8_t ULTRA_WINDOWS = 6;
const uint8_t ULTRA_CONFIRM = 2;
const uint8_t AC_CONFIRM = 3;
const uint8_t ULTRA_GROUPS = PROFILE_LAST/2;
const uint8_t ULTRA_SCALE = 16;
const uint8_t MODE_SCAN=0,MODE_LOCATE=1,MODE_ULTRA=2,MODE_AC50=3;
const float WEAK_MIN_SHARE = 0.20f;
const uint16_t DEBOUNCE_MS = 25;
const uint16_t DOUBLE_MS = 450;
const uint16_t RECAL_MS = 2000;
const uint16_t RESET_MS = 5000;
const uint16_t LOCK_FRESH_MS = 2500;
const float MAINS_MIN_SHARE = 0.16f;     // approximate 50/100 Hz components
const float MIN_MARGIN = 1.2f;   // ADC RMS counts above background at 100%
const float MAX_MARGIN = 28.0f;  // ADC RMS counts above background at 0%
const float FULL_SCALE_RMS = 100.0f; // relative UI scale, not physical units
const uint16_t DC_LOW = 350;     // diagnostic warning limits, not calibration
const uint16_t DC_HIGH = 650;
const uint16_t OUTPUT_LOW = 12;
const uint16_t OUTPUT_HIGH = 650;  // conservative warning, LM358 is not rail-to-rail

bool oledOK = false;
uint8_t oledAddress = 0;
static uint8_t fftBuf[FFT_BYTES]; // 1024 bytes, shared by FFT and OLED
const bool fftAvailable = true;
// Reuse roughly the same RAM as the old waveform array for the calibrated
// spectral noise envelope. No full-size spectral averaging buffers.
uint8_t noiseBin[PROFILE_LAST+1];
uint8_t profileWindows = 0;
uint8_t mode=MODE_SCAN;
// Only 68 bytes of persistent spectral history, not a second FFT.
int8_t ultraAverage[ULTRA_GROUPS];
uint8_t ultraWindows=0,ultraHits=0,ultraLastGroup=255;
uint8_t acHits=0;
float acAverage=0.0f;
float lockHz = 0.0f;
float lastGoodHz = 0.0f;
uint32_t lastGoodMs = 0;
float trackHz = 0.0f, trackRms = 0.0f;
uint8_t trackCount = 0;
bool btnRaw = HIGH, btnStable = HIGH, btnIgnoreRelease = false;
bool clickPending = false, secondPress = false, buttonEnabled = false;
uint32_t btnEdgeMs = 0, btnDownMs = 0, clickMs = 0;
uint8_t buttonCommand = 0; // 1 click, 2 double, 3 recalibrate, 4 reset
uint8_t notice = 0;       // 1 no valid frequency, 2 locked, 3 unlocked, 4 mode
uint32_t noticeMs = 0;
int16_t dcCenter = 512;
float noiseFloor = 0;
uint16_t potSmoothed = 0;
uint8_t peakPercent = 0;
bool alarmOn = false;
uint8_t quietWindows = 0;
uint8_t activeWindows = 0;
uint8_t startupGuard = STARTUP_GUARD_WINDOWS;
uint32_t lastBeepMs = 0;
bool beepStarted = false;

struct Reading {
  float rms, mean, hz, sampleRate;
  float spectralShare;
  float candidateHz, bandRms, bandNoise, harmonicHz;
  float lockMeasuredHz, lockRms, lockNoise;
  float ultraScore;
  uint8_t ultraGroup, targetPct;
  bool candidate, weakStable, lockValid, guarded, ultraConfirmed, acConfirmed;
  uint8_t mainsMask, candidatePct;
  bool spectrumRan, outOfBand;
  uint16_t lo, hi, late;
  bool freqValid, dcFault, nearLimit, timingFault;
};

// Explicit prototypes keep the Arduino sketch preprocessor from inserting
// declarations before the Reading type.
static Reading acquire(bool captureSpectrum, bool learning = false);
static void analyzeSpectrum(Reading &r, bool learning);
static void trackSpectrum(Reading &r, uint8_t sens);
static void ultraSpectrum(Reading &r,float total);
static void readTarget(Reading &r,float target,float tolerance,float total);
static void updateAlarm(const Reading &r, uint8_t sens);
static void drawDisplay(const Reading &r, uint8_t sens, uint8_t level);
static void serialReport(const Reading &r, uint8_t sens, uint8_t level);
static void alertSound(const Reading &r, uint8_t level);

static uint8_t clampPercent(float v) {
  if (v <= 0.0f) return 0;
  if (v >= 100.0f) return 100;
  return (uint8_t)(v + 0.5f);
}

static uint16_t readPotRaw() {
  // Throw away one ADC conversion after switching channels.
  (void)analogRead(PIN_SENS);
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 8; ++i) sum += analogRead(PIN_SENS);
  return (uint16_t)((sum + 4UL) / 8UL);
}

static uint8_t sensitivityPercent(uint16_t raw) {
  if (REVERSE_SENS) raw = 1023 - raw;
  return (uint8_t)((100UL * raw + 511UL) / 1023UL);
}

static float detectionMargin(uint8_t sens) {
  float x = 1.0f - sens * 0.01f;
  return MIN_MARGIN + (MAX_MARGIN - MIN_MARGIN) * x * x;
}

// Linear segments approximate the old logarithmic scale without linking
// the logf implementation. Endpoint levels and monotonicity are preserved.
static const uint8_t scaleX[] PROGMEM={0,1,2,4,8,16,32,64,100};
static const uint8_t scaleY[] PROGMEM={0,10,18,28,41,56,72,89,100};
static uint8_t signalPercent(float rms,float baseline) {
  float above=rms-baseline;
  if(above<=0.0f) return 0;
  if(above>=FULL_SCALE_RMS) return 100;
  for(uint8_t i=1;i<sizeof(scaleX);++i) {
    uint8_t hi=pgm_read_byte(scaleX+i);
    if(above<=hi) {
      uint8_t lo=pgm_read_byte(scaleX+i-1);
      uint8_t v0=pgm_read_byte(scaleY+i-1),v1=pgm_read_byte(scaleY+i);
      return (uint8_t)(v0+(above-lo)*(v1-v0)/(hi-lo)+0.5f);
    }
  }
  return 100;
}

// Polling does not change LEDs, sound, mode or screen during ADC sampling.
static void initButton() {
  btnRaw=btnStable=digitalRead(PIN_BUTTON);
  btnEdgeMs=btnDownMs=millis();
  btnIgnoreRelease=btnStable==LOW;
  clickPending=secondPress=false;
  buttonCommand=0;
  buttonEnabled=true;
}

static void pollButton() {
  if (!buttonEnabled) return;
  uint32_t now=millis();
  bool raw=digitalRead(PIN_BUTTON);
  if (raw!=btnRaw) { btnRaw=raw; btnEdgeMs=now; }
  // Resolve a first click only when a second press has not begun.
  if (clickPending && btnStable==HIGH && btnRaw==HIGH &&
      (uint32_t)(now-clickMs)>=DOUBLE_MS) {
    clickPending=false;
    if (!buttonCommand) buttonCommand=1;
  }
  if (btnStable==btnRaw || (uint32_t)(now-btnEdgeMs)<DEBOUNCE_MS) return;
  btnStable=btnRaw;
  if (btnStable==LOW) {
    btnDownMs=btnEdgeMs;
    secondPress=clickPending && (uint32_t)(btnEdgeMs-clickMs)<DOUBLE_MS;
    // A very late click is a new first click.
    if (clickPending && !secondPress) {
      clickPending=false;
      if (!buttonCommand) buttonCommand=1;
    }
  } else {
    if (btnIgnoreRelease) { btnIgnoreRelease=false; return; }
    uint32_t held=btnEdgeMs-btnDownMs;
    if (held>=RESET_MS) { buttonCommand=4; clickPending=false; }
    else if (held>=RECAL_MS) { buttonCommand=3; clickPending=false; }
    else if (secondPress) { buttonCommand=2; clickPending=false; }
    else { clickPending=true; clickMs=now; }
    secondPress=false;
  }
}

static void buttonDelay(uint16_t duration) {
  uint32_t start=millis();
  while ((uint32_t)(millis()-start)<duration) {
    pollButton();
    delay(2);
  }
  pollButton();
}

static float maxf(float a,float b) { return a>b ? a:b; }
static float spectralMargin(uint8_t sens) {
  // At high sensitivity, require a narrow band to rise about 0.65 RMS
  // counts above its calibrated envelope. The pot controls both alarms.
  return 0.65f + 0.45f*(detectionMargin(sens)-MIN_MARGIN);
}
static float ultraMargin(uint8_t sens) {
  return 0.25f+0.35f*(detectionMargin(sens)-MIN_MARGIN);
}
static float acMargin(uint8_t sens) {
  return 0.35f+0.45f*(detectionMargin(sens)-MIN_MARGIN);
}
static bool lockedMode() { return mode==MODE_LOCATE && lockHz>0.0f; }
static bool filteredMode() { return lockedMode() || mode==MODE_AC50; }
static const __FlashStringHelper* modeName() {
  switch(mode) {
    case MODE_LOCATE: return F("LOCATE");
    case MODE_ULTRA: return F("ULTRA");
    case MODE_AC50: return F("AC50");
    default: return F("SCAN");
  }
}

static float frequencyTolerance(float hz) {
  return maxf(12.0f,0.025f*hz);
}

// AVR hardware TWI driver, single-master, write-only SSD1306.
// Bounded waits keep the detector running if the display is disconnected.
// No Wire RX/TX buffers or additional OLED heap allocation.
const uint8_t SSD1306_WHITE=1;
static void twiInit() {
  pinMode(A4,INPUT_PULLUP);
  pinMode(A5,INPUT_PULLUP);
  TWCR=0;
  TWSR=0; // prescaler 1
  TWBR=(uint8_t)((F_CPU/400000UL-16UL)/2UL);
  TWCR=_BV(TWEN);
}
static bool twiWait() {
  uint32_t t=micros();
  while(!(TWCR&_BV(TWINT))) {
    if((uint32_t)(micros()-t)>2500UL) {
      TWCR=0; TWCR=_BV(TWEN);
      return false;
    }
  }
  return true;
}
static bool twiStop() {
  TWCR=_BV(TWINT)|_BV(TWEN)|_BV(TWSTO);
  uint32_t t=micros();
  while(TWCR&_BV(TWSTO)) {
    if((uint32_t)(micros()-t)>2500UL) {
      TWCR=0; TWCR=_BV(TWEN);
      return false;
    }
  }
  return true;
}
static bool twiStart(uint8_t addr) {
  TWCR=_BV(TWINT)|_BV(TWSTA)|_BV(TWEN);
  if(!twiWait()) return false;
  uint8_t state=TW_STATUS;
  if(state!=TW_START && state!=TW_REP_START) return false;
  TWDR=(uint8_t)(addr<<1);
  TWCR=_BV(TWINT)|_BV(TWEN);
  return twiWait() && TW_STATUS==TW_MT_SLA_ACK;
}
static bool twiWrite(uint8_t b) {
  TWDR=b;
  TWCR=_BV(TWINT)|_BV(TWEN);
  return twiWait() && TW_STATUS==TW_MT_DATA_ACK;
}
static bool pingOLED(uint8_t addr) {
  bool ok=twiStart(addr);
  return twiStop() && ok;
}

// Controller init: horizontal addressing, internal charge pump, 128x64.
static const uint8_t oledInitCmd[] PROGMEM = {
  0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
  0x20,0x00,0xA1,0xC8,0xDA,0x12,0x81,0xCF,0xD9,0xF1,
  0xDB,0x40,0xA4,0xA6,0x2E,0xAF
};
static const uint8_t oledWindowCmd[] PROGMEM = {
  0x21,0x00,0x7F,0x22,0x00,0x07
};
static bool oledCommands(uint8_t addr,const uint8_t *cmd,uint8_t n) {
  bool ok=twiStart(addr) && twiWrite(0x00);
  for(uint8_t i=0;i<n && ok;++i) ok=twiWrite(pgm_read_byte(cmd+i));
  bool stopped=twiStop();
  return ok && stopped;
}

static const uint8_t font5x7[59][5] PROGMEM = {
  {0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
  {0x00, 0x00, 0x5F, 0x00, 0x00}, // '!'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '"'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '#'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '$'
  {0x43, 0x33, 0x08, 0x66, 0x61}, // '%'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '&'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // "'"
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '('
  {0x00, 0x00, 0x00, 0x00, 0x00}, // ')'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '*'
  {0x08, 0x08, 0x3E, 0x08, 0x08}, // '+'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // ','
  {0x08, 0x08, 0x08, 0x08, 0x08}, // '-'
  {0x00, 0x00, 0x60, 0x60, 0x00}, // '.'
  {0x60, 0x10, 0x08, 0x04, 0x03}, // '/'
  {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'
  {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'
  {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'
  {0x41, 0x49, 0x49, 0x49, 0x36}, // '3'
  {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'
  {0x4F, 0x49, 0x49, 0x49, 0x31}, // '5'
  {0x3E, 0x49, 0x49, 0x49, 0x30}, // '6'
  {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'
  {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'
  {0x06, 0x49, 0x49, 0x49, 0x3E}, // '9'
  {0x00, 0x00, 0x36, 0x36, 0x00}, // ':'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // ';'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '<'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '='
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '>'
  {0x02, 0x01, 0x51, 0x09, 0x06}, // '?'
  {0x00, 0x00, 0x00, 0x00, 0x00}, // '@'
  {0x7E, 0x09, 0x09, 0x09, 0x7E}, // 'A'
  {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'
  {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'
  {0x7F, 0x41, 0x41, 0x41, 0x3E}, // 'D'
  {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'
  {0x7F, 0x09, 0x09, 0x09, 0x01}, // 'F'
  {0x3E, 0x41, 0x49, 0x49, 0x3A}, // 'G'
  {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'
  {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'
  {0x30, 0x40, 0x41, 0x3F, 0x01}, // 'J'
  {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'
  {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'
  {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 'M'
  {0x7F, 0x02, 0x04, 0x08, 0x7F}, // 'N'
  {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'
  {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'
  {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'
  {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'
  {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'
  {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'
  {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'
  {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'
  {0x7F, 0x20, 0x18, 0x20, 0x7F}, // 'W'
  {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'
  {0x03, 0x04, 0x78, 0x04, 0x03}, // 'Y'
  {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'
};

// Minimal text + bar renderer. Print's existing flash-string and numeric
// formatting functions are shared with Serial; only pixel storage is ours.
class CompactOLED : public Print {
  int16_t cx,cy;
  uint8_t scale,addr;
public:
  CompactOLED():cx(0),cy(0),scale(1),addr(0) {}
  bool begin(uint8_t address) {
    addr=address;
    if(!oledCommands(addr,oledInitCmd,sizeof(oledInitCmd))) return false;
    clearDisplay();
    return display();
  }
  void setCursor(int16_t x,int16_t y) { cx=x;cy=y; }
  void setTextSize(uint8_t z) { scale=z==2?2:1; }
  void clearDisplay() { memset(fftBuf,0,FFT_BYTES); }
  void pixel(int16_t x,int16_t y) {
    if(x>=0 && x<128 && y>=0 && y<64)
      fftBuf[(uint16_t)(y>>3)*128U+(uint16_t)x]|=(uint8_t)(1U<<(y&7));
  }
  void fillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t color) {
    if(!color) return;
    for(int16_t yy=y;yy<y+h;++yy)
      for(int16_t xx=x;xx<x+w;++xx) pixel(xx,yy);
  }
  void drawFastHLine(int16_t x,int16_t y,int16_t w,uint8_t color) {
    fillRect(x,y,w,1,color);
  }
  void drawFastVLine(int16_t x,int16_t y,int16_t h,uint8_t color) {
    fillRect(x,y,1,h,color);
  }
  void drawRect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t color) {
    if(w<1 || h<1) return;
    drawFastHLine(x,y,w,color); drawFastHLine(x,y+h-1,w,color);
    drawFastVLine(x,y,h,color); drawFastVLine(x+w-1,y,h,color);
  }
  using Print::write;
  virtual size_t write(uint8_t c) {
    if(c=='\r') return 1;
    if(c=='\n') { cx=0;cy+=8*scale;return 1; }
    if(c>='a' && c<='z') c-=32;
    if(c<32 || c>90) c='?';
    for(uint8_t col=0;col<5;++col) {
      uint8_t bits=pgm_read_byte(&font5x7[c-32][col]);
      for(uint8_t row=0;row<7;++row)
        if(bits&(1U<<row)) fillRect(cx+col*scale,cy+row*scale,scale,scale,1);
    }
    cx+=6*scale; // clip at right edge, never wrap
    return 1;
  }
  bool display() {
    if(!oledCommands(addr,oledWindowCmd,sizeof(oledWindowCmd))) return false;
    bool ok=twiStart(addr) && twiWrite(0x40);
    for(uint16_t i=0;i<FFT_BYTES && ok;++i) {
      ok=twiWrite(fftBuf[i]);
      if((i&31U)==0) pollButton();
    }
    bool stopped=twiStop();
    return ok && stopped;
  }
};
static CompactOLED oled;

static void initOLED() {
  twiInit();
  delay(50); // SSD1306 power-up settling
  if(pingOLED(0x3C)) oledAddress=0x3C;
  else if(pingOLED(0x3D)) oledAddress=0x3D;
  if(oledAddress) oledOK=oled.begin(oledAddress);
}

static void showCalibration(uint8_t progress) {
  if (!oledOK) return;
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setCursor(0, 0); oled.print(F("ARDUnia SpyScan"));
  oled.setCursor(0, 14); oled.print(F("v1.3.0  MAGNETIC"));
  oled.setCursor(0, 29); oled.print(F("Calibrating noise"));
  oled.drawRect(0, 41, 128, 10, SSD1306_WHITE);
  uint8_t w = (uint8_t)(126U * progress / 100U);
  if (w) oled.fillRect(1, 42, w, 8, SSD1306_WHITE);
  oled.setCursor(0, 55); oled.print(F("Stay away / still"));
  oled.display();
}

// The SSD1306 framebuffer is idle during acquisition and analysis. We
// borrow it as 512 little-endian 16-bit words, then drawDisplay() clears
// it before rendering. The spectral noise envelope is stored separately.
// The static shared buffer also supports serial-only operation. No large
// FFT arrays are allocated on the AVR stack.
static uint16_t getWord(uint16_t i) {
  uint16_t b = i * 2;
  return (uint16_t)fftBuf[b] | ((uint16_t)fftBuf[b + 1] << 8);
}
static void putWord(uint16_t i, uint16_t v) {
  uint16_t b = i * 2;
  fftBuf[b] = (uint8_t)v;
  fftBuf[b + 1] = (uint8_t)(v >> 8);
}

// Quarter-wave Q15 LUT in FLASH, not SRAM. Phase 512 = one full turn.
static const int16_t sineQuarter[129] PROGMEM = {
  0, 402, 804, 1206, 1608, 2009, 2410, 2811, 3212, 3612, 4011, 4410,
  4808, 5205, 5602, 5998, 6393, 6786, 7179, 7571, 7962, 8351, 8739, 9126,
  9512, 9896, 10278, 10659, 11039, 11417, 11793, 12167, 12539, 12910, 13279, 13645,
  14010, 14372, 14732, 15090, 15446, 15800, 16151, 16499, 16846, 17189, 17530, 17869,
  18204, 18537, 18868, 19195, 19519, 19841, 20159, 20475, 20787, 21096, 21403, 21705,
  22005, 22301, 22594, 22884, 23170, 23452, 23731, 24007, 24279, 24547, 24811, 25072,
  25329, 25582, 25832, 26077, 26319, 26556, 26790, 27019, 27245, 27466, 27683, 27896,
  28105, 28310, 28510, 28706, 28898, 29085, 29268, 29447, 29621, 29791, 29956, 30117,
  30273, 30424, 30571, 30714, 30852, 30985, 31113, 31237, 31356, 31470, 31580, 31685,
  31785, 31880, 31971, 32057, 32137, 32213, 32285, 32351, 32412, 32469, 32521, 32567,
  32609, 32646, 32678, 32705, 32728, 32745, 32757, 32765, 32767
};

static int16_t sinQ15(uint16_t phase) {
  phase &= 511;
  uint16_t index = phase & 127;
  if (phase & 128) index = 128 - index;
  int16_t v = (int16_t)pgm_read_word(&sineQuarter[index]);
  return (phase & 256) ? -v : v;
}
static int16_t cosQ15(uint16_t phase) {
  return sinQ15(phase + 128);
}
static int32_t q15Round(int32_t v) {
  return (v + 16384L) >> 15;
}

// A 512-point real FFT is computed using 256 complex samples (even and
// odd inputs). Each FFT stage scales by 1/2 to prevent overflow.
static void fftPackedReal() {
  int32_t sum = 0;
  for (uint16_t i=0; i<FFT_N; ++i) sum += getWord(i);
  const int16_t center = (int16_t)((sum + FFT_N/2) / FFT_N);
  for (uint16_t i=0; i<FFT_N; ++i) {
    if ((i&31)==0) pollButton();
    int32_t x = ((int32_t)getWord(i) - center) * 32L;
    // Periodic Hann window suppresses leakage from non-bin frequencies.
    int32_t w = (32767L - cosQ15(i)) / 2L;
    putWord(i, (uint16_t)(int16_t)q15Round(x * w));
  }

  const uint16_t m = FFT_N/2;
  for (uint16_t i=1,j=0; i<m; ++i) {
    uint16_t bit = m>>1;
    while (j & bit) { j ^= bit; bit >>= 1; }
    j ^= bit;
    if (i<j) {
      uint16_t re = getWord(2*i), im = getWord(2*i+1);
      putWord(2*i,getWord(2*j)); putWord(2*i+1,getWord(2*j+1));
      putWord(2*j,re); putWord(2*j+1,im);
    }
  }
  for (uint16_t len=2; len<=m; len <<= 1) {
    const uint16_t half = len/2, step = FFT_N/len;
    for (uint16_t j=0; j<half; ++j) {
      pollButton();
      int16_t c = cosQ15(j*step);
      int16_t si = -sinQ15(j*step);
      for (uint16_t i=j; i<m; i+=len) {
        uint16_t k=i+half;
        int32_t ar=(int16_t)getWord(2*i), ai=(int16_t)getWord(2*i+1);
        int32_t br=(int16_t)getWord(2*k), bi=(int16_t)getWord(2*k+1);
        int32_t tr=q15Round((int32_t)c*br-(int32_t)si*bi);
        int32_t ti=q15Round((int32_t)si*br+(int32_t)c*bi);
        putWord(2*i,   (uint16_t)(int16_t)((ar+tr)/2));
        putWord(2*i+1, (uint16_t)(int16_t)((ai+ti)/2));
        putWord(2*k,   (uint16_t)(int16_t)((ar-tr)/2));
        putWord(2*k+1, (uint16_t)(int16_t)((ai-ti)/2));
      }
    }
  }
}

// Recover real FFT power for bins 0..256 from the packed complex FFT.
// Bin power has arbitrary units; only ratios and peak locations are used.
static float binPower(uint16_t k) {
  if (k==0 || k==FFT_N/2) {
    int32_t a=(int16_t)getWord(0), b=(int16_t)getWord(1);
    float v=(float)(k==0 ? a+b : a-b);
    return v*v;
  }
  const uint16_t j=FFT_N/2-k;
  int32_t ar=(int16_t)getWord(2*k), ai=(int16_t)getWord(2*k+1);
  int32_t br=(int16_t)getWord(2*j), bi=(int16_t)getWord(2*j+1);
  int32_t er=(ar+br)/2, ei=(ai-bi)/2;
  int32_t orr=(ai+bi)/2, oi=(br-ar)/2;
  int16_t c=cosQ15(k), si=-sinQ15(k);
  float re=(float)(er+q15Round((int32_t)c*orr-(int32_t)si*oi));
  float im=(float)(ei+q15Round((int32_t)si*orr+(int32_t)c*oi));
  return re*re+im*im;
}

static float peakHz(uint16_t k, float fs) {
  float left=sqrtf(binPower(k-1)), mid=sqrtf(binPower(k)), right=sqrtf(binPower(k+1));
  float denom=left-2.0f*mid+right;
  float delta=denom < -0.001f ? 0.5f*(left-right)/denom : 0.0f;
  if (delta < -0.5f) delta=-0.5f;
  if (delta >  0.5f) delta= 0.5f;
  return (k+delta)*fs/FFT_N;
}

static float peakShare(uint16_t k, float total) {
  if (total<=0.0f || k==0 || k>=FFT_N/2) return 0.0f;
  // Nyquist has half the positive-frequency weighting of other bins.
  float p=binPower(k-1)+binPower(k)+binPower(k+1);
  if (k==1) p-=binPower(0);             // exclude DC
  if (k==FFT_N/2-1) p-=0.5f*binPower(FFT_N/2);
  return p/total;
}

static bool componentNear(float target, float fs, float total) {
  float fractional=target*FFT_N/fs;
  uint16_t k=(uint16_t)fractional;
  if (k<2 || k>=FFT_N/2-1) return false;
  if (binPower(k+1)>binPower(k)) ++k;
  float p=binPower(k);
  if (p<binPower(k-1) || p<binPower(k+1)) return false;
  return fabsf(peakHz(k,fs)-target)<=5.0f && peakShare(k,total)>=MAINS_MIN_SHARE;
}

static float bandPower(uint16_t k) {
  if(k<1 || k>=FFT_N/2) return 0;
  return (k==1?0.0f:binPower(k-1))+binPower(k)+
         (k==FFT_N/2-1?0.5f:1.0f)*binPower(k+1);
}
static float bandAmplitude(uint16_t k) {
  return sqrtf(bandPower(k)/FFT_POWER_TO_RMS2);
}
static float calibratedBand(uint16_t k) {
  if(k>PROFILE_LAST || profileWindows<6) return noiseFloor;
  return (float)noiseBin[k]/PROFILE_SCALE;
}
static bool profileUsable(uint16_t k) {
  return profileWindows>=6 && k<=PROFILE_LAST && noiseBin[k]<255;
}

// Find a local peak near a locked target; unlike global peak selection,
// unrelated strong frequencies cannot commandeer the lock.
static uint16_t localPeak(float target, float tolerance, float fs) {
  float binHz=fs/FFT_N;
  int16_t a=(int16_t)((target-tolerance)/binHz)-2;
  int16_t b=(int16_t)((target+tolerance)/binHz)+2;
  if(a<2) a=2;
  if(b>PROFILE_LAST) b=PROFILE_LAST;
  uint16_t best=0;
  float largest=0.0f;
  for(int16_t k=a;k<=b;++k) {
    float q=binPower(k);
    if(q<=largest || q<binPower(k-1) || q<binPower(k+1)) continue;
    float hz=peakHz(k,fs);
    if(hz<18.0f || hz>1002.0f || fabsf(hz-target)>tolerance) continue;
    best=k; largest=q;
  }
  return best;
}

// A common narrowband peak measurement used by LOCATE, AC50 and ULTRA.
// Thresholding is applied separately so that the sensitivity pot controls
// all modes. The result does not imply the identity of the source.
static void readPeak(Reading &r,uint16_t k,float total,float minExcess) {
  if(!k || !profileUsable(k)) return;
  r.lockMeasuredHz=peakHz(k,r.sampleRate);
  r.lockRms=bandAmplitude(k);
  r.lockNoise=calibratedBand(k);
  r.targetPct=clampPercent(100.0f*peakShare(k,total));
  float neighbors=(k>3?binPower(k-3):0.0f)+binPower(k+3);
  r.lockValid=bandPower(k)>2.0f*neighbors &&
              r.lockRms>r.lockNoise+minExcess;
}
static void readTarget(Reading &r,float target,float tolerance,float total) {
  readPeak(r,localPeak(target,tolerance,r.sampleRate),total,0.2f);
}

// Signed calibrated band RMS excess, quantized in 1/16 ADC-count units.
// Short, isolated peaks decay in a 6-window moving average. Signed
// values avoid rectifying broadband noise into apparent signal energy.
static int16_t excessQ(float rms,float baseline) {
  float v=(rms-baseline)*ULTRA_SCALE;
  if(v>127.0f) return 127;
  if(v<-127.0f) return -127;
  return (int16_t)(v>=0 ? v+0.5f:v-0.5f);
}

static void ultraSpectrum(Reading &r,float total) {
  if(profileWindows<6) return;
  if(ultraWindows<ULTRA_WINDOWS) ++ultraWindows;
  uint8_t n=ultraWindows;
  int16_t bestScore=-128;
  uint8_t bestGroup=255;
  // Each group covers two adjacent FFT bins (about 15.6 Hz at 4 kHz).
  // Sliding 3-bin sums avoid recalculating the entire spectrum.
  float p0=0.0f,p1=binPower(1);
  int16_t groupQ=-127;
  for(uint16_t k=1;k<=PROFILE_LAST;++k) {
    if((k&15)==0) pollButton();
    float p2=binPower(k+1);
    if(k&1) groupQ=-127;
    float hz=(float)k*r.sampleRate/FFT_N;
    if(k>=2 && hz>=15.0f && hz<=1007.0f && profileUsable(k)) {
      float a=sqrtf((p0+p1+p2)/FFT_POWER_TO_RMS2);
      int16_t q=excessQ(a,calibratedBand(k));
      if(q>groupQ) groupQ=q;
    }
    if((k&1)==0) {
      uint8_t g=(uint8_t)((k-1)/2);
      int16_t old=ultraAverage[g],delta=groupQ-old;
      // Exact running mean during warm-up, then an EMA with 1/6 weight.
      int16_t step=(delta>=0 ? (delta+n/2)/n : (delta-n/2)/n);
      // Ensure the fixed-point EMA can decay rather than stick a few
      // quantization units above its input forever.
      if(step==0 && delta!=0) step=delta>0?1:-1;
      int16_t avg=old+step;
      ultraAverage[g]=(int8_t)avg;
      if(avg>bestScore && groupQ>=-2) { bestScore=avg;bestGroup=g; }
    }
    p0=p1;p1=p2;
  }
  if(bestGroup==255 || bestScore<=0) return;
  r.ultraGroup=bestGroup;
  r.ultraScore=(float)bestScore/ULTRA_SCALE;
  float center=(2.0f*bestGroup+1.5f)*r.sampleRate/FFT_N;
  uint16_t k=localPeak(center,1.3f*r.sampleRate/FFT_N,r.sampleRate);
  // A real local peak must still be present in the current window.
  // This prevents a stored average alone from reporting an old source.
  readPeak(r,k,total,0.12f);
}

static void analyzeSpectrum(Reading &r, bool learning) {
  if(!fftAvailable || r.dcFault || r.nearLimit || r.timingFault ||
     r.sampleRate<3800.0f || r.sampleRate>4200.0f) return;
  int32_t sum=0;
  uint32_t sq=0;
  for(uint16_t i=0;i<FFT_N;++i) {
    int32_t d=(int32_t)getWord(i)-512;
    sum+=d; sq+=(uint32_t)(d*d);
  }
  float m=(float)sum/FFT_N;
  float var=(float)sq/FFT_N-m*m;
  fftPackedReal();
  if(learning) {
    // Conservative maximum observed 3-bin noise per frequency. Saturated
    // envelope entries are not used to activate the weak-tone detector.
    float p0=0.0f,p1=binPower(1);
    for(uint16_t k=1;k<=PROFILE_LAST;++k) {
      if((k&15)==0) pollButton();
      float p2=binPower(k+1);
      float a=sqrtf((p0+p1+p2)/FFT_POWER_TO_RMS2)*PROFILE_SCALE;
      uint8_t q=(a>=255.0f)?255:(uint8_t)(a+0.5f);
      if(q>noiseBin[k]) noiseBin[k]=q;
      p0=p1; p1=p2;
    }
    if(profileWindows<CAL_WINDOWS) ++profileWindows;
    return;
  }
  r.spectrumRan=true;
  float total=0.5f*binPower(FFT_N/2), largest=total;
  float inLargest=0.0f;
  uint16_t best=FFT_N/2,inBest=0;
  for(uint16_t k=1;k<FFT_N/2;++k) {
    if((k&15)==0) pollButton();
    float p=binPower(k);
    total+=p;
    if(p>largest) { largest=p; best=k; }
    float hz=(float)k*r.sampleRate/FFT_N;
    if(k>=2 && hz>=15.0f && hz<=1007.0f && p>inLargest) {
      inLargest=p; inBest=k;
    }
  }
  if(total<=0.0f) return;
  const bool strong=r.rms>noiseFloor+1.0f &&
                 var>(noiseFloor+0.6f)*(noiseFloor+0.6f);
  if(strong) {
    if(componentNear(50.0f,r.sampleRate,total)) r.mainsMask|=1;
    if(componentNear(100.0f,r.sampleRate,total)) r.mainsMask|=2;
  }
  r.spectralShare=best==FFT_N/2 ?
    (0.5f*binPower(FFT_N/2)+binPower(FFT_N/2-1))/total : peakShare(best,total);
  if(best>=2 && best<FFT_N/2) {
    float hz=peakHz(best,r.sampleRate);
    if(strong && hz>=18.0f && hz<=1002.0f && r.spectralShare>=SPECTRAL_MIN_SHARE) {
      r.hz=hz; r.freqValid=true;
    } else if(strong && (hz<18.0f || hz>1002.0f) && r.spectralShare>=SPECTRAL_MIN_SHARE) {
      r.outOfBand=true;
    }
  } else if(strong && r.spectralShare>=SPECTRAL_MIN_SHARE) r.outOfBand=true;

  // New: a persistent, narrow in-band peak can be recognized below the
  // broadband RMS alarm threshold, but only above its calibrated envelope.
  if(inBest>=2 && inBest<=PROFILE_LAST &&
     binPower(inBest)>=binPower(inBest-1) && binPower(inBest)>=binPower(inBest+1)) {
    const float hz=peakHz(inBest,r.sampleRate);
    const float share=peakShare(inBest,total);
    if(hz>=18.0f && hz<=1002.0f) {
      r.candidateHz=hz;
      r.candidatePct=clampPercent(share*100.0f);
      r.bandRms=bandAmplitude(inBest);
      r.bandNoise=calibratedBand(inBest);
      r.candidate=profileUsable(inBest) && share>=WEAK_MIN_SHARE;
      if(!r.freqValid && !r.outOfBand) r.spectralShare=share;
    }
  }
  // Harmonic indication is an observed related component, NOT proof
  // of the rotational speed or true switching frequency of the source.
  if(r.freqValid) {
    float relationPower=0;
    for(uint8_t rel=0;rel<2;++rel) {
      float target=rel==0?r.hz*2.0f:r.hz*0.5f;
      if(target<20.0f || target>1000.0f) continue;
      uint16_t h=localPeak(target,maxf(8.0f,0.02f*target),r.sampleRate);
      if(!h) continue;
      float power=bandPower(h);
      if(power>relationPower && power/total>=0.10f &&
         fabsf(peakHz(h,r.sampleRate)-r.hz)>16.0f &&
         bandAmplitude(h)>calibratedBand(h)+0.4f) {
        relationPower=power; r.harmonicHz=peakHz(h,r.sampleRate);
      }
    }
  }

  if(lockedMode()) readTarget(r,lockHz,frequencyTolerance(lockHz),total);
  else if(mode==MODE_AC50) {
    // Only 45..55 Hz is allowed to activate the AC50 mode.
    readTarget(r,50.0f,5.0f,total);
  } else if(mode==MODE_ULTRA) ultraSpectrum(r,total);
}

static Reading acquire(bool captureSpectrum, bool learning) {
  Reading r = {};
  r.lo=1023;
  (void)analogRead(PIN_SIGNAL);
  int16_t center=dcCenter;
  int32_t sumDelta=0;
  uint32_t sumSq=0,firstUs=0,lastUs=0,due=micros();

  for(uint16_t i=0;i<SAMPLE_N;++i) {
    while((int32_t)(micros()-due)<0) {}
    uint32_t now=micros();
    if(i==0) firstUs=now;
    lastUs=now;
    if((int32_t)(now-due)>40) ++r.late;
    if((int32_t)(now-due)>=SAMPLE_US) { r.timingFault=true; due=now; }
    due+=SAMPLE_US;
    uint16_t raw=(uint16_t)analogRead(PIN_SIGNAL);
    int16_t d=(int16_t)raw-center;
    sumDelta+=d;
    sumSq+=(uint32_t)((int32_t)d*d);
    if(raw<r.lo) r.lo=raw;
    if(raw>r.hi) r.hi=raw;
    if(captureSpectrum && fftAvailable && i>=FFT_START && i<FFT_START+FFT_N)
      putWord(i-FFT_START,raw);
    if((i&15)==0) pollButton();  // ~4 ms; no output changes here
  }
  float avg=(float)sumDelta/SAMPLE_N;
  float variance=(float)sumSq/SAMPLE_N-avg*avg;
  if(variance<0.0f) variance=0;
  r.rms=sqrtf(variance);
  r.mean=center+avg;
  uint32_t elapsed=lastUs-firstUs;
  r.sampleRate=elapsed ? (1000000.0f*(SAMPLE_N-1))/elapsed : 0.0f;
  if(r.late>SAMPLE_N/20) r.timingFault=true;
  r.dcFault=r.mean<DC_LOW || r.mean>DC_HIGH;
  r.nearLimit=r.lo<=OUTPUT_LOW || r.hi>=OUTPUT_HIGH;
  dcCenter=(int16_t)(r.mean+0.5f);
  if(captureSpectrum) analyzeSpectrum(r,learning);
  return r;
}

static void resetModeFilters() {
  memset(ultraAverage,0,sizeof(ultraAverage));
  ultraWindows=ultraHits=0; ultraLastGroup=255;
  acHits=0; acAverage=0.0f;
}

static void resetTracking() {
  resetModeFilters();
  trackCount=0; trackHz=trackRms=0.0f;
  alarmOn=false; activeWindows=quietWindows=0;
  beepStarted=false;
}

static void trackSpectrum(Reading &r,uint8_t sens) {
  if(r.guarded || r.dcFault || r.timingFault || r.nearLimit) {
    resetModeFilters();
    trackCount=0; trackHz=trackRms=0.0f;
    if(r.dcFault || r.timingFault || r.guarded) lastGoodHz=0.0f;
    return;
  }
  if(mode==MODE_AC50) {
    // General broadband frequencies cannot trigger or masquerade as
    // a 50 Hz measurement in this mode.
    r.freqValid=false; r.hz=0.0f; r.weakStable=false;
    r.harmonicHz=0; r.outOfBand=false; r.spectralShare=0;
    r.mainsMask &= 2;
    trackCount=0; trackHz=trackRms=0;
    if(r.lockValid) {
      float excess=r.lockRms-r.lockNoise;
      float threshold=acMargin(sens);
      float hold=acHits>=AC_CONFIRM?0.70f*threshold:threshold;
      if(excess>=hold) {
        acAverage=acHits?0.65f*acAverage+0.35f*excess:excess;
        if(acHits<255) ++acHits;
        if(acHits>=AC_CONFIRM && acAverage>=hold) {
          r.acConfirmed=true; r.freqValid=true;
          r.hz=r.lockMeasuredHz; r.mainsMask|=1;
        }
      } else { acHits=0; acAverage=0; }
      r.spectralShare=r.targetPct*0.01f;
    } else { acHits=0; acAverage=0; }
    if(r.freqValid) { lastGoodHz=r.hz;lastGoodMs=millis(); }
    else if((uint32_t)(millis()-lastGoodMs)>LOCK_FRESH_MS) lastGoodHz=0;
    return;
  }
    if(r.candidate && r.bandRms>=r.bandNoise+spectralMargin(sens)) {
    if(trackCount && fabsf(r.candidateHz-trackHz)<=frequencyTolerance(trackHz)) {
      if(trackCount<255) ++trackCount;
      trackHz=0.6f*trackHz+0.4f*r.candidateHz;
      trackRms=0.6f*trackRms+0.4f*r.bandRms;
    } else { trackCount=1; trackHz=r.candidateHz; trackRms=r.bandRms; }
    if(trackCount>=WEAK_CONFIRM && trackRms>=r.bandNoise+spectralMargin(sens)) {
      r.weakStable=true;
      if(!r.freqValid) {
        r.hz=trackHz; r.freqValid=true; r.outOfBand=false;
        r.spectralShare=r.candidatePct*0.01f;
      }
    }
  } else { trackCount=0; trackHz=trackRms=0.0f; }
  if(mode==MODE_ULTRA) {
    if(ultraWindows>=ULTRA_WINDOWS && r.lockValid &&
       r.ultraScore>=ultraMargin(sens)) {
      int16_t change=(int16_t)r.ultraGroup-(int16_t)ultraLastGroup;
      if(ultraHits && change>=-1 && change<=1) {
        if(ultraHits<255) ++ultraHits;
      } else ultraHits=1;
      ultraLastGroup=r.ultraGroup;
      if(ultraHits>=ULTRA_CONFIRM) {
        r.ultraConfirmed=true;
        if(!r.freqValid || fabsf(r.hz-r.lockMeasuredHz)>frequencyTolerance(r.hz))
          r.harmonicHz=0;
        r.hz=r.lockMeasuredHz; r.freqValid=true; r.outOfBand=false;
        r.spectralShare=0.01f*r.targetPct;
      }
    } else { ultraHits=0;ultraLastGroup=255; }
  }
    if(r.freqValid) {
    lastGoodHz=r.hz; lastGoodMs=millis();
  } else if((uint32_t)(millis()-lastGoodMs)>LOCK_FRESH_MS) lastGoodHz=0;
}

static void calibrate() {
  buttonEnabled=false;
  resetTracking();
  lockHz=lastGoodHz=0.0f;
  peakPercent=0;
  notice=0;
  profileWindows=0;
  memset(noiseBin,0,sizeof(noiseBin));
  digitalWrite(PIN_RED, LOW);
  digitalWrite(PIN_GREEN, HIGH); // Match normal scan current during calibration.
  noTone(PIN_BUZZER);
  digitalWrite(PIN_BUZZER, LOW);
  showCalibration(0);
  delay(250);
  (void)analogRead(PIN_SIGNAL);
  int32_t initial = 0;
  for (uint8_t i=0; i<64; ++i) initial += analogRead(PIN_SIGNAL);
  dcCenter = (int16_t)((initial + 32) / 64);

  float readings[CAL_WINDOWS];
  (void)acquire(false); // discard settling window
  for (uint8_t i = 0; i < CAL_WINDOWS; ++i) {
    Reading r = acquire(true,true);
    readings[i] = r.rms;
    showCalibration((uint8_t)(100U * (i+1) / CAL_WINDOWS));
    delay(25); // let OLED current and analog reference settle
  }
  // Median is less affected by an occasional transient during startup.
  for (uint8_t i=1; i<CAL_WINDOWS; ++i) {
    float v = readings[i];
    int8_t j = (int8_t)i-1;
    while (j>=0 && readings[j]>v) { readings[j+1]=readings[j]; --j; }
    readings[j+1]=v;
  }
  noiseFloor = (readings[CAL_WINDOWS/2-1] + readings[CAL_WINDOWS/2]) * 0.5f;
  potSmoothed = readPotRaw();
  if (SERIAL_DEBUG) {
    Serial.print(F("CAL noise_rms_adc=")); Serial.println(noiseFloor, 3);
    Serial.print(F("CAL dc_adc=")); Serial.println(dcCenter);
    Serial.print(F("CAL spectrum_windows=")); Serial.println(profileWindows);
    Serial.flush();
  }
  digitalWrite(PIN_GREEN, HIGH);
  startupGuard = STARTUP_GUARD_WINDOWS;
  initButton();
}

static void updateAlarm(const Reading &r,uint8_t sens) {
  float margin=detectionMargin(sens);
  if(r.dcFault) {
    resetTracking();
    digitalWrite(PIN_RED,HIGH); digitalWrite(PIN_GREEN,HIGH);
    return;
  }
  bool on=false,off=true;
  if(!r.guarded && !r.timingFault) {
    if(filteredMode()) {
      // Overload is shown explicitly: do not claim the target is present.
      if(!r.nearLimit && r.lockValid) {
        float excess=r.lockRms-r.lockNoise;
        float sm=mode==MODE_AC50?acMargin(sens):spectralMargin(sens);
        on=mode==MODE_AC50?r.acConfirmed:excess>=sm;
        off=excess<0.70f*sm || (mode==MODE_AC50 && !r.acConfirmed);
      }
    } else {
      on=r.rms>=noiseFloor+margin || r.weakStable || r.ultraConfirmed;
      off=r.rms<noiseFloor+0.70f*margin && !r.weakStable && !r.ultraConfirmed;
    }
  }
  if(r.guarded || r.timingFault || (filteredMode() && r.nearLimit)) {
    alarmOn=false; activeWindows=quietWindows=0;
  } else if(!alarmOn) {
    if(on) {
      // The separate weak-tone path already required 3 agreeing windows.
      if((!filteredMode() && (r.weakStable || r.ultraConfirmed)) ||
         r.acConfirmed || ++activeWindows>=ALARM_ON_WINDOWS) {
        alarmOn=true; activeWindows=quietWindows=0;
      }
    } else activeWindows=0;
  } else if(off) {
    if(++quietWindows>=ALARM_OFF_WINDOWS) { alarmOn=false; quietWindows=0; }
  } else quietWindows=0;
  digitalWrite(PIN_RED,alarmOn?HIGH:LOW);
  digitalWrite(PIN_GREEN,alarmOn?LOW:HIGH);
}

static uint8_t displayLevel(const Reading &r) {
  if(r.guarded || r.dcFault || r.timingFault) return 0;
  if(filteredMode()) {
    if(r.nearLimit || !r.lockValid) return 0;
    if(mode==MODE_AC50 && acHits) return signalPercent(acAverage,0.0f);
    return signalPercent(r.lockRms,r.lockNoise);
  }
  uint8_t level=signalPercent(r.rms,noiseFloor);
  if(r.weakStable) {
    uint8_t b=signalPercent(trackRms,r.bandNoise);
    if(b>level) level=b;
  }
  if(r.ultraConfirmed) {
    uint8_t b=signalPercent(r.ultraScore,0.0f);
    if(b>level) level=b;
  }
  return level;
}

static void drawDisplay(const Reading &r,uint8_t sens,uint8_t level) {
  if(!oledOK) return;
  oled.clearDisplay(); oled.setTextSize(1);
  oled.setCursor(0,0); oled.print(modeName());
  oled.setCursor(48,0); oled.print(F("S")); oled.print(sens); oled.print('%');
  oled.setCursor(91,0);
  if(r.dcFault) oled.print(F("DC!"));
  else if(r.timingFault) oled.print(F("TIME!"));
  else if(r.guarded) oled.print(F("WAIT"));
  else if(r.nearLimit) oled.print(F("LIMIT"));
  else if(mode==MODE_ULTRA && ultraWindows<ULTRA_WINDOWS && !alarmOn)
    oled.print(F("WAIT"));
  else oled.print(alarmOn?F("DETECT"):F("READY"));
  oled.drawFastHLine(0,9,128,SSD1306_WHITE);

  oled.setCursor(0,12); oled.setTextSize(2);
  float displayed=0;
  if(!r.guarded && !r.dcFault && !r.timingFault) {
    if(lockedMode()) displayed=lockHz;
    else if(r.freqValid) displayed=r.hz;
    else if(r.nearLimit) displayed=lastGoodHz;
  }
  if(displayed>0.0f) { oled.print((uint16_t)(displayed+0.5f)); oled.print(F(" Hz")); }
  else oled.print(F("--- Hz"));
  oled.setTextSize(1); oled.setCursor(98,14);
  if(!r.guarded && !r.dcFault && !r.timingFault) {
    if(lockedMode()) oled.print(F("LOCK"));
    else if(r.nearLimit && displayed>0) oled.print(F("HOLD"));
    else if(mode==MODE_AC50) oled.print(F("MAG"));
    else if(r.ultraConfirmed) oled.print(F("AVG"));
    else if(r.weakStable) oled.print(F("TONE"));
    else if(r.freqValid) oled.print(F("FFT"));
    else if(r.outOfBand) oled.print(F("OUT"));
    else if(r.rms>noiseFloor+1.0f && r.spectrumRan) oled.print(F("MIX"));
  }

  oled.setCursor(0,30); oled.print(F("SIG:"));
  if(filteredMode() && r.nearLimit) oled.print(F("--"));
  else { oled.print(level); oled.print('%'); }
  oled.setCursor(75,30); oled.print(F("PK:")); oled.print(peakPercent); oled.print('%');
  oled.drawRect(0,39,128,8,SSD1306_WHITE);
  uint8_t bar=(uint8_t)(126U*level/100U);
  if(bar) oled.fillRect(1,40,bar,6,SSD1306_WHITE);
  if(peakPercent) {
    uint8_t x=(uint8_t)(1U+125U*peakPercent/100U);
    oled.drawFastVLine(x,37,12,SSD1306_WHITE);
  }
  oled.setCursor(0,55);
  if(r.guarded) oled.print(F("Settling..."));
  else if(r.dcFault) oled.print(F("Check analog bias"));
  else if(r.timingFault) oled.print(F("Sampling error"));
  else if(r.nearLimit) oled.print(F("Move probe away"));
  else if(notice && (uint32_t)(millis()-noticeMs)<1800UL) {
    if(notice==1) oled.print(F("No valid freq to lock"));
    else if(notice==2) oled.print(F("Frequency locked"));
    else if(notice==3) oled.print(F("Frequency unlocked"));
    else if(mode==MODE_LOCATE) oled.print(F("LOCATE: DOUBLE LOCK"));
    else if(mode==MODE_ULTRA) oled.print(F("ULTRA: HOLD STILL"));
    else if(mode==MODE_AC50) oled.print(F("50HZ MAGNETIC ONLY"));
    else oled.print(F("GENERAL SCAN"));
  } else if(lockedMode()) {
    if(r.lockValid) {
      oled.print(F("F:")); oled.print((uint16_t)(r.lockMeasuredHz+0.5f));
      oled.print(F(" B:")); oled.print(r.lockRms,1);
    } else oled.print(F("Target not found"));
  } else if(mode==MODE_AC50) {
    oled.print(F("MAG 50:")); oled.print(acAverage,2);
    oled.print(F(" C:")); oled.print((acHits<AC_CONFIRM?acHits:AC_CONFIRM));
  } else if(mode==MODE_ULTRA) {
    oled.print(F("AVG:")); oled.print(r.ultraScore,2);
    oled.print(F(" W:")); oled.print(ultraWindows);
    oled.print('/'); oled.print(ULTRA_WINDOWS);
  } else if(r.harmonicHz>0.0f) {
    oled.print(F("Related: ")); oled.print((uint16_t)(r.harmonicHz+0.5f)); oled.print(F(" Hz"));
  } else {
    oled.print(F("RMS:")); oled.print(r.rms,1);
    oled.print(F(" Q:")); oled.print(clampPercent(r.spectralShare*100.0f)); oled.print('%');
  }
  oled.display(); pollButton();
}

static void serialReport(const Reading &r,uint8_t sens,uint8_t level) {
  if(!SERIAL_DEBUG) return;
  Serial.print(F("DC=")); Serial.print(r.mean,1);
  Serial.print(F(" RMS=")); Serial.print(r.rms,2);
  Serial.print(F(" NOISE=")); Serial.print(noiseFloor,2);
  Serial.print(F(" TH=")); Serial.print(noiseFloor+detectionMargin(sens),2);
  Serial.print(F(" MIN=")); Serial.print(r.lo);
  Serial.print(F(" MAX=")); Serial.print(r.hi);
  Serial.print(F(" SENS=")); Serial.print(sens);
  Serial.print(F(" POT=")); Serial.print(potSmoothed);
  Serial.print(F(" LEVEL=")); Serial.print(level);
  Serial.print(F(" HZ="));
  if(r.freqValid && !r.guarded && !r.nearLimit) Serial.print(r.hz,1);
  else Serial.print(F("--"));
  Serial.print(F(" PCT=")); Serial.print(clampPercent(r.spectralShare*100.0f));
  Serial.print(F(" M50=")); Serial.print((r.mainsMask&1)?1:0);
  Serial.print(F(" M100=")); Serial.print((r.mainsMask&2)?1:0);
  Serial.print(F(" SPEC="));
  if(r.dcFault) Serial.print(F("DC"));
  else if(r.guarded) Serial.print(F("GUARD"));
  else if(r.nearLimit) Serial.print(F("LIMIT"));
  else if(r.timingFault) Serial.print(F("TIME"));
  else if(!fftAvailable) Serial.print(F("OFF"));
  else if(r.acConfirmed) Serial.print(F("AC50"));
  else if(mode==MODE_AC50) Serial.print(F("ACWAIT"));
  else if(r.ultraConfirmed) Serial.print(F("ULTRA"));
  else if(r.weakStable && r.rms<=noiseFloor+1.0f) Serial.print(F("WEAKTONE"));
  else if(r.freqValid) Serial.print(F("TONAL"));
  else if(r.outOfBand) Serial.print(F("OUTBAND"));
  else if(r.spectrumRan && r.rms>noiseFloor+1.0f) Serial.print(F("MIXED"));
  else Serial.print(F("WEAK"));
  Serial.print(F(" FS=")); Serial.print(r.sampleRate,0);
  Serial.print(F(" LATE=")); Serial.print(r.late);
  Serial.print(F(" ALARM=")); Serial.print(alarmOn?1:0);
  Serial.print(F(" LIMIT=")); Serial.print(r.nearLimit?1:0);
  Serial.print(F(" DCFAULT=")); Serial.print(r.dcFault?1:0);
  Serial.print(F(" GUARD=")); Serial.print(startupGuard);
  Serial.print(F(" MODE=")); Serial.print(modeName());
  Serial.print(F(" LOCK=")); if(lockHz>0) Serial.print(lockHz,1); else Serial.print(F("--"));
  Serial.print(F(" LH=")); if(r.lockValid) Serial.print(r.lockMeasuredHz,1); else Serial.print(F("--"));
  bool targetBand=filteredMode() || (mode==MODE_ULTRA && r.lockMeasuredHz>0.0f);
  Serial.print(F(" BAND=")); Serial.print(targetBand?r.lockRms:r.bandRms,2);
  Serial.print(F(" BN=")); Serial.print(targetBand?r.lockNoise:r.bandNoise,2);
  float sm=mode==MODE_AC50?acMargin(sens):
           (mode==MODE_ULTRA?ultraMargin(sens):spectralMargin(sens));
  Serial.print(F(" BTH=")); Serial.print((targetBand?r.lockNoise:r.bandNoise)+sm,2);
  if(mode==MODE_ULTRA) {
    Serial.print(F(" AVG=")); Serial.print(r.ultraScore,2);
    Serial.print(F(" UW=")); Serial.print(ultraWindows);
    Serial.print(F(" UC=")); Serial.print(ultraHits);
  } else if(mode==MODE_AC50) {
    Serial.print(F(" ACAVG=")); Serial.print(acAverage,2);
    Serial.print(F(" ACN=")); Serial.print(acHits);
  }
  Serial.print(F(" ST=")); Serial.print(trackCount);
  Serial.print(F(" HARM=")); if(r.harmonicHz>0) Serial.print(r.harmonicHz,1); else Serial.print(F("--"));
  Serial.print(F(" PK=")); Serial.println(peakPercent);
  Serial.flush(); pollButton();
}

static void alertSound(const Reading &r,uint8_t level) {
  if(!BUZZER_ENABLED || !alarmOn || r.dcFault || r.guarded || r.timingFault ||
     (filteredMode() && (r.nearLimit || !r.lockValid))) {
    beepStarted=false; return;
  }
  uint16_t intervalMs=850U-(uint16_t)level*5U;
  uint32_t now=millis();
  if(!beepStarted || (uint32_t)(now-lastBeepMs)>=intervalMs) {
    beepStarted=true; lastBeepMs=now;
    tone(PIN_BUZZER,BEEP_HZ);
    buttonDelay(BEEP_DURATION_MS);
    noTone(PIN_BUZZER); digitalWrite(PIN_BUZZER,LOW);
    buttonDelay(BEEP_SETTLE_MS);
  }
}

static void announce(uint8_t msg) { notice=msg; noticeMs=millis(); }

// A command is applied only between finished sample windows. A state
// change invalidates that old window for alarms, peaks and display.
static bool applyButtonCommand() {
  uint8_t cmd=buttonCommand;
  if(!cmd) return false;
  buttonCommand=0;
  if(cmd>=3) {
    if(cmd==4) mode=MODE_SCAN;
    if(SERIAL_DEBUG) {
      Serial.println(cmd==4?F("BUTTON RESET"):F("BUTTON CAL"));
      Serial.flush();
    }
    calibrate();
    return true;
  }
  if(cmd==1) {
    mode=(uint8_t)((mode+1)&3); lockHz=lastGoodHz=0;
    announce(4);
  } else if(lockHz>0.0f) {
    lockHz=0; mode=MODE_LOCATE; announce(3);
  } else {
    if(!fftAvailable || profileWindows<6 || lastGoodHz<=0.0f ||
       (uint32_t)(millis()-lastGoodMs)>LOCK_FRESH_MS) {
      announce(1);
      if(SERIAL_DEBUG) { Serial.println(F("BUTTON NO_VALID_FREQ")); Serial.flush(); }
      return false;
    }
    lockHz=lastGoodHz; mode=MODE_LOCATE; announce(2);
  }
  peakPercent=0; resetTracking();
  digitalWrite(PIN_RED,LOW); digitalWrite(PIN_GREEN,HIGH);
  if(SERIAL_DEBUG) {
    Serial.print(F("BUTTON MODE=")); Serial.print(modeName());
    Serial.print(F(" LOCK=")); Serial.println(lockHz,1); Serial.flush();
  }
  buttonDelay(25);
  return true;
}

void setup() {
  pinMode(PIN_BUTTON,INPUT_PULLUP);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_RED, LOW);
  digitalWrite(PIN_GREEN, LOW);
  digitalWrite(PIN_BUZZER, LOW);
  analogReference(DEFAULT); // ADC reference = AVcc, 10-bit Nano ADC
  if (SERIAL_DEBUG) {
    Serial.begin(115200);
    Serial.println(F("ARDUnia SpyScan 1.3.0"));
  }
  initOLED();
  // The static shared buffer is available even without OLED.
  if (SERIAL_DEBUG) {
    Serial.print(F("OLED="));
    if (oledOK) Serial.println(oledAddress, HEX);
    else Serial.println(F("NOT FOUND - serial mode"));
    Serial.print(F("FFT=")); Serial.println(fftAvailable ? FFT_N : 0);
  }
  calibrate();
}

void loop() {
  pollButton();
  if(applyButtonCommand()) return;
  uint16_t p=readPotRaw();
  potSmoothed=(uint16_t)((3UL*potSmoothed+p+2UL)/4UL);
  uint8_t sens=sensitivityPercent(potSmoothed);
  bool guarded=startupGuard>0;
  Reading r=acquire(!guarded);
  r.guarded=guarded;
  trackSpectrum(r,sens);
  pollButton();
  if(applyButtonCommand()) return;
  uint8_t level=displayLevel(r);
  if(!r.guarded && !r.dcFault && !r.timingFault &&
     !(filteredMode() && r.nearLimit) && level>peakPercent) peakPercent=level;
  updateAlarm(r,sens);
  drawDisplay(r,sens,level);
  serialReport(r,sens,level);
  alertSound(r,level);
  if(guarded && startupGuard) --startupGuard;
  buttonDelay(25);
}
