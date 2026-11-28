/*
* Minimal stand-in for the Arduino HardwareSerial API, so the decoder can be
* built and tested on a desktop compiler. Not used in Arduino builds.
*/

#ifndef GAZ_TECH_INDUSTRIES_SSL_TEST_CORE_CORE_H_
#define GAZ_TECH_INDUSTRIES_SSL_TEST_CORE_CORE_H_

#include <cstdint>
#include <deque>

#define SERIAL_8N1 0x06

/* Test-controlled clock: tests set FakeMicros() to move time */
inline uint32_t &FakeMicros() {
  static uint32_t t = 0;
  return t;
}
inline uint32_t micros() {return FakeMicros();}

class HardwareSerial {
 public:
  void begin(unsigned long baud, uint8_t config) {
    baud_ = baud;
    config_ = config;
  }
  int available() {return static_cast<int>(rx_.size());}
  int read() {
    if (rx_.empty()) {return -1;}
    uint8_t b = rx_.front();
    rx_.pop_front();
    return b;
  }
  /* Test helpers */
  void Inject(const uint8_t *data, size_t len) {
    rx_.insert(rx_.end(), data, data + len);
  }
  unsigned long baud_ = 0;
  uint8_t config_ = 0;

 private:
  std::deque<uint8_t> rx_;
};

#endif  // GAZ_TECH_INDUSTRIES_SSL_TEST_CORE_CORE_H_
