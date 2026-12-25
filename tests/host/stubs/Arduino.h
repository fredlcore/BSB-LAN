// Minimal Arduino API for host-side tests of BSB_LAN/src/BSB/bsb.cpp.
// Time is simulated in microseconds; nothing here sleeps for real.
#ifndef FAKE_ARDUINO_H
#define FAKE_ARDUINO_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

typedef uint8_t byte;
typedef bool boolean;

#define OUTPUT 1
#define DEC 10
#define HEX 16
#define SERIAL_8O1 0x3B
#define F(x) (x)

unsigned long millis();  // advances the simulated clock by 10 us per call
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
long random(long min, long max);  // returns fake::randomValue
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t value);

// The RX pin of the bus, read the way bsb.cpp does it on the Due. The level
// (1 = bus free, 0 = bus pulled low) is driven only by fake::setRxBusyBetween().
uint8_t digitalPinToPort(uint8_t pin);
uint32_t digitalPinToBitMask(uint8_t pin);
volatile uint32_t* portInputRegister(uint8_t port);

class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t* buffer, size_t size);
  virtual void flush() {}
  size_t print(const char* s);
  size_t print(unsigned char n, int base = DEC);
  size_t print(int n, int base = DEC);
  size_t print(unsigned int n, int base = DEC);
  size_t print(long n, int base = DEC);
  size_t print(unsigned long n, int base = DEC);
  size_t println();
  size_t println(const char* s);

 private:
  size_t printNumber(unsigned long n, int base);
};

class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
};

// Debug console: everything printed lands in fake::debugOutput.
class DebugSerial : public Print {
 public:
  using Print::write;
  size_t write(uint8_t c) override;
};

// Bus UART at 4800 baud, 8O1: one byte every fake::kByteUs on the wire.
// UART-level bytes are the logical bus bytes inverted (^ 0xFF), as on the
// BSB/LPB adapter. Received bytes come from fake::scheduleTelegram() and, when
// echo is on, from our own transmissions.
class FakeSerial : public Stream {
 public:
  using Print::write;
  void begin(unsigned long baud, uint32_t config = SERIAL_8O1);
  void end();
  int available() override;
  int read() override;
  int peek() override;
  size_t write(uint8_t c) override;  // queues the byte after the previous one
  void flush() override;             // advances the clock to the end of transmission
};

extern DebugSerial Serial;
extern FakeSerial Serial1;

namespace fake {

// 11 bits (start, 8 data, parity, stop) at 4800 baud.
const uint32_t kByteUs = 2292;

struct TxByte {
  uint32_t atUs;    // start of the byte on the wire
  uint8_t logical;  // UART byte ^ 0xFF (PPS bytes, sent uninverted, appear inverted)
};

extern long randomValue;           // returned by random(); -1 means "the lower bound"
extern std::string debugOutput;    // everything printed to Serial
extern std::vector<TxByte> txLog;  // every byte written to Serial1

// Clock at 0, bus free and quiet, echo on, logs cleared, randomValue = -1.
void reset();
uint32_t nowUs();
// Queues logical bytes on RX, the first available at atUs, then one every kByteUs.
void scheduleTelegram(uint32_t atUs, const uint8_t* logical, size_t n);
// Echo each transmitted byte back on RX at the end of its transmission.
void setEcho(bool on);
// Flip the first echoed byte of each of the next n telegrams (bus collision).
void corruptEchoOfNextTransmissions(int n);
// The RX pin reads 0 (bus pulled low) for fromUs <= now < toUs.
void setRxBusyBetween(uint32_t fromUs, uint32_t toUs);

}  // namespace fake

#endif
