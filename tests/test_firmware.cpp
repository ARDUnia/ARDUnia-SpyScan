#include <cassert>
#include <cstdio>
#include <random>
#include "../firmware/ARDUnia_SpyScan/ARDUnia_SpyScan.ino"
FakeSerial Serial;
#include <vector>
#include <fstream>
uint8_t TWSR=0,TWBR=0,TWDR=0;
FakeTWCR TWCR;
static bool addressPending=false,accepted=false,stuck=false;
static uint8_t simulatedAddress=0x3C;
static std::vector<uint8_t> transaction;
static std::vector<std::vector<uint8_t>> bus;
FakeTWCR& FakeTWCR::operator=(uint8_t v) {
 val=v;
 if(stuck) {
   val=(uint8_t)(v&~_BV(TWINT));
   return *this;
 }
 if(v&_BV(TWSTO)) {
   if(accepted) bus.push_back(transaction);
   transaction.clear(); accepted=addressPending=false;
   val=_BV(TWEN);
 } else if(v&_BV(TWSTA)) {
   transaction.clear();addressPending=true;
   TWSR=TW_START; val|=_BV(TWINT);
 } else if(v&_BV(TWINT)) {
   if(addressPending) {
     accepted=(TWDR>>1)==simulatedAddress;
     TWSR=accepted?TW_MT_SLA_ACK:TW_MT_SLA_NACK;
     addressPending=false;
   } else if(accepted) {
     transaction.push_back(TWDR);TWSR=TW_MT_DATA_ACK;
   } else TWSR=0x30;
   val|=_BV(TWINT);
 }
 return *this;
}

static uint32_t clockUs=0;
static double testHz=50, amp=0.0, adcNoise=3.0;
static int btn=HIGH;
static std::mt19937 gen(123);
static std::normal_distribution<double> adcRand(0,1.0);
uint32_t micros(){clockUs+=4;return clockUs;}
uint32_t millis(){return clockUs/1000;}
void delay(unsigned long x){clockUs+=1000*x;}
int analogRead(uint8_t pin){
 if(pin==A1) return 1023;
 int val=(int)lround(520+amp*sin(2*M_PI*testHz*clockUs/1e6)+adcNoise*adcRand(gen));
 clockUs+=104;
 if(val<0)val=0;
 if(val>1023)val=1023;
 return val;
}
void analogReference(uint8_t){}
void pinMode(uint8_t,uint8_t){}
int digitalRead(uint8_t){return btn;}
void digitalWrite(uint8_t,uint8_t){}
static unsigned beepFreq=0;
static uint32_t beepStart=0,beepLength=0;
void tone(uint8_t pin,unsigned int hz){assert(pin==PIN_BUZZER);beepFreq=hz;beepStart=millis();}
void noTone(uint8_t){beepLength=millis()-beepStart;}
static Reading synthetic(double f, double a, double f2=0, double a2=0, double noise=0, double phase=0, bool learn=false){
  Reading r={};
  double s=0,sq=0;
  std::normal_distribution<double> rnd(0,noise);
  for(unsigned i=0;i<FFT_N;++i){
    double t=i/4000.0;
    int x=lround(520+a*sin(2*M_PI*f*t+phase)+a2*sin(2*M_PI*f2*t+0.3)+(noise ? rnd(gen):0));
    if(x<0)x=0;
    if(x>1023)x=1023;
    putWord(i,x); s+=x; sq+=x*x;
  }
  r.mean=s/FFT_N;r.rms=sqrt(sq/FFT_N-r.mean*r.mean);r.sampleRate=4000;
  analyzeSpectrum(r,learn);
  return r;
}
static void step(uint16_t ms){for(uint16_t i=0;i<ms;i+=5){delay(5);pollButton();}}
static void press(uint16_t ms){btn=LOW;step(ms);}
static void release(uint16_t ms){btn=HIGH;step(ms);}
int main(){
  setup();
  assert(fftAvailable && profileWindows==10 && oledOK && oledAddress==0x3C);
  assert(TWBR==12);
  bool foundInit=false,foundFullFrame=false,foundWindow=false;
  for(const auto& v:bus) {
    if(v.size()==sizeof(oledInitCmd)+1 && v[0]==0 && v[1]==0xAE &&
       v.back()==0xAF) foundInit=true;
    if(v.size()==sizeof(oledWindowCmd)+1 && v[0]==0 && v[1]==0x21)
       foundWindow=true;
    if(v.size()==1025 && v[0]==0x40) foundFullFrame=true;
  }
  assert(foundInit && foundFullFrame && foundWindow);
  // One shared buffer: reconstructed OLED frame must exactly match data
  // written to bus, and glyphs and bar must leave nonzero pixels.
  oled.clearDisplay(); oled.setTextSize(2); oled.setCursor(0,0);
  oled.print("674 Hz");
  assert(oled.display() && bus.back().size()==1025);
  for(unsigned i=0;i<1024;i++)assert(bus.back()[i+1]==fftBuf[i]);
  bool lit=false;for(auto b:fftBuf)lit|=b!=0;
  assert(lit);
  // Check disconnection, alternate I2C address and bounded timeout.
  simulatedAddress=0x3D;oledAddress=0;oledOK=false;initOLED();
  assert(oledOK && oledAddress==0x3D);
  simulatedAddress=0x00;oledAddress=0;oledOK=false;initOLED();
  assert(!oledOK);
  stuck=true;assert(!pingOLED(0x3C));stuck=false;
  simulatedAddress=0x3C;oledAddress=0;initOLED();assert(oledOK);
  printf("OLED address, init, 1024-byte pixel transfer, 0x3D and timeout passed\n");
  printf("startup profile=%u noise=%.2f\n",profileWindows,noiseFloor);
  startupGuard=0;
  noiseFloor=4.2;
  for(double f:{20., 25., 37., 50., 60., 100., 120., 200., 330., 440., 668., 800., 1000.}){
    for(double phase:{0.,1.4,2.7}){
      Reading r=synthetic(f,12.,0.,0.,1.0,phase);
      assert(r.freqValid && fabs(r.hz-f)<3.);
      if(f==50)assert(r.mainsMask&1);
      if(f==100)assert(r.mainsMask&2);
    }
  }
  Reading r=synthetic(334,20,668,13,1.3);
  assert(r.freqValid && fabs(r.hz-334)<3 && fabs(r.harmonicHz-668)<3);
  r=synthetic(50,10,100,10,1.3); assert(r.freqValid && r.mainsMask==3);
  r=synthetic(1500,25);assert(!r.freqValid && r.outOfBand);
  r=synthetic(0,0,0,0,15);assert(!r.freqValid && !r.outOfBand);
  r=synthetic(50,1,0,0,1.0);assert(!r.freqValid);
  r=synthetic(80,490);assert(r.freqValid && fabs(r.hz-80)<3.);
  // Weak sub-threshold test: known ambient noise profile, 3 repeated windows.
  resetTracking();
  for(int i=0;i<3;i++){
    r=synthetic(668,3.8,0,0,3.0,i*1.1);
    trackSpectrum(r,100);updateAlarm(r,100);
    printf("weak %d RMS=%.2f HZ=%.2f BAND=%.2f BN=%.2f PCT=%.2f ST=%u alarm=%d\n",i+1,r.rms,r.hz,r.bandRms,r.bandNoise,r.spectralShare,trackCount,alarmOn);
    assert(r.rms<noiseFloor+detectionMargin(100));
    assert(alarmOn==(i==2));
  }
  assert(r.weakStable && r.freqValid && fabs(r.hz-668)<3);
  // 100 noise-only windows must not start an alarm from normal calibrated noise.
  resetTracking();
  for(int i=0;i<100;i++){
    r=synthetic(0,0,0,0,3.0);
    trackSpectrum(r,100);updateAlarm(r,100);
    assert(!alarmOn && !r.weakStable);
  }
  // Existing tone before calibration must not become a weak alarm.
  memset(noiseBin,0,sizeof(noiseBin));profileWindows=0;
  for(int i=0;i<10;i++)synthetic(334,4.5,0,0,3,i,true);
  resetTracking();
  for(int i=0;i<8;i++){
    r=synthetic(334,4.5,0,0,3,i);
    trackSpectrum(r,100);updateAlarm(r,100);
    assert(!r.weakStable);
  }
  // Test more sensitive mode with calibrated random background.
  memset(noiseBin,0,sizeof(noiseBin));profileWindows=0;
  for(int i=0;i<10;i++)synthetic(0,0,0,0,3,i,true);
  noiseFloor=4.2;
  mode=MODE_SCAN;resetTracking();
  auto initialGen=gen; bool normalEver=false;
  for(int i=0;i<30;i++){
    r=synthetic(668,1.4,0,0,3,i*0.71);
    trackSpectrum(r,100);updateAlarm(r,100);
    normalEver|=alarmOn;
    printf("scan faint %d rms=%.2f band=%.2f noise=%.2f share=%.2f alarm=%d\n",i+1,r.rms,r.bandRms,r.bandNoise,r.spectralShare,alarmOn);
  }
  mode=MODE_ULTRA;resetTracking();
  gen=initialGen;
  bool ultraEver=false;
  for(int i=0;i<30;i++){
    r=synthetic(668,1.4,0,0,3,i*0.71);
    trackSpectrum(r,100);updateAlarm(r,100);
    printf("ultra faint %d rms=%.2f hz=%.2f target=%.2f band=%.2f bn=%.2f avg=%.2f W=%u C=%u alert=%d confirmed=%d\n",i+1,r.rms,r.hz,r.lockMeasuredHz,r.lockRms,r.lockNoise,r.ultraScore,ultraWindows,ultraHits,alarmOn,r.ultraConfirmed);
    if(r.ultraConfirmed){assert(fabs(r.hz-668)<8);ultraEver=true;}
  }
  printf("IDENTICAL 30 WINDOWS scanEver=%d ultraEver=%d\n",normalEver,ultraEver);
  assert(ultraEver);
  resetTracking();
  for(int i=0;i<200;i++){
    r=synthetic(0,0,0,0,3.0);
    trackSpectrum(r,100);updateAlarm(r,100);
    if(alarmOn)printf("noise false %d score=%.2f hz=%.1f rms=%.2f\n",i,r.ultraScore,r.hz,r.rms);
    assert(!alarmOn && !r.ultraConfirmed);
  }
  resetTracking();
  for(int i=0;i<8;i++){r=synthetic(668,i==2?2.0:0,0,0,3,i);trackSpectrum(r,100);updateAlarm(r,100);assert(!r.ultraConfirmed);}
  // Existing tone before calibration should remain baseline in ULTRA.
  memset(noiseBin,0,sizeof(noiseBin));profileWindows=0;
  for(int i=0;i<10;i++)synthetic(668,3.0,0,0,3,i,true);
  resetTracking();
  for(int i=0;i<30;i++){
    r=synthetic(668,3.0,0,0,3,i);
    trackSpectrum(r,100);updateAlarm(r,100);
    assert(!r.ultraConfirmed);
  }
  // AC50 responds only to the 45-55 Hz magnetic band.
  memset(noiseBin,0,sizeof(noiseBin));profileWindows=0;
  for(int i=0;i<10;i++)synthetic(0,0,0,0,3,i,true);
  mode=MODE_AC50;resetTracking();
  for(double f:{30.,60.,100.,334.,668.}){
    for(int i=0;i<4;i++){r=synthetic(f,20,0,0,1.0);trackSpectrum(r,100);updateAlarm(r,100);
      assert(!r.freqValid && !alarmOn && !r.acConfirmed);}
  }
  resetTracking();
  for(int i=0;i<3;i++){
    r=synthetic(50,5,334,30,1.0,i*0.9);
    trackSpectrum(r,100);updateAlarm(r,100);
    printf("AC50 %d hz=%.2f band=%.2f avg=%.2f hit=%u alarm=%d\n",i+1,r.hz,r.lockRms,acAverage,acHits,alarmOn);
    assert(alarmOn==(i==2));}
  assert(r.acConfirmed && fabs(r.hz-50)<3);
  alertSound(r,displayLevel(r));assert(beepFreq==3200 && beepLength>=80);
  r.nearLimit=true;trackSpectrum(r,100);updateAlarm(r,100);assert(!alarmOn);
  mode=MODE_SCAN;resetTracking();
  // Button gesture tests, including no repeated action from a held key.
  initButton(); press(100);release(100);
  assert(buttonCommand==0);step(400);assert(buttonCommand==1);
  assert(applyButtonCommand() && mode==MODE_LOCATE && lockHz==0);
  // Simulate fresh valid frequency and double tap.
  lastGoodHz=668;lastGoodMs=millis();
  press(100);release(100);press(100);release(100);
  assert(buttonCommand==2);assert(applyButtonCommand() && mode==MODE_LOCATE && lockHz==668);
  // Real lock: a stronger 334 Hz source cannot replace the 668 Hz selection.
  r=synthetic(334,35,668,10,1.0);
  printf("lock mixed main=%.2f lock=%.2f BAND=%.2f BN=%.2f\n",r.hz,r.lockMeasuredHz,r.lockRms,r.lockNoise);
  assert(r.lockValid && fabs(r.lockMeasuredHz-668)<3.0 && fabs(r.hz-334)<3.0);
  updateAlarm(r,100);assert(!alarmOn);
  updateAlarm(r,100);assert(alarmOn);
  uint8_t targetLev=displayLevel(r);assert(targetLev>0);
  r=synthetic(334,35,0,0,1.0);
  updateAlarm(r,100);updateAlarm(r,100);
  assert(!alarmOn && displayLevel(r)<targetLev);
  r.nearLimit=true;updateAlarm(r,100);assert(!alarmOn && displayLevel(r)==0);
  // Double-click unlocks and preserves Locate.
  press(100);release(100);press(100);release(100);
  assert(buttonCommand==2);assert(applyButtonCommand() && mode==MODE_LOCATE && lockHz==0);
  // Long click only on release, no repeat while held.
  press(2300);assert(buttonCommand==0);release(100);assert(buttonCommand==3);
  amp=0;assert(applyButtonCommand() && mode==MODE_LOCATE && lockHz==0 && startupGuard==2 && profileWindows==10);
  press(5400);assert(buttonCommand==0);release(100);assert(buttonCommand==4);
  assert(applyButtonCommand() && mode==MODE_SCAN && startupGuard==2);
  // Verify a complete cycle from SCAN back to SCAN.
  for(uint8_t expected:{MODE_LOCATE,MODE_ULTRA,MODE_AC50,MODE_SCAN}){
    press(100);release(100);step(450);assert(buttonCommand==1);
    assert(applyButtonCommand() && mode==expected && lockHz==0);
  }
  // Startup guard hides frequency and prevents alarm.
  amp=15;testHz=50;adcNoise=0;loop();assert(startupGuard==1 && !alarmOn);
  loop();assert(startupGuard==0 && !alarmOn);
  r=acquire(true);assert(r.late==0 && fabs(r.sampleRate-4000)<3 && r.freqValid && fabs(r.hz-50)<3);
  drawDisplay(r,100,15);serialReport(r,100,15);
  puts("PASS");
}
