# Thermal

A thermal camera and 3D depth camera viewer for the M5Stack CardputerZero.

- **Thermal**: MLX90640 (32x24), e.g. the M5Stack Unit Thermal, on the Grove port. The app powers the port itself and turns it off again on exit.
- **Depth**: Sipeed MaixSense A010 ToF camera (100x100) on USB (set the USB-SW switch to host), or on a UART
  with `ZT_A010_PORT=/dev/ttyS0 ZT_A010_BAUD=115200`.

Views: **1** Thermal, **2** Depth, **3** Fused (temperature painted on the depth image), **4** 3D point cloud
(a heat terrain when there is no depth camera). Press **H** for keys; **U** switches between °C and °F. **S** saves a screenshot plus CSVs of
temperatures (in the unit shown, named `-thermal-C.csv` or `-thermal-F.csv`) and distances to `~/Pictures/Thermal`.

| Thermal | Depth | Fused | 3D |
| --- | --- | --- | --- |
| ![Thermal](docs/view1.png) | ![Depth](docs/view2.png) | ![Fused](docs/view3.png) | ![3D](docs/view4.png) |

(Simulator screenshots with made-up sensors.)

**D** pauses the A010's own screen. Drawing on it is what holds the module to about 10 Hz; with it paused the
depth image runs at about 20 Hz. The screen stays lit with its last picture: the module has no command to turn
the light off. On exit the app stops the module's infrared light and streaming; unplug it to turn it off fully,
because the Cardputer's USB 5 V is always on.

The A010's USB stream stalls now and then (`urb stopped: -32` in the kernel log). The app pings the module every
second, which is reported to help, and reopens the port after half a second without a frame.

A printable mount that holds both sensors on the Cardputer's top edge is in [`hardware/`](hardware/).

Build: `cmake -B build -G Ninja && cmake --build build && ./build/zerothermal` runs the simulator with made-up
sensors. `tools/build-device.sh` builds the arm64 .deb on a remote Debian trixie host.

The MLX90640 maths follows Melexis' reference driver (Apache-2.0), rewritten.
