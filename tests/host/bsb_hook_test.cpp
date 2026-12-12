// The optional wait hook of BSB: the sketch uses it to serve HTTP and MQTT
// while the driver waits on the bus. It must run during the long, idle waits
// (backoffs, reply wait), never while the driver is timing the bus, never be
// able to touch the bus itself, and leave the bytes on the wire unchanged.
#include <algorithm>

#include "driver_fixture.h"
#include "test.h"

namespace {

// What the hooks below saw or did. HookBench resets it.
struct HookState {
  BSB* bus = nullptr;
  std::vector<uint32_t> callsUs;  // fake::nowUs() at each call of recordHook() or busyHook()
  std::vector<uint32_t> endsUs;   // fake::nowUs() at the end of each call of busyHook()
  bool acted = false;             // one-shot hooks: already done their thing
  int depth = 0;
  int nestedCalls = 0;
  uint32_t nestedWaitUs = 0;
  bool insideHook = false;
  int8_t sendRc = 0;
  int8_t rawSendRc = 0;
  uint32_t refusedSendsUs = 0;
  bool gotMessage = false;
};

HookState hook;

struct HookBench : Bench {
  explicit HookBench(BusWaitHook h) {
    hook = HookState();
    hook.bus = &bus;
    bus.setWaitHook(h);
  }
};

void noopHook() {}

void recordHook() { hook.callsUs.push_back(fake::nowUs()); }

// Calls serviceWait() from inside the hook, as sketch code run by the hook may do.
void nestingHook() {
  if (hook.depth > 0) {
    hook.nestedCalls++;
    return;
  }
  hook.depth++;
  uint32_t startUs = fake::nowUs();
  hook.bus->serviceWait(20);
  hook.nestedWaitUs = fake::nowUs() - startUs;
  hook.depth--;
}

// Our reply arrives while the hook runs, which calls Send() and _send().
void sendingHook() {
  if (hook.acted) return;
  hook.acted = true;
  hook.insideHook = hook.bus->inWaitHook();
  schedule(fake::nowUs(), ourReply());
  byte rx[33] = {};
  byte tx[33] = {};
  Telegram query = expectedQuery();
  uint32_t startUs = fake::nowUs();
  hook.sendRc = hook.bus->Send(kQur, kCmd, rx, tx);
  std::copy(query.begin(), query.end(), tx);
  hook.rawSendRc = hook.bus->_send(tx);
  hook.refusedSendsUs = fake::nowUs() - startUs;
}

// Our whole reply is in the UART when the hook calls GetMessage().
void readingHook() {
  if (hook.acted) return;
  hook.acted = true;
  schedule(fake::nowUs(), ourReply());
  delay(40);
  byte msg[33] = {};
  hook.gotMessage = hook.bus->GetMessage(msg);
}

// From 2800 ms into the reply wait, one hook call lasts 300 ms.
void slowHook() {
  if (hook.acted || fake::nowUs() < kQueryEndUs + 2800 * kMs) return;
  hook.acted = true;
  delay(300);
}

// Every call lasts 5 ms.
void busyHook() {
  hook.callsUs.push_back(fake::nowUs());
  delay(5);
  hook.endsUs.push_back(fake::nowUs());
}

// Unregisters itself on its first call.
void unregisteringHook() {
  hook.callsUs.push_back(fake::nowUs());
  hook.bus->setWaitHook(nullptr);
}

bool atLeast(size_t observed, size_t min, const char* what) {
  if (observed < min) printf("  %s: observed %zu, expected >= %zu\n", what, observed, min);
  return observed >= min;
}

bool atMost(size_t observed, size_t max, const char* what) {
  if (observed > max) printf("  %s: observed %zu, expected <= %zu\n", what, observed, max);
  return observed <= max;
}

size_t callsBetween(uint32_t fromUs, uint32_t toUs) {
  return std::count_if(hook.callsUs.begin(), hook.callsUs.end(),
                       [=](uint32_t us) { return us >= fromUs && us < toUs; });
}

// The driver measures time with millis(): compare intervals at that resolution.
uint32_t shortestIntervalMs(uint32_t fromUs, uint32_t toUs) {
  uint32_t shortest = UINT32_MAX;
  for (size_t k = 1; k < hook.callsUs.size(); k++) {
    if (hook.callsUs[k - 1] >= fromUs && hook.callsUs[k] < toUs) {
      shortest = std::min(shortest, hook.callsUs[k] / kMs - hook.callsUs[k - 1] / kMs);
    }
  }
  return shortest;
}

uint32_t txEndUs() { return fake::txLog.back().atUs + fake::kByteUs; }

enum Scenario { kNormal, kNoReply, kBusy, kCollision };

struct Outcome {
  int8_t rc;
  std::vector<fake::TxByte> tx;
};

// The scenarios of bsb_driver_test.cpp of the same name.
Outcome run(Scenario s, BusWaitHook h) {
  Bench b;
  if (h != nullptr) b.bus.setWaitHook(h);
  switch (s) {
    case kNormal:
      schedule(kQueryEndUs + 100 * kMs, ourReply());
      break;
    case kNoReply:
      break;
    case kBusy:
      fake::setRxBusyBetween(0, UINT32_MAX);
      break;
    case kCollision:
      fake::corruptEchoOfNextTransmissions(1);
      schedule(kQueryEndUs + kBackoffUs + kQueryEndUs + 100 * kMs, ourReply());
      break;
  }
  return {b.send(), fake::txLog};
}

Telegram logical(const std::vector<fake::TxByte>& tx) {
  Telegram t;
  for (const fake::TxByte& b : tx) t.push_back(b.logical);
  return t;
}

}  // namespace

// Without a hook, the backoffs keep the exact length of the delay(146) they
// replace. Inside the hook, serviceWait() must not call the hook again.
TEST(servicewait_without_hook_is_plain_delay) {
  Bench b;
  uint32_t startUs = fake::nowUs();
  b.bus.serviceWait(146);
  CHECK_EQ(fake::nowUs() - startUs, 146 * kMs);

  HookBench h(nestingHook);
  delay(BUS_WAIT_HOOK_INTERVAL_MS);  // the driver counts the first interval from its construction
  h.bus.serviceWait(0);              // the hook is due: one call
  CHECK_EQ(hook.nestedWaitUs, 20 * kMs);
  CHECK_EQ(hook.nestedCalls, 0);
}

// The sketch polls serviceWait(0) and loops on serviceWait(1): the hook must
// run only when due, not on every call, or it would take over the bus waits.
TEST(servicewait_1ms_loop_calls_hook_every_10ms) {
  HookBench b(recordHook);
  delay(BUS_WAIT_HOOK_INTERVAL_MS);
  uint32_t startUs = fake::nowUs();
  b.bus.serviceWait(0);
  b.bus.serviceWait(0);
  // Due on the first call only, and serviceWait(0) does not wait.
  CHECK_EQ(hook.callsUs.size(), 1u);
  CHECK(fake::nowUs() - startUs < kMs);

  startUs = fake::nowUs();
  for (int k = 0; k < 1000; k++) b.bus.serviceWait(1);
  // Observed 1000.0 ms of waits and 100 calls.
  CHECK(withinMs(fake::nowUs() - startUs, 1000, 1002));
  CHECK(atLeast(hook.callsUs.size(), 98, "hook calls") && atMost(hook.callsUs.size(), 101, "hook calls"));
  CHECK(atLeast(shortestIntervalMs(0, UINT32_MAX), 10, "shortest interval between calls, ms"));
}

// The sketch may drop its hook from inside it: the wait in progress goes on
// without it.
TEST(hook_unregistering_itself_is_safe) {
  {
    HookBench b(unregisteringHook);
    delay(BUS_WAIT_HOOK_INTERVAL_MS);
    uint32_t startUs = fake::nowUs();
    b.bus.serviceWait(50);
    CHECK_EQ(hook.callsUs.size(), 1u);
    CHECK(withinMs(fake::nowUs() - startUs, 50, 52));
  }
  {
    // From inside a backoff of Send().
    HookBench b(unregisteringHook);
    fake::setRxBusyBetween(0, 100 * kMs);
    schedule(kBackoffUs + kQueryEndUs + 100 * kMs, ourReply());

    CHECK_EQ(b.send(), BUS_OK);
    CHECK_EQ(hook.callsUs.size(), 1u);
  }
}

// The hook keeps HTTP and MQTT served for the whole 3 s reply window, without
// taking over the loop that reads the reply.
TEST(hook_called_during_reply_wait_at_most_every_10ms) {
  {
    HookBench b(recordHook);

    CHECK_EQ(b.send(), BUS_NOMATCH);
    CHECK(atLeast(hook.callsUs.size(), 250, "hook calls"));
    CHECK(atLeast(shortestIntervalMs(0, UINT32_MAX), 10, "shortest interval between calls, ms"));
  }
  {
    // A slow hook still leaves the driver 10 ms between the end of a call and
    // the start of the next.
    HookBench b(busyHook);

    CHECK_EQ(b.send(), BUS_NOMATCH);
    CHECK(atLeast(hook.callsUs.size(), 150, "hook calls"));
    uint32_t shortestGapMs = UINT32_MAX;
    for (size_t k = 1; k < hook.callsUs.size(); k++) {
      shortestGapMs = std::min(shortestGapMs, hook.callsUs[k] / kMs - hook.endsUs[k - 1] / kMs);
    }
    CHECK(atLeast(shortestGapMs, 10, "shortest gap between calls, ms"));
  }
}

// The free-bus probe, the transmission, the echo check and the PPS answer
// wait are timed against the bus: a hook there would delay our telegram or
// make us misread the bus.
TEST(hook_not_called_before_transmission_and_echo_end) {
  {
    HookBench b(recordHook);
    schedule(kQueryEndUs + 100 * kMs, ourReply());

    CHECK_EQ(b.send(), BUS_OK);
    CHECK(!fake::txLog.empty() && !hook.callsUs.empty() && hook.callsUs[0] >= txEndUs());
  }
  {
    // No echo: _send() waits the full 50 ms for one.
    HookBench b(recordHook);
    fake::setEcho(false);
    schedule(kQueryEndUs + 100 * kMs, ourReply());

    CHECK_EQ(b.send(), BUS_OK);
    CHECK(!fake::txLog.empty() && !hook.callsUs.empty() && hook.callsUs[0] >= txEndUs() + 49 * kMs);
  }
  {
    // PPS request byte 0x17, no answer: _send() waits 200 ms, and there is no reply wait.
    HookBench b(recordHook);
    b.bus.setBusType(BUS_PPS);
    fake::setEcho(false);
    b.tx[0] = 0x17;

    CHECK_EQ(b.send(), BUS_OK);
    CHECK(withinMs(b.elapsedUs(), 200, 203));
    CHECK(hook.callsUs.empty());
  }
}

// GetMessage() is timed against the bytes of the frame it reads (it waits
// 4 ms for each next one): the hook stays out of it.
TEST(hook_not_called_while_reply_bytes_arrive) {
  HookBench b(recordHook);
  Telegram reply = ourReply();
  uint32_t replyAtUs = kQueryEndUs + 100 * kMs;
  schedule(replyAtUs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK(atLeast(callsBetween(0, replyAtUs), 5, "calls before the reply"));
  // From the second byte on: a call may start as the first byte lands, before
  // the loop looks at the UART again. The frame lasts 32 ms, so a hook due
  // every 10 ms inside GetMessage() would show up here.
  CHECK_EQ(callsBetween(replyAtUs + fake::kByteUs, replyAtUs + reply.size() * fake::kByteUs), 0u);
}

// Backoffs are long, idle waits: they keep the hook running while the bus is
// busy or after a collision.
TEST(backoff_calls_hook) {
  {
    HookBench b(recordHook);
    fake::setRxBusyBetween(0, 300 * kMs);
    schedule(1000 * kMs, ourReply());

    CHECK_EQ(b.send(), BUS_OK);
    CHECK(!fake::txLog.empty() && atLeast(callsBetween(0, fake::txLog[0].atUs), 1, "calls before sending"));
  }
  {
    HookBench b(recordHook);
    fake::corruptEchoOfNextTransmissions(1);
    schedule(kQueryEndUs + kBackoffUs + kQueryEndUs + 100 * kMs, ourReply());

    CHECK_EQ(b.send(), BUS_OK);
    size_t n = expectedQuery().size();
    CHECK_EQ(fake::txLog.size(), 2 * n);
    if (fake::txLog.size() == 2 * n) {
      uint32_t firstEndUs = fake::txLog[n - 1].atUs + fake::kByteUs;
      CHECK(atLeast(callsBetween(firstEndUs, fake::txLog[n].atUs), 1, "calls between the two telegrams"));
      // A single backoff: its calls are spaced as in the reply wait.
      CHECK(atLeast(shortestIntervalMs(firstEndUs, fake::txLog[n].atUs), 10, "shortest interval in the backoff, ms"));
    }
  }
}

// Each backoff starts by calling the hook only if it is due: back-to-back
// backoffs keep the 10 ms pace instead of calling it again at once.
TEST(hook_calls_are_10ms_apart_across_backoffs) {
  HookBench b(recordHook);
  fake::setRxBusyBetween(0, 200 * kMs);
  schedule(1000 * kMs, ourReply());

  CHECK_EQ(b.send(), BUS_OK);
  // Two backoffs, then the free-bus wait. Observed 355.0 ms.
  CHECK(!fake::txLog.empty() && withinMs(fake::txLog[0].atUs, 355, 357));
  CHECK(atLeast(callsBetween(kBackoffUs, 2 * kBackoffUs), 1, "calls in the second backoff"));
  CHECK(atLeast(shortestIntervalMs(0, UINT32_MAX), 10, "shortest interval between calls, ms"));
}

// The hook runs in the middle of a bus transaction: a telegram sent from it
// would collide with the reply we wait for, and reading the UART would steal
// that reply.
TEST(send_from_hook_is_refused) {
  HookBench b(sendingHook);
  Telegram reply = ourReply();

  CHECK_EQ(b.send(), BUS_OK);
  CHECK(hook.acted);
  CHECK(hook.insideHook);
  CHECK(!b.bus.inWaitHook());
  CHECK_EQ(hook.sendRc, BUS_NOTFREE);
  CHECK_EQ(hook.rawSendRc, BUS_NOTFREE);
  // Refused at once: no free-bus probe, no wait.
  CHECK_EQ(hook.refusedSendsUs, 0u);
  CHECK(fake::debugOutput.find("Bus access refused inside wait hook") != std::string::npos);
  // Only our own query went out, and our reply stayed in the UART for Send().
  CHECK_EQ(transmitted(), expectedQuery());
  CHECK_EQ(b.received(reply.size()), reply);
}

// A frame waiting in the UART while the hook runs is the reply Send() waits
// for: the hook must leave it there.
TEST(getmessage_from_hook_is_refused) {
  HookBench b(readingHook);
  Telegram reply = ourReply();

  CHECK_EQ(b.send(), BUS_OK);
  CHECK(hook.acted);
  CHECK(!hook.gotMessage);
  CHECK_EQ(b.received(reply.size()), reply);
}

// The reply came in time, while the hook ran: Send() must not give up on it
// because the hook overran the 3 s deadline.
TEST(reply_arriving_during_hook_after_deadline_is_read) {
  HookBench b(slowHook);
  Telegram reply = ourReply();
  schedule(kQueryEndUs + 2950 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
  // The hook did run past the deadline.
  CHECK(hook.acted && fake::nowUs() > kQueryEndUs + 3000 * kMs);
}

// Same, with a frame for another device ahead of our reply in the UART: Send()
// must read on to our reply. Otherwise a set() would be reported as failed
// although the controller applied it, inviting a second write.
TEST(reply_behind_foreign_frame_during_hook_after_deadline_is_read) {
  HookBench b(slowHook);
  Telegram reply = ourReply();
  schedule(kQueryEndUs + 2900 * kMs, bsbAnswer(kDest, 0x10, kAns, kCmd, kPayload, sizeof(kPayload)));
  schedule(kQueryEndUs + 2950 * kMs, reply);

  CHECK_EQ(b.send(), BUS_OK);
  CHECK_EQ(b.received(reply.size()), reply);
  CHECK(hook.acted && fake::nowUs() > kQueryEndUs + 3000 * kMs);
}

// The extra read after a hook call must not chain into more hook calls past
// the deadline: with frames that never match streaming in, Send() would never
// end.
TEST(reply_wait_still_ends_at_deadline_with_hook) {
  HookBench b(busyHook);
  Telegram bad = ourReply();
  bad.back() ^= 0x01;
  for (uint32_t atUs = kQueryEndUs + 100 * kMs; atUs < kQueryEndUs + 10000 * kMs; atUs += bad.size() * fake::kByteUs) {
    schedule(atUs, bad);
  }

  CHECK_EQ(b.send(), BUS_NOMATCH);
  // Observed 3109.2 ms, as without a hook: the deadline, then the frame being read.
  CHECK(withinMs(b.elapsedUs(), 3108, 3111));
}

// Registering a hook that does nothing must change nothing for the heating
// system: same outcome, same bytes on the wire, at the same times.
TEST(noop_hook_keeps_outcomes_and_wire_bytes) {
  const struct {
    Scenario s;
    const char* name;
    int8_t rc;
    size_t txBytes;
  } scenarios[] = {
      {kNormal, "normal", BUS_OK, 11},
      {kNoReply, "no reply", BUS_NOMATCH, 11},
      {kBusy, "busy bus", BUS_NOTFREE, 0},
      {kCollision, "collision", BUS_OK, 22},
  };
  for (const auto& sc : scenarios) {
    bool failedBefore = testing::currentFailed;
    Outcome plain = run(sc.s, nullptr);
    Outcome hooked = run(sc.s, noopHook);

    // Without a hook, the scenario does what its name says.
    CHECK_EQ(plain.rc, sc.rc);
    CHECK_EQ(plain.tx.size(), sc.txBytes);

    CHECK_EQ(hooked.rc, plain.rc);
    CHECK_EQ(logical(hooked.tx), logical(plain.tx));
    uint32_t maxShiftUs = 0;
    for (size_t k = 0; k < plain.tx.size() && k < hooked.tx.size(); k++) {
      uint32_t p = plain.tx[k].atUs;
      uint32_t h = hooked.tx[k].atUs;
      maxShiftUs = std::max(maxShiftUs, p > h ? p - h : h - p);
    }
    CHECK(maxShiftUs <= 1 * kMs);
    if (!failedBefore && testing::currentFailed) {
      printf("  in scenario '%s': largest shift of a sent byte %u us\n", sc.name, maxShiftUs);
    }
  }
}
