# Ravebble

Generative rave visualizations for the Pebble Round 2 (`gabbro`, 260x260 round, 64 colors).

## Visualizations

Plasma, Tunnel, Kaleido, Moire, Lasers, Warp and Rings, all driven by a beat clock (128 BPM by default).

## Controls

| Input              | Action                                                       |
| ------------------ | ------------------------------------------------------------ |
| Up / Down          | Previous / next visualization                                |
| Select             | Next palette                                                 |
| Long press Select  | Toggle auto mode (new visualization every 32 beats)          |
| Tap the screen     | Shockwave, and tap along to the music to set the tempo       |
| Drag on the screen | Trail of shockwaves                                          |
| Shake the watch    | Drop: 8 beats of strobe, speed and thicker beams             |

## Build and run

```sh
uv tool install pebble-tool --python 3.13
pebble sdk install latest
pebble build
pebble install --emulator gabbro
```
