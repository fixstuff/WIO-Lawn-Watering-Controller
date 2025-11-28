/**
 * WIO Lawn Watering Controller
 *
 * Author: James Belcher
 * License: MIT
 */

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include "RTC_SAMD51.h"
#include "DateTime.h"

TFT_eSPI tft;
RTC_SAMD51 rtc;

// I2C Expander address
#define PCF8574_ADDRESS 0x24

// Button pins
#define BUTTON_1 WIO_KEY_A
#define BUTTON_2 WIO_KEY_B
#define BUTTON_3 WIO_KEY_C
#define BUTTON_UP WIO_5S_UP
#define BUTTON_DOWN WIO_5S_DOWN
#define BUTTON_LEFT WIO_5S_LEFT
#define BUTTON_RIGHT WIO_5S_RIGHT
#define BUTTON_PRESS WIO_5S_PRESS

// Zone configuration
struct Zone {
  bool enabled;
  int start_hour;
  int start_minute;
  int duration_minutes;
  bool active;
  unsigned long start_time;
  bool ran_today;
  char name[20];
};

Zone zones[8];

// System state
enum SystemMode {
  IDLE,
  RUNNING,
  EDIT_MODE,
  EDIT_TIME_MODE,
  MANUAL_MODE,
  SET_CLOCK_MODE
};

SystemMode current_mode = IDLE;
int current_zone = 0;
int edit_zone = 0;
int edit_field = 0;
bool manual_override[8] = {false, false, false, false, false, false, false, false};

// Button states
bool btn1_pressed = false, btn1_prev = false;
bool btn2_pressed = false, btn2_prev = false;
bool btn3_pressed = false, btn3_prev = false;
bool up_pressed = false, up_prev = false;
bool down_pressed = false, down_prev = false;
bool left_pressed = false, left_prev = false;
bool right_pressed = false, right_prev = false;

// Time tracking
int last_day = 1;
int last_displayed_second = -1;
unsigned long last_check_time = 0;
bool prev_zone_active[8] = {false, false, false, false, false, false, false, false};

// Forward declarations
void updateRelays();
void drawMainScreen();
void drawEditScreen();
void drawEditTimeScreen();
void drawManualScreen();
void drawSetClockScreen();
void updateStatusDisplay();
void updateZoneList();
void updateEditZoneList();
void updateEditTimeZoneList();
void updateManualZoneList();
void updateClockDisplay();
void checkScheduledZones();
void startZone(int zone);
void stopZone(int zone);
void stopAllZones();
void updateRunningZones();
void initializeZones();
bool zonesChanged();
int getDaysInMonth(int month, int year);

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  // Initialize RTC
  rtc.begin();
  
  // Get current time or set default
  DateTime now = rtc.now();
  if (now.year() < 2020) {
    // RTC not set, initialize to default
    rtc.adjust(DateTime(2025, 1, 1, 6, 0, 0));
    Serial.println("RTC initialized to default time");
  }
  
  last_day = now.day();
  
  // Initialize I2C
  Wire.begin();
  
  // Initialize LCD
  tft.begin();
  tft.setRotation(3);
  tft.fillScreen(TFT_BLACK);
  
  // Setup buttons
  pinMode(BUTTON_1, INPUT_PULLUP);
  pinMode(BUTTON_2, INPUT_PULLUP);
  pinMode(BUTTON_3, INPUT_PULLUP);
  pinMode(BUTTON_UP, INPUT_PULLUP);
  pinMode(BUTTON_DOWN, INPUT_PULLUP);
  pinMode(BUTTON_LEFT, INPUT_PULLUP);
  pinMode(BUTTON_RIGHT, INPUT_PULLUP);
  pinMode(BUTTON_PRESS, INPUT_PULLUP);
  
  // Initialize zones
  initializeZones();
  
  // Turn all relays off
  updateRelays();
  
  // Draw initial screen
  drawMainScreen();
  
  Serial.println("Lawn Watering Controller Ready");
  now = rtc.now();
  Serial.print("Current time: ");
  Serial.print(now.hour());
  Serial.print(":");
  Serial.print(now.minute());
  Serial.print(":");
  Serial.println(now.second());
}

int getDaysInMonth(int month, int year) {
  switch(month) {
    case 1: case 3: case 5: case 7: case 8: case 10: case 12:
      return 31;
    case 4: case 6: case 9: case 11:
      return 30;
    case 2:
      if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))
        return 29;
      else
        return 28;
    default:
      return 30;
  }
}

bool zonesChanged() {
  for (int i = 0; i < 8; i++) {
    if (zones[i].active != prev_zone_active[i]) {
      return true;
    }
  }
  return false;
}

void initializeZones() {
  const char* defaultNames[8] = {
    "Front Lawn", "Back Lawn", "Garden Beds", "Side Yard",
    "Flower Beds", "Veggie Garden", "Trees", "Zone 8"
  };
  
  int defaultStartHours[8] = {6, 6, 7, 7, 18, 18, 19, 19};
  
  for (int i = 0; i < 8; i++) {
    zones[i].enabled = (i < 4);
    zones[i].start_hour = defaultStartHours[i];
    zones[i].start_minute = 0;
    zones[i].duration_minutes = 15;
    zones[i].active = false;
    zones[i].start_time = 0;
    zones[i].ran_today = false;
    strcpy(zones[i].name, defaultNames[i]);
  }
}

void updateRelays() {
  byte output = 0xFF;
  
  if (current_mode == MANUAL_MODE) {
    for (int i = 0; i < 8; i++) {
      if (manual_override[i]) {
        output &= ~(1 << i);
      }
    }
  } else {
    for (int i = 0; i < 8; i++) {
      if (zones[i].active) {
        output &= ~(1 << i);
      }
    }
  }
  
  Wire.beginTransmission(PCF8574_ADDRESS);
  Wire.write(output);
  Wire.endTransmission();
}

void drawMainScreen() {
  tft.fillScreen(TFT_BLACK);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setCursor(10, 5);
  tft.println("Lawn Scheduler");
  
  tft.drawLine(0, 50, 320, 50, TFT_WHITE);
  
  last_displayed_second = -1;
  updateStatusDisplay();
  updateZoneList();
  
  tft.setCursor(5, 220);
  tft.setTextSize(1);
  tft.setTextColor(TFT_CYAN);
  tft.print("A:Edit B:SetTime C:Manual");
}

void updateStatusDisplay() {
  DateTime now = rtc.now();
  
  if (now.second() == last_displayed_second) return;
  last_displayed_second = now.second();
  
  tft.fillRect(0, 28, 320, 20, TFT_BLACK);
  
  tft.setTextSize(1);
  tft.setCursor(10, 30);
  tft.setTextColor(TFT_YELLOW);
  
  if (now.hour() < 10) tft.print("0");
  tft.print(now.hour());
  tft.print(":");
  if (now.minute() < 10) tft.print("0");
  tft.print(now.minute());
  tft.print(":");
  if (now.second() < 10) tft.print("0");
  tft.print(now.second());
  
  int active_count = 0;
  for (int i = 0; i < 8; i++) {
    if (zones[i].active) active_count++;
  }
  
  if (active_count > 0) {
    tft.print("  ");
    tft.setTextColor(TFT_GREEN);
    tft.print("WATERING: ");
    bool first = true;
    for (int i = 0; i < 8; i++) {
      if (zones[i].active) {
        if (!first) tft.print(",");
        tft.print(i + 1);
        first = false;
      }
    }
  }
}

void updateZoneList() {
  tft.fillRect(0, 55, 320, 160, TFT_BLACK);
  
  int yPos = 58;
  for (int i = 0; i < 8; i++) {
    tft.setCursor(5, yPos);
    tft.setTextSize(1);
    
    if (zones[i].active) {
      tft.setTextColor(TFT_GREEN);
      tft.print("*");
    } else if (zones[i].ran_today) {
      tft.setTextColor(TFT_DARKGREY);
      tft.print("√");
    } else if (zones[i].enabled) {
      tft.setTextColor(TFT_WHITE);
      tft.print(" ");
    } else {
      tft.setTextColor(TFT_DARKGREY);
      tft.print("-");
    }
    
    tft.print(i + 1);
    tft.print(".");
    
    if (zones[i].enabled) {
      tft.setTextColor(zones[i].active ? TFT_GREEN : TFT_WHITE);
    } else {
      tft.setTextColor(TFT_DARKGREY);
    }
    
    tft.print(zones[i].name);
    
    tft.setCursor(140, yPos);
    if (zones[i].start_hour < 10) tft.print("0");
    tft.print(zones[i].start_hour);
    tft.print(":");
    if (zones[i].start_minute < 10) tft.print("0");
    tft.print(zones[i].start_minute);
    
    tft.print(" (");
    tft.print(zones[i].duration_minutes);
    tft.print("m)");
    
    if (!zones[i].enabled) {
      tft.print(" OFF");
    }
    
    if (zones[i].active) {
      unsigned long elapsed = (millis() - zones[i].start_time) / 1000;
      unsigned long total_seconds = (unsigned long)zones[i].duration_minutes * 60;
      if (elapsed < total_seconds) {
        unsigned long remaining = total_seconds - elapsed;
        tft.setCursor(240, yPos);
        tft.setTextColor(TFT_YELLOW);
        tft.print(remaining / 60);
        tft.print(":");
        if ((remaining % 60) < 10) tft.print("0");
        tft.print(remaining % 60);
      }
    }
    
    yPos += 20;
  }
  
  for (int i = 0; i < 8; i++) {
    prev_zone_active[i] = zones[i].active;
  }
}

void drawEditScreen() {
  tft.fillScreen(TFT_BLACK);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setCursor(10, 5);
  tft.println("Edit: ON/OFF");
  
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.setCursor(10, 30);
  tft.println("UP/DN: Select  A:Toggle  B:Time  C:Exit");
  
  tft.drawLine(0, 50, 320, 50, TFT_WHITE);
  
  updateEditZoneList();
}

void updateEditZoneList() {
  tft.fillRect(0, 55, 320, 180, TFT_BLACK);
  
  int yPos = 58;
  for (int i = 0; i < 8; i++) {
    if (i == edit_zone) {
      tft.fillRect(3, yPos - 2, 314, 16, TFT_DARKGREY);
      tft.setTextColor(TFT_YELLOW);
    } else {
      tft.setTextColor(TFT_WHITE);
    }
    
    tft.setCursor(10, yPos);
    tft.print(i + 1);
    tft.print(". ");
    tft.print(zones[i].name);
    tft.print(" - ");
    
    if (zones[i].enabled) {
      tft.setTextColor(TFT_GREEN);
      tft.print("ON");
    } else {
      tft.setTextColor(TFT_RED);
      tft.print("OFF");
    }
    
    yPos += 20;
  }
}

void drawEditTimeScreen() {
  tft.fillScreen(TFT_BLACK);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setCursor(10, 5);
  tft.println("Edit: Time");
  
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.setCursor(10, 30);
  tft.println("UP/DN: Select  L/R: Change  C:Exit");
  
  tft.drawLine(0, 50, 320, 50, TFT_WHITE);
  
  updateEditTimeZoneList();
}

void updateEditTimeZoneList() {
  tft.fillRect(0, 55, 320, 180, TFT_BLACK);
  
  int yPos = 58;
  for (int i = 0; i < 8; i++) {
    if (i == edit_zone) {
      tft.fillRect(3, yPos - 2, 314, 16, TFT_DARKGREY);
      tft.setTextColor(TFT_YELLOW);
    } else {
      tft.setTextColor(zones[i].enabled ? TFT_WHITE : TFT_DARKGREY);
    }
    
    tft.setCursor(10, yPos);
    tft.print(i + 1);
    tft.print(". ");
    tft.print(zones[i].name);
    
    tft.setCursor(140, yPos);
    if (zones[i].start_hour < 10) tft.print("0");
    tft.print(zones[i].start_hour);
    tft.print(":");
    if (zones[i].start_minute < 10) tft.print("0");
    tft.print(zones[i].start_minute);
    
    tft.print(" (");
    tft.print(zones[i].duration_minutes);
    tft.print("m)");
    
    yPos += 20;
  }
}

void drawManualScreen() {
  tft.fillScreen(TFT_BLACK);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setCursor(10, 5);
  tft.println("Manual Mode");
  
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.setCursor(10, 30);
  tft.println("UP/DN: Select  A:Toggle  B:AllOff  C:Exit");
  
  tft.drawLine(0, 50, 320, 50, TFT_WHITE);
  
  updateManualZoneList();
}

void updateManualZoneList() {
  tft.fillRect(0, 55, 320, 180, TFT_BLACK);
  
  int yPos = 58;
  for (int i = 0; i < 8; i++) {
    if (i == edit_zone) {
      tft.setTextColor(TFT_YELLOW);
      tft.setCursor(10, yPos);
      tft.print("> ");
    } else {
      tft.setTextColor(TFT_WHITE);
      tft.setCursor(10, yPos);
      tft.print("  ");
    }
    
    tft.print(i + 1);
    tft.print(". ");
    tft.print(zones[i].name);
    tft.print(" - ");
    
    if (manual_override[i]) {
      tft.setTextColor(TFT_GREEN);
      tft.println("ON");
    } else {
      tft.setTextColor(TFT_RED);
      tft.println("OFF");
    }
    
    yPos += 20;
  }
}

void drawSetClockScreen() {
  tft.fillScreen(TFT_BLACK);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setCursor(10, 5);
  tft.println("Set Clock");
  
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.setCursor(10, 30);
  tft.println("L/R: Change field  UP/DN: Adjust");
  tft.setCursor(10, 45);
  tft.println("A: Save and exit");
  
  tft.drawLine(0, 65, 320, 65, TFT_WHITE);
  
  updateClockDisplay();
}

void updateClockDisplay() {
  tft.fillRect(0, 75, 320, 100, TFT_BLACK);
  
  DateTime now = rtc.now();
  
  // Time
  tft.setTextSize(3);
  tft.setCursor(40, 80);
  
  // Hour
  if (edit_field == 0) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_WHITE);
  if (now.hour() < 10) tft.print("0");
  tft.print(now.hour());
  
  tft.setTextColor(TFT_WHITE);
  tft.print(":");
  
  // Minute
  if (edit_field == 1) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_WHITE);
  if (now.minute() < 10) tft.print("0");
  tft.print(now.minute());
  
  tft.setTextColor(TFT_WHITE);
  tft.print(":");
  
  // Second
  if (edit_field == 2) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_WHITE);
  if (now.second() < 10) tft.print("0");
  tft.print(now.second());
  
  // Date
  tft.setTextSize(2);
  tft.setCursor(50, 120);
  
  // Year
  if (edit_field == 3) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_CYAN);
  tft.print(now.year());
  
  tft.setTextColor(TFT_CYAN);
  tft.print("-");
  
  // Month
  if (edit_field == 4) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_CYAN);
  if (now.month() < 10) tft.print("0");
  tft.print(now.month());
  
  tft.setTextColor(TFT_CYAN);
  tft.print("-");
  
  // Day
  if (edit_field == 5) tft.setTextColor(TFT_YELLOW);
  else tft.setTextColor(TFT_CYAN);
  if (now.day() < 10) tft.print("0");
  tft.print(now.day());
}

void checkScheduledZones() {
  DateTime now = rtc.now();
  
  if (now.day() != last_day) {
    for (int i = 0; i < 8; i++) {
      zones[i].ran_today = false;
    }
    last_day = now.day();
    Serial.println("New day - reset all zone schedules");
  }
  
  for (int i = 0; i < 8; i++) {
    if (zones[i].enabled && !zones[i].active && !zones[i].ran_today) {
      if (now.hour() == zones[i].start_hour && now.minute() == zones[i].start_minute) {
        startZone(i);
      }
    }
  }
}

void startZone(int zone) {
  zones[zone].active = true;
  zones[zone].start_time = millis();
  zones[zone].ran_today = true;
  updateRelays();
  DateTime now = rtc.now();
  Serial.print("Started zone ");
  Serial.print(zone + 1);
  Serial.print(" at ");
  Serial.print(now.hour());
  Serial.print(":");
  Serial.println(now.minute());
}

void stopZone(int zone) {
  zones[zone].active = false;
  updateRelays();
  Serial.print("Stopped zone ");
  Serial.println(zone + 1);
}

void stopAllZones() {
  for (int i = 0; i < 8; i++) {
    zones[i].active = false;
  }
  updateRelays();
}

void updateRunningZones() {
  for (int i = 0; i < 8; i++) {
    if (zones[i].active) {
      unsigned long elapsed = (millis() - zones[i].start_time) / 1000;
      unsigned long total_seconds = (unsigned long)zones[i].duration_minutes * 60;
      if (elapsed >= total_seconds) {
        stopZone(i);
      }
    }
  }
}

void loop() {
  btn1_pressed = (digitalRead(BUTTON_1) == LOW);
  btn2_pressed = (digitalRead(BUTTON_2) == LOW);
  btn3_pressed = (digitalRead(BUTTON_3) == LOW);
  up_pressed = (digitalRead(BUTTON_UP) == LOW);
  down_pressed = (digitalRead(BUTTON_DOWN) == LOW);
  left_pressed = (digitalRead(BUTTON_LEFT) == LOW);
  right_pressed = (digitalRead(BUTTON_RIGHT) == LOW);
  
  bool needs_full_redraw = false;
  bool needs_list_update = false;
  
  if ((current_mode == IDLE || current_mode == RUNNING) && millis() - last_check_time > 5000) {
    checkScheduledZones();
    updateRunningZones();
    
    if (zonesChanged()) {
      updateZoneList();
    }
    
    last_check_time = millis();
  }
  
  if (current_mode == IDLE || current_mode == RUNNING) {
    updateStatusDisplay();
  }
  
  switch (current_mode) {
    case IDLE:
    case RUNNING:
      if (btn1_pressed && !btn1_prev) {
        current_mode = EDIT_MODE;
        edit_zone = 0;
        needs_full_redraw = true;
      }
      if (btn2_pressed && !btn2_prev) {
        current_mode = SET_CLOCK_MODE;
        edit_field = 0;
        needs_full_redraw = true;
      }
      if (btn3_pressed && !btn3_prev) {
        current_mode = MANUAL_MODE;
        edit_zone = 0;
        needs_full_redraw = true;
      }
      break;
      
    case EDIT_MODE:
      if (up_pressed && !up_prev) {
        edit_zone--;
        if (edit_zone < 0) edit_zone = 7;
        needs_list_update = true;
      }
      if (down_pressed && !down_prev) {
        edit_zone++;
        if (edit_zone > 7) edit_zone = 0;
        needs_list_update = true;
      }
      if (btn1_pressed && !btn1_prev) {
        zones[edit_zone].enabled = !zones[edit_zone].enabled;
        needs_list_update = true;
      }
      if (btn2_pressed && !btn2_prev) {
        current_mode = EDIT_TIME_MODE;
        needs_full_redraw = true;
      }
      if (btn3_pressed && !btn3_prev) {
        current_mode = IDLE;
        needs_full_redraw = true;
      }
      
      if (needs_list_update) {
        updateEditZoneList();
        needs_list_update = false;
      }
      break;
      
    case EDIT_TIME_MODE:
      if (up_pressed && !up_prev) {
        edit_zone--;
        if (edit_zone < 0) edit_zone = 7;
        needs_list_update = true;
      }
      if (down_pressed && !down_prev) {
        edit_zone++;
        if (edit_zone > 7) edit_zone = 0;
        needs_list_update = true;
      }
      if (left_pressed && !left_prev) {
        if (zones[edit_zone].start_minute >= 5) {
          zones[edit_zone].start_minute -= 5;
        } else if (zones[edit_zone].start_hour > 0) {
          zones[edit_zone].start_hour--;
          zones[edit_zone].start_minute = 55;
        } else if (zones[edit_zone].duration_minutes > 5) {
          zones[edit_zone].duration_minutes -= 5;
        }
        needs_list_update = true;
      }
      if (right_pressed && !right_prev) {
        if (zones[edit_zone].start_minute <= 50) {
          zones[edit_zone].start_minute += 5;
        } else if (zones[edit_zone].start_hour < 23) {
          zones[edit_zone].start_hour++;
          zones[edit_zone].start_minute = 0;
        } else if (zones[edit_zone].duration_minutes < 60) {
          zones[edit_zone].duration_minutes += 5;
        }
        needs_list_update = true;
      }
      if (btn3_pressed && !btn3_prev) {
        current_mode = EDIT_MODE;
        needs_full_redraw = true;
      }
      
      if (needs_list_update) {
        updateEditTimeZoneList();
        needs_list_update = false;
      }
      break;
      
    case MANUAL_MODE:
      if (up_pressed && !up_prev) {
        edit_zone--;
        if (edit_zone < 0) edit_zone = 7;
        needs_list_update = true;
      }
      if (down_pressed && !down_prev) {
        edit_zone++;
        if (edit_zone > 7) edit_zone = 0;
        needs_list_update = true;
      }
      if (btn1_pressed && !btn1_prev) {
        manual_override[edit_zone] = !manual_override[edit_zone];
        updateRelays();
        needs_list_update = true;
      }
      if (btn2_pressed && !btn2_prev) {
        for (int i = 0; i < 8; i++) {
          manual_override[i] = false;
        }
        updateRelays();
        needs_list_update = true;
      }
      if (btn3_pressed && !btn3_prev) {
        for (int i = 0; i < 8; i++) {
          manual_override[i] = false;
        }
        updateRelays();
        current_mode = IDLE;
        needs_full_redraw = true;
      }
      
      if (needs_list_update) {
        updateManualZoneList();
        needs_list_update = false;
      }
      break;
      
    case SET_CLOCK_MODE:
      {
        DateTime now = rtc.now();
        int h = now.hour();
        int m = now.minute();
        int s = now.second();
        int y = now.year();
        int mo = now.month();
        int d = now.day();
        bool time_changed = false;
        
        if (left_pressed && !left_prev) {
          edit_field--;
          if (edit_field < 0) edit_field = 5;
          needs_list_update = true;
        }
        if (right_pressed && !right_prev) {
          edit_field++;
          if (edit_field > 5) edit_field = 0;
          needs_list_update = true;
        }
        if (up_pressed && !up_prev) {
          if (edit_field == 0) { h++; if (h > 23) h = 0; }
          if (edit_field == 1) { m++; if (m > 59) m = 0; }
          if (edit_field == 2) { s++; if (s > 59) s = 0; }
          if (edit_field == 3) { y++; if (y > 2099) y = 2000; }
          if (edit_field == 4) { mo++; if (mo > 12) mo = 1; }
          if (edit_field == 5) { 
            d++; 
            int max_days = getDaysInMonth(mo, y);
            if (d > max_days) d = 1; 
          }
          time_changed = true;
        }
        if (down_pressed && !down_prev) {
          if (edit_field == 0) { h--; if (h < 0) h = 23; }
          if (edit_field == 1) { m--; if (m < 0) m = 59; }
          if (edit_field == 2) { s--; if (s < 0) s = 59; }
          if (edit_field == 3) { y--; if (y < 2000) y = 2099; }
          if (edit_field == 4) { mo--; if (mo < 1) mo = 12; }
          if (edit_field == 5) { 
            d--; 
            if (d < 1) d = getDaysInMonth(mo, y);
          }
          time_changed = true;
        }
        
        if (time_changed) {
          rtc.adjust(DateTime(y, mo, d, h, m, s));
          needs_list_update = true;
        }
        
        if (btn1_pressed && !btn1_prev) {
          current_mode = IDLE;
          needs_full_redraw = true;
        }
        
        if (needs_list_update) {
          updateClockDisplay();
          needs_list_update = false;
        }
      }
      break;
  }
  
  btn1_prev = btn1_pressed;
  btn2_prev = btn2_pressed;
  btn3_prev = btn3_pressed;
  up_prev = up_pressed;
  down_prev = down_pressed;
  left_prev = left_pressed;
  right_prev = right_pressed;
  
  if (needs_full_redraw) {
    switch (current_mode) {
      case IDLE:
      case RUNNING:
        drawMainScreen();
        break;
      case EDIT_MODE:
        drawEditScreen();
        break;
      case EDIT_TIME_MODE:
        drawEditTimeScreen();
        break;
      case MANUAL_MODE:
        drawManualScreen();
        break;
      case SET_CLOCK_MODE:
        drawSetClockScreen();
        break;
    }
  }
  
  delay(50);
}