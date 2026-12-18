#include "../XiaoFrame.h"

#include <assert.h>
#include <string.h>

int main() {
  char frame[xiaoFrame::bufferSize];
  const int length = xiaoFrame::format(frame, sizeof(frame), 12345, 1.25f, -0.5f,
                                       180.0f, 1.4f, true, false);
  assert(length == static_cast<int>(strlen(frame)));
  assert(strcmp(frame,
                "{\"timestampMs\":12345,\"roll\":1.25,\"pitch\":-0.50,\"yaw\":180.00,"
                "\"altitude\":1.40,\"batteryVoltage\":0.00,\"isArmed\":true,\"failsafe\":false}\n") == 0);

  xiaoFrame::format(frame, sizeof(frame), UINT32_MAX, NAN, INFINITY, -INFINITY, -0.004f,
                    false, true);
  assert(strcmp(frame,
                "{\"timestampMs\":4294967295,\"roll\":0.00,\"pitch\":0.00,\"yaw\":0.00,"
                "\"altitude\":0.00,\"batteryVoltage\":0.00,\"isArmed\":false,\"failsafe\":true}\n") == 0);
}
