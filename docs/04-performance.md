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

## Not yet explained

The capture delivered about 35 frames a second although the benchmark changes its patch on every refresh of a 60 Hz screen. Live figures should be read with that in mind until it is understood.
