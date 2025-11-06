#include <Arduino.h>

// D2 -> A2, D3 -> A1
// D4 -> A2, D5 -> A1
// D6 -> A2, D7 -> A1
// D8 -> A2, D9 -> A1
// D10 -> A2, D11 -> A1
// D12 -> A2, D13 -> A1ref

// NO drives A1 (N.O. LED). NC drives A2 (N.C. LED).
const uint8_t NO_PIN[6] = {3, 5, 7, 9, 11, 13}; // A1 on IC1..IC6 (through resistors)
const uint8_t NC_PIN[6] = {2, 4, 6, 8, 10, 12}; // A2 on IC1..IC6 (through resistors)
const int NUM_CH = 6;

const unsigned long DEADTIME_MS = 200;
bool hvState[NUM_CH]; // true = HV connected (5–6 closed). false = clamped (7–8 closed).

// ---- POLARITY & CONTACT TYPE -------------------------------------------------
const bool ACTIVE_LOW     = false;            // *** CHANGED: HIGH drives LED ON
const bool CLAMP_IS_FORMB = true;             // 7–8 is N.C. (Form-B) clamp

inline void writePolarity(uint8_t pin, bool led_on) {
  // If ACTIVE_LOW, LED ON -> drive LOW. If active-high, LED ON -> drive HIGH.
  digitalWrite(pin, (ACTIVE_LOW ? !led_on : led_on) ? HIGH : LOW);
}

// 5–6 (HV path): on=true means "close 5–6"
void driveNO(int ch, bool on){ writePolarity(NO_PIN[ch], on); }

// 7–8 (clamp): open=true means "open 7–8"
void driveNC(int ch, bool open){
  // For Form-B (N.C.), OPEN requires LED ON; for Form-A (N.O.), OPEN requires LED OFF.
  bool led_on = CLAMP_IS_FORMB ? open : !open;
  writePolarity(NC_PIN[ch], led_on);
}
// ------------------------------------------------------------------------------

void reportChannel(int ch){
  Serial.print("CHANNEL:"); Serial.print(ch); Serial.print(":");
  Serial.println(hvState[ch] ? "ON" : "OFF");
}
void reportAllStatus(){
  for(int i=0;i<NUM_CH;i++){
    Serial.print("STATUS:"); Serial.print(i); Serial.print(":");
    Serial.println(hvState[i] ? "ON" : "OFF");
  }
}

// Power-up safe default: electrode clamped to AMP_GND (HV off)
void forceGND(int ch){
  driveNO(ch, false);           // open HV (5–6)
  delay(DEADTIME_MS);
  driveNC(ch, false);           // close clamp (7–8)
  hvState[ch] = false;
}

// Break-before-make
void setChannel(int ch, bool toHV){
  if(ch<0 || ch>=NUM_CH) return;
  if(toHV && !hvState[ch]){
    driveNC(ch, true);          // open clamp (7–8)
    delay(DEADTIME_MS);
    driveNO(ch, true);          // close HV (5–6)
    hvState[ch] = true;
    reportChannel(ch);
  } else if(!toHV && hvState[ch]){
    driveNO(ch, false);         // open HV (5–6)
    delay(DEADTIME_MS);
    driveNC(ch, false);         // close clamp (7–8)
    hvState[ch] = false;
    reportChannel(ch);
  }
}

// --- Added: sequences/states --------------------------------------------------
// We use -1 = no change, 0 = OFF (clamp), 1 = ON (HV)
// Note: indices match GUI labels: CH2->2, CH3->3, CH4->4.
const int8_t NO_CHANGE = -1;

void applyTargets(const int8_t targets[NUM_CH]){
  // First pass: turn OFF any channels that need OFF (serializes actions).
  for(int ch=0; ch<NUM_CH; ++ch){
    if(targets[ch]==0 && hvState[ch]){
      setChannel(ch, false);
      delay(DEADTIME_MS);
    }
  }
  // Second pass: turn ON any channels that need ON (serializes actions).
  for(int ch=0; ch<NUM_CH; ++ch){
    if(targets[ch]==1 && !hvState[ch]){
      setChannel(ch, true);
      delay(DEADTIME_MS);
    }
  }
}

void applyState(int sid){
  // Define your three sequences here. Unlisted channels remain unchanged.
  static const int8_t S1[NUM_CH] = {
    NO_CHANGE, NO_CHANGE, /*CH2*/ 1, /*CH3*/ 1, NO_CHANGE, NO_CHANGE
  }; // Sequence 1: CH3 ON and CH2 ON

  static const int8_t S2[NUM_CH] = {
    NO_CHANGE, NO_CHANGE, /*CH2*/ 1, /*CH3*/ 0, NO_CHANGE, NO_CHANGE
  }; // Sequence 2: CH3 OFF and CH2 ON

  static const int8_t S3[NUM_CH] = {
    NO_CHANGE, NO_CHANGE, /*CH2*/ 0, NO_CHANGE, /*CH4*/ 1, NO_CHANGE
  }; // Sequence 3: CH2 OFF and CH4 ON

  switch(sid){
    case 1: applyTargets(S1); break;
    case 2: applyTargets(S2); break;
    case 3: applyTargets(S3); break;
    default: Serial.println("ERROR:Unknown state"); return;
  }
  reportAllStatus();
}
// ------------------------------------------------------------------------------

// --- Diagnostics: direct control so you can verify with a meter --------------
String rx;
void processLine(String s){
  s.trim();
  if(s=="PING"){ Serial.println("PONG"); return; }
  if(s=="STATUS"){ reportAllStatus(); return; }
  if(s=="ALL_OFF"){ for(int i=0;i<NUM_CH;i++){ setChannel(i,false); delay(10);} return; }

  // --- Added: STATE command ---
  if(s.startsWith("STATE:")){
    int sid = s.substring(6).toInt();
    applyState(sid);
    Serial.print("STATE_APPLIED:"); Serial.println(sid);
    return;
  }

  if(s.startsWith("RAWNO:")){
    int a = s.indexOf(':',6); if(a<0){ Serial.println("ERR"); return; }
    int ch = s.substring(6,a).toInt();
    int v  = s.substring(a+1).toInt();
    if(0<=ch && ch<NUM_CH){ writePolarity(NO_PIN[ch], v==1); Serial.println("OK"); }
    else Serial.println("ERR");
    return;
  }
  if(s.startsWith("RAWNC:")){
    int a = s.indexOf(':',6); if(a<0){ Serial.println("ERR"); return; }
    int ch = s.substring(6,a).toInt();
    int v  = s.substring(a+1).toInt(); // v==1 => open clamp
    if(0<=ch && ch<NUM_CH){ driveNC(ch, v==1); Serial.println("OK"); }
    else Serial.println("ERR");
    return;
  }

  int c = s.indexOf(':');
  if(c<0){ Serial.print("ERROR:Unknown command: "); Serial.println(s); return; }
  String cmd = s.substring(0,c);
  int ch = s.substring(c+1).toInt();
  if(cmd=="ON") setChannel(ch,true);
  else if(cmd=="OFF") setChannel(ch,false);
  else { Serial.print("ERROR:Unknown command: "); Serial.println(s); }
}

void setup(){
  Serial.begin(115200);
  for(int i=0;i<NUM_CH;i++){
    pinMode(NO_PIN[i], OUTPUT);
    pinMode(NC_PIN[i], OUTPUT);
    forceGND(i);
  }
  Serial.println("SSR_CONTROLLER_READY");
  Serial.print("CHANNELS:"); Serial.println(NUM_CH);
  reportAllStatus();
}

void loop(){
  while(Serial.available()){
    char c = (char)Serial.read();
    if(c=='\n'){ processLine(rx); rx=""; }
    else if(c!='\r'){ rx += c; }
  }
}
