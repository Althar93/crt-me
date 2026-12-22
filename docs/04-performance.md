# Performance

Output of `crt-me --bench`. Figures are for the machine they were taken on.

## Baseline, 22 December 2026 (AMD RX 6700 XT, Windows 11)

```
display 3440 x 1440 at 60 Hz, overlay 1152 x 864

Live. Times are median / 95th percentile in ms.

default (composite, typical set), screen changing
  captured 35.0/s, drawn 50.0/s, CPU 2.3% of one core
  reaches the app    -11.52 / -10.88  (170 frames)
  wait before draw     7.52 /  15.74  (170 frames)
  draw (CPU)           0.20 /   0.29  (170 frames)
  present to screen   33.86 /  41.39  (170 frames)
  behind the screen   24.47 /  41.01  (170 frames)

default (composite, typical set), screen left alone
  captured 35.0/s, drawn 50.0/s, CPU 2.1% of one core

RGB, faultless set, screen changing
  captured 35.0/s, drawn 35.0/s, CPU 1.6% of one core
  reaches the app    -11.60 / -11.13  (165 frames)
  wait before draw     0.00 /   0.00  (165 frames)
  draw (CPU)           0.19 /   0.25  (165 frames)
  present to screen   30.04 /  50.03  (165 frames)
  behind the screen   18.11 /  36.91  (165 frames)

RGB, faultless set, screen left alone
  captured 35.3/s, drawn 35.3/s, CPU 1.8% of one core

memory: 54 MB working set, 96 MB video

GPU ms per frame, off screen:
  PAL composite (default)     1152 x 864:  2.04  1920 x 1440:  2.89
  PAL aerial                  1152 x 864:  2.69  1920 x 1440:  3.55
  NTSC composite              1152 x 864:  2.09  1920 x 1440:  2.93
  RGB                         1152 x 864:  1.77  1920 x 1440:  2.63
```

## Lower delay, 22 December 2026

Delay behind the screen in ms, averaged over two alternating runs of each build, over the default and RGB settings with the screen changing 60 and 30 times a second:

| | mean | 95th percentile |
|---|---|---|
| Before | 25 | 40 |
| After | 17 | 23 |

Three changes, which only work together:

- **Capture rate.** Windows handed over about 36 frames a second of a 60 Hz screen until asked for no minimum interval between them (`MinUpdateInterval`). This explains the low rate in the baseline.
- **Draw on arrival.** A new picture is drawn at once. It used to wait up to 20 ms for the next field.
- **Present without queueing.** A frame still waiting for the screen is replaced by the newer one. Drawing on arrival without this made the delay worse.

Tried and left out: waking on the swap chain's frame slot instead of polling, and marking the overlay opaque. Neither made a difference that could be told from noise.

Cost: the overlay now draws 60 times a second instead of 50. CPU stays at about 1-4% of one core. With the screen left alone it still draws 60 times a second, because its own frames make Windows deliver new captures. That is the next thing to reduce.

The remaining delay is mostly between presenting and the screen showing the frame (about 30 ms from present, having had the capture about 14 ms early).
