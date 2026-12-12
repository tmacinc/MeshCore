#include <Arduino.h>
#include "target.h"
#include <helpers/ArduinoHelpers.h>

#ifndef PIN_USER_BTN
  #define PIN_USER_BTN (-1)   // e.g. L76K GPS build: D0 is the GNSS standby pin
#endif

#ifdef DISPLAY_CLASS
  DISPLAY_CLASS display;
  MomentaryButton user_btn(PIN_USER_BTN, 1000, true, true);
  UITask ui_task(&board, &display);
#endif

XiaoNrf52Board board;

RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);

WRAPPER_CLASS radio_driver(radio, board);

VolatileRTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);

#if ENV_INCLUDE_GPS
  #include <helpers/sensors/MicroNMEALocationProvider.h>
  // upstream v1.19: the provider takes a GPS driver (pins from PIN_GPS_TX/RX, PIN_GPS_EN)
  NmeaGpsDriver gps_driver(Serial1);
  MicroNMEALocationProvider nmea(gps_driver, &rtc_clock);
  EnvironmentSensorManager sensors = EnvironmentSensorManager(nmea);
#else
  EnvironmentSensorManager sensors;
#endif

bool radio_init() {
#ifndef NO_I2C_BUS
  rtc_clock.begin(Wire);   // probe for an I2C RTC; falls back to the volatile clock
#endif

  return radio.std_init(&SPI);
}

mesh::LocalIdentity radio_new_identity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng); // create new random identity
}