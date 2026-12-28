// Characterization of BSB::Send() as it behaves today: bus arbitration,
// collision retry, reply matching and the 3 s reply window. These tests must
// keep passing, unchanged, while no wait hook is registered.
//
// The simulation is deterministic, so timings are pinned to within 1-2 ms of
// the observed values; the plan's looser windows are kept in comments.
//
// The host build compiles the non-ESP32 branches of bsb.cpp (the Due path),
// where _send() calls flush() after every byte. On ESP32 the bytes are queued
// without that per-byte flush, but the UART still sends them back to back at
// 4800 baud and the flush() after the loop waits for the last one: the bytes
// on the wire, their timing and the start of the echo check are the same in
// both branches. The other ESP32-only code only configures the UART (pins, RX
// FIFO threshold and timeout).
#include "driver_fixture.h"
#include "test.h"

namespace {

const uint8_t kIq1 = 0x12;  // internal query type 1
const uint8_t kIa1 = 0x13;  // answer to an IQ1
// End of the 15-byte LPB query sent on an idle bus.
const uint32_t kLpbQueryEndUs = kFreeBusWaitUs + 15 * fake::kByteUs;

Telegram ourLpbReply() { return lpbAnswer(kDest, kOwnAddr, kAns, kCmd, kPayload, sizeof(kPayload)); }

}  // namespace

TEST(normal_reply_returns_ok) {
  Bench b;
  Telegram reply = ourReply();
  schedule(kQueryEndUs + 100 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
  // Plan: < 500 ms. Observed 220.2 ms: the 14-byte reply starts at 188.2 ms.
  CHECK(withinMs(b.elapsedUs(), 219, 222));
  CHECK_EQ(transmitted(), expectedQuery());
  // Even on an idle bus, the driver watches it for the whole free-bus wait first.
  CHECK(!fake::txLog.empty() && withinMs(fake::txLog[0].atUs, 63, 64));
}

TEST(no_reply_returns_nomatch_after_3000ms) {
  Bench b;

  CHECK_EQ(b.send(), BUS_NOMATCH);
  // Plan: [3000, 3300) ms. Observed 3088.1 ms: 88.2 ms of query, then 3000 ms.
  CHECK(withinMs(b.elapsedUs(), 3087, 3090));
}

TEST(busy_bus_returns_notfree_without_transmitting) {
  Bench b;
  fake::setRxBusyBetween(0, UINT32_MAX);

  CHECK_EQ(b.send(), BUS_NOTFREE);
  CHECK(fake::txLog.empty());
  // Plan: [1000, 1300) ms. Observed 1022.2 ms: the 1 s limit is only checked
  // before each attempt, so the driver gives up after 7 backoffs of 146 ms.
  CHECK(withinMs(b.elapsedUs(), 1021, 1024));
}

TEST(bus_busy_then_free_transmits_after_backoff) {
  Bench b;
  fake::setRxBusyBetween(0, 100 * kMs);
  // One backoff, then a full free-bus wait and the query.
  schedule(kBackoffUs + kQueryEndUs + 100 * kMs, ourReply());

  CHECK_EQ(b.send(), BUS_OK);
  // Plan: >= 146 + 63 ms. Observed 209.0 ms.
  CHECK(!fake::txLog.empty() && withinMs(fake::txLog[0].atUs, 209, 210));
}

TEST(collision_retransmits_telegram) {
  Bench b;
  fake::corruptEchoOfNextTransmissions(1);
  // First query, backoff, then a full free-bus wait and the query again.
  schedule(kQueryEndUs + kBackoffUs + kQueryEndUs + 100 * kMs, ourReply());

  CHECK_EQ(b.send(), BUS_OK);
  Telegram query = expectedQuery();
  Telegram twice = query;
  twice.insert(twice.end(), query.begin(), query.end());
  CHECK_EQ(transmitted(), twice);
  if (fake::txLog.size() == twice.size()) {
    uint32_t firstEndUs = fake::txLog[query.size() - 1].atUs + fake::kByteUs;
    // Plan: >= 146 ms. Observed 208.8 ms: the 146 ms backoff, then the 63 ms
    // free-bus wait, which millis() ends on a millisecond boundary.
    CHECK(withinMs(fake::txLog[query.size()].atUs - firstEndUs, 208, 210));
  }
}

TEST(late_reply_inside_window_is_accepted) {
  Bench b;
  schedule(kQueryEndUs + 2900 * kMs, ourReply());

  CHECK_EQ(b.send(), BUS_OK);
}

TEST(reply_after_window_is_ignored) {
  Bench b;
  schedule(kQueryEndUs + 3100 * kMs, ourReply());

  CHECK_EQ(b.send(), BUS_NOMATCH);
}

TEST(bad_crc_frame_is_skipped) {
  Bench b;
  Telegram reply = ourReply();
  Telegram bad = reply;
  bad.back() ^= 0x01;
  schedule(kQueryEndUs + 50 * kMs, bad);
  schedule(kQueryEndUs + 200 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(truncated_frame_is_skipped) {
  Bench b;
  Telegram reply = ourReply();
  Telegram truncated(reply.begin(), reply.begin() + 6);
  uint32_t truncatedAtUs = kQueryEndUs + 50 * kMs;
  schedule(truncatedAtUs, truncated);
  schedule(truncatedAtUs + 6 * fake::kByteUs + 50 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(foreign_frame_is_skipped) {
  Bench b;
  Telegram reply = ourReply();
  schedule(kQueryEndUs + 50 * kMs, bsbAnswer(kDest, 0x7F, kAns, kCmd, kPayload, sizeof(kPayload)));
  schedule(kQueryEndUs + 150 * kMs, bsbAnswer(kDest, kOwnAddr, kAns, kCmd + 1, kPayload, sizeof(kPayload)));
  schedule(kQueryEndUs + 250 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(fifteen_foreign_frames_end_wait) {
  Bench b;
  Telegram foreign = bsbAnswer(kDest, 0x7F, kAns, kCmd, kPayload, sizeof(kPayload));
  uint32_t lastAtUs = 0;
  for (int k = 0; k < 15; k++) {
    lastAtUs = kQueryEndUs + 50 * kMs + k * 60 * kMs;
    schedule(lastAtUs, foreign);
  }

  CHECK_EQ(b.send(), BUS_NOMATCH);
  // The 15th valid frame, not the 3 s timeout, ends the wait.
  CHECK(fake::nowUs() > lastAtUs);
  // Plan: < 3000 ms. Observed 1010.2 ms: the 15th frame starts at 978.2 ms.
  CHECK(withinMs(b.elapsedUs(), 1009, 1012));
}

TEST(iq1_reply_matches_on_type) {
  Bench b;
  // Matched on destination and type alone: the command bytes do not matter.
  Telegram reply = bsbAnswer(kDest, kOwnAddr, kIa1, 0x00000000, kPayload, sizeof(kPayload));
  schedule(kQueryEndUs + 100 * kMs, reply);

  CHECK_EQ(b.send(kIq1), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(lpb_normal_reply_returns_ok) {
  Bench b;
  b.bus.setBusType(BUS_LPB, kOwnAddr, kDest);
  Telegram reply = ourLpbReply();
  schedule(kLpbQueryEndUs + 100 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(lpb_bad_crc_frame_is_skipped) {
  Bench b;
  b.bus.setBusType(BUS_LPB, kOwnAddr, kDest);
  Telegram reply = ourLpbReply();
  Telegram bad = reply;
  bad.back() ^= 0x01;
  schedule(kLpbQueryEndUs + 50 * kMs, bad);
  schedule(kLpbQueryEndUs + 200 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
}

TEST(pps_send_does_not_wait_for_reply) {
  Bench b;
  b.bus.setBusType(BUS_PPS);

  CHECK_EQ(b.send(), BUS_OK);
  // Plan: < 300 ms. Observed 20.7 ms: 9 bytes, no free-bus wait.
  CHECK(withinMs(b.elapsedUs(), 20, 22));
}
