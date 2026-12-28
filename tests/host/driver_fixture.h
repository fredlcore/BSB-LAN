// Shared setup for the tests of BSB::Send(): a bus at address 0x42 querying
// destination 0 for command 0x053D0064, on the simulated UART of the stubs.
#ifndef DRIVER_FIXTURE_H
#define DRIVER_FIXTURE_H

#include <stdio.h>

#include "BSB/bsb.h"
#include "telegrams.h"

const uint8_t kOwnAddr = 0x42;
const uint8_t kDest = 0x00;
const uint32_t kCmd = 0x053D0064;
const uint8_t kQur = 0x06;  // query
const uint8_t kAns = 0x07;  // answer to a query
const uint8_t kPayload[] = {0x00, 0x01, 0x2C};

const uint32_t kMs = 1000;
// randomValue = 1: random(1, 20) + 3 + 59 ms of free bus before sending.
const uint32_t kFreeBusWaitUs = 63 * kMs;
// delay(146) after bus activity or a collision.
const uint32_t kBackoffUs = 146 * kMs;
// End of the 11-byte BSB query sent on an idle bus.
const uint32_t kQueryEndUs = kFreeBusWaitUs + 11 * fake::kByteUs;

struct Bench {
  BSB bus{19, 18};  // Serial1 pins on the Due
  byte rx[33] = {};
  byte tx[33] = {};
  uint32_t startUs = 0;

  Bench() {
    fake::reset();
    fake::randomValue = 1;
    bus.setBusType(BUS_BSB, kOwnAddr, kDest);
    bus.enableInterface();
  }

  int8_t send(uint8_t type = kQur) {
    startUs = fake::nowUs();
    return bus.Send(type, kCmd, rx, tx);
  }

  uint32_t elapsedUs() const { return fake::nowUs() - startUs; }

  Telegram received(size_t n) const { return Telegram(rx, rx + n); }
};

inline Telegram ourReply() { return bsbAnswer(kDest, kOwnAddr, kAns, kCmd, kPayload, sizeof(kPayload)); }

inline void schedule(uint32_t atUs, const Telegram& t) { fake::scheduleTelegram(atUs, t.data(), t.size()); }

inline Telegram transmitted() {
  Telegram t;
  for (const fake::TxByte& b : fake::txLog) t.push_back(b.logical);
  return t;
}

// The query BSB::Send() builds for kCmd: the first two command bytes are swapped.
inline Telegram expectedQuery() {
  Telegram t = {0xDC, 0xC2, 0x00, 0x0B, 0x06, 0x3D, 0x05, 0x00, 0x64};
  uint16_t crc = crcBsb(t.data(), t.size());
  t.push_back(crc >> 8);
  t.push_back(crc & 0xFF);
  return t;
}

inline bool withinMs(uint32_t us, uint32_t fromMs, uint32_t toMs) {
  bool ok = us >= fromMs * kMs && us < toMs * kMs;
  if (!ok) printf("  observed %u us, expected [%u, %u) ms\n", us, fromMs, toMs);
  return ok;
}

#endif
