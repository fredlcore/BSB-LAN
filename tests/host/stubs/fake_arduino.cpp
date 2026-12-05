#include "Arduino.h"

#include <algorithm>

DebugSerial Serial;
FakeSerial Serial1;

namespace fake {

long randomValue = -1;
std::string debugOutput;
std::vector<TxByte> txLog;

namespace {

struct RxByte {
  uint32_t atUs;  // when the byte becomes available
  uint8_t uart;
};

uint32_t clockUs = 0;
std::vector<RxByte> rxQueue;  // sorted by atUs
bool echo = true;
int echoCorruptions = 0;
uint32_t txIdleAtUs = 0;  // end of the last byte written
uint32_t busyFromUs = 0;
uint32_t busyToUs = 0;
volatile uint32_t rxPort = 1;  // RX pin level, refreshed on every read

void queueRx(uint32_t atUs, uint8_t uart) {
  auto pos = std::upper_bound(rxQueue.begin(), rxQueue.end(), atUs,
                              [](uint32_t t, const RxByte& b) { return t < b.atUs; });
  rxQueue.insert(pos, {atUs, uart});
}

size_t readyCount() {
  size_t n = 0;
  while (n < rxQueue.size() && rxQueue[n].atUs <= clockUs) n++;
  return n;
}

}  // namespace

void reset() {
  clockUs = 0;
  randomValue = -1;
  debugOutput.clear();
  txLog.clear();
  rxQueue.clear();
  echo = true;
  echoCorruptions = 0;
  txIdleAtUs = 0;
  busyFromUs = 0;
  busyToUs = 0;
}

uint32_t nowUs() { return clockUs; }

void scheduleTelegram(uint32_t atUs, const uint8_t* logical, size_t n) {
  for (size_t i = 0; i < n; i++) queueRx(atUs + i * kByteUs, logical[i] ^ 0xFF);
}

void setEcho(bool on) { echo = on; }

void corruptEchoOfNextTransmissions(int n) { echoCorruptions = n; }

void setRxBusyBetween(uint32_t fromUs, uint32_t toUs) {
  busyFromUs = fromUs;
  busyToUs = toUs;
}

}  // namespace fake

unsigned long millis() {
  fake::clockUs += 10;
  return fake::clockUs / 1000;
}

void delay(unsigned long ms) { fake::clockUs += ms * 1000; }

void delayMicroseconds(unsigned int us) { fake::clockUs += us; }

long random(long min, long) { return fake::randomValue < 0 ? min : fake::randomValue; }

void pinMode(uint8_t, uint8_t) {}

void digitalWrite(uint8_t, uint8_t) {}

uint8_t digitalPinToPort(uint8_t) { return 0; }

uint32_t digitalPinToBitMask(uint8_t) { return 1; }

volatile uint32_t* portInputRegister(uint8_t) {
  bool busy = fake::clockUs >= fake::busyFromUs && fake::clockUs < fake::busyToUs;
  fake::rxPort = busy ? 0 : 1;
  return &fake::rxPort;
}

size_t Print::write(const uint8_t* buffer, size_t size) {
  size_t n = 0;
  while (size--) n += write(*buffer++);
  return n;
}

size_t Print::print(const char* s) { return write(reinterpret_cast<const uint8_t*>(s), strlen(s)); }

size_t Print::print(unsigned char n, int base) { return printNumber(n, base); }

size_t Print::print(int n, int base) { return print(long(n), base); }

size_t Print::print(unsigned int n, int base) { return printNumber(n, base); }

size_t Print::print(long n, int base) {
  if (base == DEC && n < 0) return write('-') + printNumber(0UL - (unsigned long)n, base);
  return printNumber((unsigned long)n, base);
}

size_t Print::print(unsigned long n, int base) { return printNumber(n, base); }

size_t Print::println() { return print("\r\n"); }

size_t Print::println(const char* s) { return print(s) + println(); }

size_t Print::printNumber(unsigned long n, int base) {
  char buf[8 * sizeof(n) + 1];
  char* p = buf + sizeof(buf);
  *--p = '\0';
  do {
    unsigned digit = n % base;
    *--p = digit < 10 ? '0' + digit : 'A' + digit - 10;
    n /= base;
  } while (n);
  return print(p);
}

size_t DebugSerial::write(uint8_t c) {
  fake::debugOutput += char(c);
  return 1;
}

void FakeSerial::begin(unsigned long, uint32_t) {}

void FakeSerial::end() {}

int FakeSerial::available() { return int(fake::readyCount()); }

int FakeSerial::read() {
  if (fake::readyCount() == 0) return -1;
  uint8_t b = fake::rxQueue.front().uart;
  fake::rxQueue.erase(fake::rxQueue.begin());
  return b;
}

int FakeSerial::peek() { return fake::readyCount() == 0 ? -1 : fake::rxQueue.front().uart; }

size_t FakeSerial::write(uint8_t c) {
  using namespace fake;
  // A byte sent after at least one byte time of silence starts a new telegram.
  bool newTelegram = txLog.empty() || clockUs >= txIdleAtUs + kByteUs;
  uint32_t start = std::max(clockUs, txIdleAtUs);
  txIdleAtUs = start + kByteUs;
  txLog.push_back({start, uint8_t(c ^ 0xFF)});
  if (echo) {
    uint8_t back = c;
    if (newTelegram && echoCorruptions > 0) {
      back ^= 0xFF;
      echoCorruptions--;
    }
    queueRx(txIdleAtUs, back);
  }
  return 1;
}

void FakeSerial::flush() { fake::clockUs = std::max(fake::clockUs, fake::txIdleAtUs); }
