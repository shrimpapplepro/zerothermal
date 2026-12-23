// The two sensors, each on its own thread. The UI takes the newest frame when
// it is woken (zc::wake) and never waits on a sensor.
//   Thermal: MLX90640 on the Grove port (I2C1, 0x33). The thread powers the
//            port itself (grove_5v_out + grove_fun) and puts it back on exit.
//   Depth:   MaixSense A010 on a USB serial port (/dev/ttyUSB*, /dev/ttyACM*),
//            or the UART named in ZT_A010_PORT (baud ZT_A010_BAUD).
// The simulator, and ZT_FAKE=1 on the device, use made-up scenes instead.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "mlx90640.h"

namespace sensors {

struct Thermal {
    float t[mlx::kPixels];  // °C, row-major 32x24, as the sensor sees it
    float ta = 0;           // the sensor's own temperature
    float hz = 0;           // subpages per second
    uint32_t seq = 0;
};

struct Depth {
    int rows = 0, cols = 0;
    std::vector<uint16_t> mm;  // 0 = no reading
    float hz = 0;
    uint32_t seq = 0;
};

enum State { kOff, kSearching, kRunning, kError };

struct Status {
    State state = kOff;
    std::string text;  // one short line for the screen
};

void start();
void stop();
// Sensors idle (and the Grove port is powered down) while not active.
void setActive(bool on);
// Pause the A010's own little screen: the module then sends about twice the frames. (It has no
// command to turn the light off; the last picture stays up.)
void setModuleScreen(bool on);

// Copy the newest frame if it is newer than `have.seq`.
bool thermal(Thermal& have);
bool depth(Depth& have);
Status thermalStatus();
Status depthStatus();

}  // namespace sensors
