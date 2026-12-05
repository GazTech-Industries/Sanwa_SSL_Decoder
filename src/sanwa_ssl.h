/*
* Gaz Tech Industries
* Sanwa SSL receiver decoder
*
* Protocol reverse engineered on rockcrawler.de:
* https://www.rockcrawler.de/thread/53096-sanwa-ssl-protokoll-reverse-engineered/
*
* Frame (10 bytes, 115200 8N1, idle high, not inverted):
*   [0]     header, 0x01 or 0x02 (meaning of 0x02 unknown; a real Sanwa radio
*           capture sends it on ~5% of frames, with normal channel data)
*   [1..8]  CH1..CH4 as big-endian uint16 pulse widths in microseconds
*   [9]     sum of bytes [0..8], low 8 bits
*/

#ifndef GAZ_TECH_INDUSTRIES_SSL_SRC_SANWA_SSL_H_
#define GAZ_TECH_INDUSTRIES_SSL_SRC_SANWA_SSL_H_

#if defined(ARDUINO)
#include <Arduino.h>
#else
#include <cstddef>
#include <cstdint>
#include "core/core.h"
#endif

namespace gti {

struct SslData {
  static constexpr int8_t NUM_CH = 4;
  /* Pulse width in microseconds, e.g. 1500 = centre */
  uint16_t ch[NUM_CH];
};

class SslRx {
 public:
  /* On ESP32 this uses the UART's default pins for the chip */
  explicit SslRx(HardwareSerial *bus) : uart_(bus) {}
  #if defined(ESP32)
  /* Receive-only by default: no TX pin is claimed unless one is given */
  SslRx(HardwareSerial *bus, const int8_t rxpin, const int8_t txpin = -1)
      : uart_(bus), rxpin_(rxpin), txpin_(txpin) {}
  #endif
  void Begin();
  /* Returns true if at least one new valid frame was decoded */
  bool Read();
  inline SslData data() const {return data_;}
  /* Count of rejected 10-byte candidates (bad checksum, out-of-range
  * channel, or misalignment while syncing). A steadily rising count
  * points at wiring, baud rate or noise problems. */
  inline uint32_t bad_frames() const {return bad_frames_;}

 private:
  /* Communication */
  HardwareSerial *uart_;
  #if defined(ESP32)
  int8_t rxpin_ = -1, txpin_ = -1;
  #endif
  static constexpr int32_t BAUD_ = 115200;
  /* SSL message defs */
  static constexpr int8_t FRAME_LEN_ = 10;
  /* Header bytes seen on real hardware: mostly 0x01, sometimes 0x02 */
  static constexpr uint8_t HEADER_ = 0x01;
  static constexpr uint8_t HEADER_ALT_ = 0x02;
  static inline bool IsHeader(const uint8_t b) {
    return (b == HEADER_) || (b == HEADER_ALT_);
  }
  /*
  * Plausibility limits for a channel value. These are loose on purpose:
  * a real capture had the throttle channel swing from 258 to 1325, so a
  * tighter lower bound throws away genuine frames at full brake. Frame
  * alignment comes from the gap and the checksum, not from this range.
  */
  static constexpr uint16_t MIN_PULSE_US_ = 100;
  static constexpr uint16_t MAX_PULSE_US_ = 2500;
  /*
  * Line idle time that marks a frame boundary. Bytes within a frame are
  * back to back (~87 us each at 115200), so this is ~6 byte times. If the
  * real inter-frame gap is shorter, gap sync simply never triggers and the
  * content checks do all the work.
  */
  static constexpr uint32_t GAP_US_ = 500;
  /* Parsing state */
  uint8_t buf_[FRAME_LEN_];
  int8_t len_ = 0;
  bool gap_ = false;
  uint32_t last_byte_us_ = 0;
  uint32_t bad_frames_ = 0;
  /* Data */
  SslData data_ = {};
  bool Parse(const uint8_t byte);
  bool Decode(SslData *out) const;
  void Resync();
};

}  // namespace gti

#endif  // GAZ_TECH_INDUSTRIES_SSL_SRC_SANWA_SSL_H_
