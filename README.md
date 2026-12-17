# Ravebble

Generative rave visualizations for the Pebble Round 2 (`gabbro`, 260x260 round) and the Pebble Time 2 (`emery`, 200x228 rectangular).

<p align="center"><img src="store/gabbro_disco.gif" width="260" alt="Disco visualization"></p>

![All visualizations](screenshots/all.png)

## Visualizations

Thirteen visualizations, all driven by a beat clock (128 BPM by default), each rendering at 30 fps on the Pebble Round 2:

| Screenshot                                          | Name      | What it is                                                            |
| --------------------------------------------------- | --------- | --------------------------------------------------------------------- |
| <img src="screenshots/plasma.png" width="120">      | Plasma    | Dithered sine plasma                                                  |
| <img src="screenshots/tunnel.png" width="120">      | Tunnel    | Infinite spiral checker tunnel                                        |
| <img src="screenshots/disco.png" width="120">       | Disco     | Spinning mirror ball with sparkles, light wedges and reflection spots |
| <img src="screenshots/kaleido.png" width="120">     | Kaleido   | Eight-fold kaleidoscope                                               |
| <img src="screenshots/inferno.png" width="120">     | Inferno   | Polar fire simulation bursting outward like a sun corona              |
| <img src="screenshots/moire.png" width="120">       | Moire     | Interfering zone plates                                               |
| <img src="screenshots/metaballs.png" width="120">   | Metaballs | Lava lamp blobs with white-hot rims                                   |
| <img src="screenshots/lasers.png" width="120">      | Lasers    | Sweeping laser fans                                                   |
| <img src="screenshots/voronoi.png" width="120">     | Voronoi   | Shifting neon crystal cells, one lights up on every beat              |
| <img src="screenshots/warp.png" width="120">        | Warp      | Hyperspace starfield                                                  |
| <img src="screenshots/tesseract.png" width="120">   | Tesseract | 4D hypercube rotating through four planes                             |
| <img src="screenshots/rings.png" width="120">       | Rings     | Beat rings, rotating hexagram and a chasing light                     |
| <img src="screenshots/spectrum.png" width="120">    | Spectrum  | Radial equalizer with bass kicks and falling peaks                    |

## How to use it

### Buttons

| Button                         | Press                                    | Hold (half a second)                     |
| ------------------------------ | ---------------------------------------- | ---------------------------------------- |
| Up (top right)                 | Previous visualization                   |                                          |
| Select (middle right)          | Next color palette                       | Turn auto mode on or off                 |
| Down (bottom right)            | Next visualization                       |                                          |
| Back (left)                    | Exit the app                             |                                          |

A label in the middle of the screen briefly shows the name of the new visualization, palette or setting.

### Touch screen

- **Tap** anywhere to send a shockwave out from that spot.
- **Tap along to the music** to sync the visuals to it. After three or more taps in a row, the tempo is set to match your taps and is shown as `BPM`. Every tap also lines the beat up with that moment, so a single tap on a downbeat fixes the timing without changing the tempo.
- **Drag** your finger to leave a trail of shockwaves.

### Shake

Flick or shake your wrist to trigger a **drop**: 8 beats of strobe, double speed and thicker beams, with a short vibration.

### Auto mode

Auto mode is on by default. Every 15 seconds it switches to the next visualization and palette, on the first beat after the 15 seconds are up. Changing the visualization yourself restarts the 15 seconds. Hold Select to turn it off and stay on the visualization you like. Up, Down and Select still work while auto mode is on.

### Settings

The visualization, palette, tempo and auto mode are saved when you exit and restored the next time you open the app. The backlight stays on while the app is open.

## Build and run

```sh
uv tool install pebble-tool --python 3.13
pebble sdk install latest
pebble build
pebble install --emulator gabbro
pebble install --emulator emery
```

To install on a watch, turn on the developer connection in the Pebble phone app and run `pebble install --phone <phone ip>`.

## Publishing

The listing assets live in `store/`: the icons, the screenshots (named with the `gabbro_` or `emery_` platform prefix the store requires) and the description. Bump `version` in `package.json` before each new release, then run:

```sh
pebble login
pebble publish --release-notes "What changed"
```
