# RAQIB acoustic signal processing

## I²S acquisition

The INMP441 remains wired to SCK GPIO6, WS GPIO7 and SD GPIO41. Tie L/R low for the left slot and use the board's 3.3 V supply and common ground. The ESP32-S3 uses the ESP-IDF standard I²S RX driver included with Arduino ESP32 core 3.3.12. It selects the left slot in Philips format, with a one-clock data offset, 16 kHz WS, and two 32-bit wire slots per frame. The nominal bit clock is 1.024 MHz. The signed 24-bit payload occupies bits 31–8 of the captured word. Explicit sign extension preserves values from −8,388,608 through 8,388,607. The low eight bits are discarded. Verify word alignment and clock timing on the board. [TDK INMP441 datasheet](https://product.tdk.com/system/files/dam/doc/product/sw_piezo/mic/mems-mic/data_sheet/inmp441.pdf) · [Espressif I²S driver reference](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/i2s.html)

A dedicated low-priority task reads chunks of 160 samples with a 40 ms read timeout. Each chunk represents 10 ms of audio. The task's I²S wait yields to the rest of the firmware. A driver error, short block, or RX queue overrun discards the accumulated window and reports unavailable. Recovery resets the RX queue and DMA cursor by stopping and restarting the channel. The task discards the first 300 ms following startup or restart before gathering fresh samples. This covers the datasheet's 262,144-clock startup period at 1.024 MHz. A callback counts DMA overruns and the telemetry snapshot checks for an overrun since publication. The board checklist covers measured radio and sensor scheduling under load. [TDK startup timing](https://product.tdk.com/system/files/dam/doc/product/sw_piezo/mic/mems-mic/data_sheet/inmp441.pdf)

## Window and math

The default nonoverlapping window is 250 ms (4,000 samples) and the build-time alternative is 500 ms (8,000 samples). The default reports changes more quickly. The longer window averages more of a variable background. Native tests exercise both. Compare their field behaviour before choosing a different default.

The processor accumulates signed sum, sum of squares, minimum, maximum, number of rail samples and sample count. When a window is complete, it computes the mean and removes that DC component from RMS and peak. The centered sum of squares uses the truncated integer mean before applying the fractional correction. This preserves small variations on a large offset, and the maximum window length keeps the integer terms well within signed 64-bit range. No audio window is stored.

RMS is the square root of the mean squared AC signal, divided by 8,388,608. Peak is the largest distance from the window mean divided by the same reference. Absolute level is `20 log10(RMS)` with a −120 dBFS floor and 0 dBFS ceiling. The reference is the full-scale code magnitude, so a peak-full-scale sine is approximately −3.01 dBFS on this RMS convention. Digital zero yields RMS and peak zero and the finite floor. An asymmetric waveform's DC-corrected peak can exceed 1. The existing wire percentage clips it to 100. The sender's local diagnostic retains the normalized peak before this limit.

The direct sample block is 640 bytes on the 4 KiB capture task stack. Six 160-frame DMA descriptors hold approximately 3,840 bytes of mono payload plus driver and FreeRTOS overhead. The DSP accumulator and snapshots use constant space across both windows. Task stack and DMA allocations are runtime heap use and are separate from the compiler's static RAM report.

## Quality and limitations

| Sender quality | Meaning |
|---|---|
| Collecting | Startup or waiting for a complete window. |
| Init error | Task creation, RX setup, or channel restart failed. |
| Read error | No complete read and no partial bytes to assess, or a driver error with a full buffer. |
| Incomplete | A short read supplied only part of the requested block. |
| Overrun | The driver reported overwritten DMA data. |
| Stale | A formerly valid window is more than 750 ms old. |
| Clipped | At least one input sample reached either signed 24-bit rail. |
| Constant signal | Three successive complete windows held the same nonzero code throughout. |
| Low / valid | Complete unclipped signal at or below −90 dBFS, or above that threshold. Both are usable. |

The sender's `mic status` command exposes raw extrema, DC mean, RMS, peak, clipping count, samples, aggregate faults and DMA overruns. Exact rail detection cannot detect every acoustic overload or distortion below the digital rails. A quiet source and a disconnected or wrong-slot input can both yield plausible zero or noisy data. Sustained nonzero constants are flagged as abnormal without identifying their cause. Acoustic level alone cannot establish rainfall intensity.
