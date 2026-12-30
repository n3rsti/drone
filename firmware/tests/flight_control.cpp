#include "../FlightControl.h"
#include <assert.h>

static constexpr imu::Sample level = {0, 0, 16384, 131, -131, 0};
static constexpr crsf::Channels safe = {992, 992, 191, 992, 172};

struct Rig {
  flight::Controller fc;
  crsf::Channels rc = safe;
  uint32_t us = 0;

  void tick(imu::Sample s = level) {
    us += 4000;
    fc.update(rc, us / 1000);
    fc.poll(s, true, us, us);
  }
  void stopped() const {
    for (unsigned i = 0; i < 4; ++i) assert(fc.output(i) == 0);
  }
  void start() {
    rc.arm = 1811;
    for (int i = 0; i < 700; ++i) tick();
    assert(fc.imuReady() && !fc.ready());
    rc.arm = 172;
    for (int i = 0; i < 126; ++i) tick();
    rc.arm = 1811;
    tick();
    assert(fc.ready());
    stopped();
    rc.throttle = 992;
    tick();
    assert(fc.output(0) > 125);
    for (unsigned i = 1; i < 4; ++i) assert(fc.output(i) == fc.output(0));
  }
};

int main() {
  uint8_t frame[26] = {0xc8, 24, 0x16};
  const uint16_t values[] = {501, 1414, 191, 992, 1811};
  for (int i = 0; i < 55; ++i) {
    if (values[i / 11] & (1 << (i % 11))) frame[3 + i / 8] |= 1 << (i % 8);
  }
  frame[25] = crsf::crc(frame + 2, 23);
  CrsfThrottleReader reader;
  crsf::Channels decoded = {};
  for (int i = 0; i < 26; ++i) assert(reader.push(frame[i], decoded) == (i == 25));
  assert(decoded.roll == 501 && decoded.pitch == 1414 && decoded.throttle == 191 &&
         decoded.yaw == 992 && decoded.arm == 1811);
  frame[5] ^= 1;
  for (auto byte : frame) assert(!reader.push(byte, decoded));

  Rig rig;
  rig.start();
  auto &fc = rig.fc;
  auto moving = level;
  moving.gx += 1310;
  rig.tick(moving);
  assert(fc.output(0) > fc.output(2) && fc.output(1) > fc.output(3));
  rig.rc.throttle = 191;
  rig.tick();
  rig.stopped();
  rig.rc.throttle = 1811;
  rig.rc.pitch = 1811;
  rig.tick();
  assert(fc.output(0) > fc.output(1) && fc.output(2) > fc.output(3));
  rig.rc.pitch = 992;
  rig.rc.yaw = 1811;
  rig.tick();
  assert(fc.output(0) < fc.output(1) && fc.output(3) < fc.output(2));
  rig.rc.arm = 172;
  rig.tick();
  rig.stopped();
  rig.rc.arm = 1811;
  rig.tick();
  assert(!fc.ready());

  Rig lost;
  lost.start();
  assert(lost.fc.checkTimeout(lost.us / 1000 + 100));
  lost.stopped();
  lost.us += 100000;
  lost.tick();
  assert(!lost.fc.ready());

  Rig stale;
  stale.start();
  stale.fc.poll(level, true, stale.us, stale.us + 12000);
  stale.stopped();
  assert(!stale.fc.ready() && stale.fc.failsafe());

  // Simplified roll plant: positive left-minus-right thrust rolls right.
  // Check recovery from a disturbance and tracking of a commanded tilt.
  Rig sim;
  sim.start();
  float angle = 0, rate = 50;
  for (int i = 0; i < 1500; ++i) {
    if (i == 750) {
      assert(fabsf(angle) < 1 && fabsf(rate) < 1);
      sim.rc.roll = 1811;
    }
    auto sample = level;
    sample.ay = int16_t(16384 * sinf(angle * 0.017453293f));
    sample.az = int16_t(16384 * cosf(angle * 0.017453293f));
    sample.gx += int16_t(rate * 131);
    sim.tick(sample);
    assert(sim.fc.ready());
    rate += 0.004f * 8 * (sim.fc.output(2) - sim.fc.output(0));
    angle += 0.004f * rate;
  }
  assert(fabsf(angle - 10) < 1 && fabsf(rate) < 1);
}
