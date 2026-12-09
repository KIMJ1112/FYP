# Guardian Hub firmware

The NUCLEO-F411RE project is the only relay-control authority. `main.c` sets both relay GPIOs LOW before configuring them as outputs, then starts native FreeRTOS. `HAL_GetTick()` uses TIM5 so SysTick remains owned by the GCC ARM_CM4F port. `ControlTask` is the only owner of the shared `sg_control` state machine and relay writes. SafetyTask submits a bounded safety event that ControlTask applies ahead of normal requests. Uncalibrated limits reject ON.

The current build baseline is locked in `../../docs/toolchain-lock.md`. Build with:

```powershell
../../.tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_hub
```

The build uses GCC 12.3.1, ARM_CM4F, hard-float, and the pinned FreeRTOS V11.1.0 submodule. Current build size is 25,248 bytes RAM and 11,676 bytes Flash. No `upload_port` is fixed. ST-LINK enumeration and physical board revision were not available. Sensor drivers, UART DMA integration, and HAL DMA/interrupt routing remain in progress; no sensor values are fabricated.
