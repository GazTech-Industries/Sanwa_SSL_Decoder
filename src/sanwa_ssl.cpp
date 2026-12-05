/*
* Gaz Tech Industries
* Sanwa SSL receiver decoder
*
* Frame sync
* ----------
* 0x01 also turns up in channel and checksum bytes, so the header alone
* cannot find frame boundaries. Two mechanisms are combined:
*
* 1. Inter-frame gap (what the protocol write-up recommends). A polled UART
*    cannot timestamp bytes on arrival, but a gap can still be proven: if
*    the RX buffer is empty and nothing has been read for GAP_US_, the line
*    has been idle at least that long, so the next byte starts a frame.
*    This only works when Read() happens to be called during the gap.
*    On ESP32 the UART driver hands bytes over only after the line has been
*    idle for its RX timeout (1 symbol by default), so each frame becomes
*    available in one piece and the reasoning still holds.
*
* 2. Frame content. A frame must start with a header byte (0x01 or 0x02),
*    match its checksum and have plausible channel values. After a good
*    frame the next byte is taken as the next header. After a bad one the
*    decoder slides to the next header byte already in the buffer, so a
*    real frame is never thrown away.
*
* Content alone can lock onto the wrong alignment when the sticks are held
* perfectly still (the stream then repeats every 10 bytes, and a shifted
* window can be a valid frame too). It is rare, and it clears the moment any
* value changes or a gap is observed.
*/

#include "sanwa_ssl.h"  // NOLINT
#if defined(ARDUINO)
#include <Arduino.h>
#else
#include <cstddef>
#include <cstdint>
#include "core/core.h"
#endif

namespace gti {

void SslRx::Begin() {
  #if defined(ESP32)
  uart_->begin(BAUD_, SERIAL_8N1, rxpin_, txpin_);
  #else
  uart_->begin(BAUD_, SERIAL_8N1);
  #endif
  /* Drop anything already buffered and start hunting for a header */
  while (uart_->available() > 0) {
    uart_->read();
  }
  len_ = 0;
  gap_ = false;
  last_byte_us_ = micros();
}

bool SslRx::Read() {
  /* Sample the clock before checking the buffer, so a byte landing between
  * the two calls can't be mistaken for one that arrived after a gap. */
  const uint32_t now = micros();
  if ((uart_->available() <= 0) && (now - last_byte_us_ >= GAP_US_)) {
    gap_ = true;
  }
  /* Consume everything available so data() holds the newest frame */
  bool new_data = false;
  while (uart_->available() > 0) {
    const uint8_t byte = static_cast<uint8_t>(uart_->read());
    last_byte_us_ = micros();
    if (gap_) {
      gap_ = false;
      if (len_ > 0) {
        /* A frame was cut short; whatever was collected is stale */
        bad_frames_++;
        len_ = 0;
      }
    }
    if (Parse(byte)) {
      new_data = true;
    }
  }
  return new_data;
}

bool SslRx::Parse(const uint8_t byte) {
  if ((len_ == 0) && !IsHeader(byte)) {
    return false;
  }
  buf_[len_++] = byte;
  if (len_ < FRAME_LEN_) {
    return false;
  }
  SslData frame;
  if (Decode(&frame)) {
    data_ = frame;
    len_ = 0;
    return true;
  }
  bad_frames_++;
  Resync();
  return false;
}

bool SslRx::Decode(SslData *out) const {
  if (!IsHeader(buf_[0])) {
    return false;
  }
  uint8_t sum = 0;
  for (int8_t i = 0; i < FRAME_LEN_ - 1; i++) {
    sum += buf_[i];
  }
  if (sum != buf_[FRAME_LEN_ - 1]) {
    return false;
  }
  for (int8_t i = 0; i < SslData::NUM_CH; i++) {
    uint16_t pulse = static_cast<uint16_t>(buf_[1 + 2 * i] << 8 |
                                           buf_[2 + 2 * i]);
    if ((pulse < MIN_PULSE_US_) || (pulse > MAX_PULSE_US_)) {
      return false;
    }
    out->ch[i] = pulse;
  }
  return true;
}

/* Slide to the next header byte in the buffer, keeping the bytes after it */
void SslRx::Resync() {
  for (int8_t i = 1; i < FRAME_LEN_; i++) {
    if (IsHeader(buf_[i])) {
      len_ = FRAME_LEN_ - i;
      for (int8_t j = 0; j < len_; j++) {
        buf_[j] = buf_[i + j];
      }
      return;
    }
  }
  len_ = 0;
}

}  // namespace gti
