# Turntable for iPod nano

A pixel-art record player for iPods running [Rockbox](https://www.rockbox.org). Made for the **iPod nano 2nd generation**, with builds for the nano 1G, Color/Photo, Video and Classic.
It plays your own songs like a vinyl record, and the click wheel scratches it.

<p align="center">
  <img src="media/intro.gif" width="528" alt="The record comes out of its sleeve, gets brushed, and the needle drops">
</p>

## What it does

- **Your songs, on vinyl.** It plays the current playlist, or every song in your music folders, decoded on the iPod itself. Each song plays to the end.
- **Real scratching.** The record follows your thumb on the wheel, forwards and backwards. Rest your thumb and the record stops, like a hand on the vinyl. Lift it and the motor brings the speed back.
- **33 and 45 RPM.**
- **Album covers.** The song's cover turns on the record's label. It is read from the file (JPEG) or from a `cover.jpg` next to it. Songs with no cover get a painted label.
- **Random order.** Songs come in a shuffled order, and each song plays once before any repeats.
- **Animated deck.** The record slides out of its sleeve, gets dusted with a brush, and the tonearm drops. Changing songs swaps the record. Song titles are typed onto masking tape (Hebrew and English both read the right way).

<p align="center">
  <img src="media/change.gif" width="264" alt="Changing the record">
  <img src="media/speed.gif" width="264" alt="Switching between 33 and 45">
</p>

## Controls

| Button | Action |
|---|---|
| Click wheel | Scratch (the record follows your thumb) |
| Center | Start / stop the motor. Hold to spin the record back and start the song over |
| Play | Switch 33 / 45. The turntable remembers it for next time |
| Forward / Back | Next / previous song. Hold to turn the volume up / down |
| Menu | Lift the needle and put the record away. Press twice to quit at once. The song keeps playing in the Rockbox player, from the same second |

## Install

You need an iPod that already runs Rockbox. See the [Rockbox manual](https://www.rockbox.org/manual.shtml) for that part.

A plugin only opens on the Rockbox version it was built for. Otherwise you get **"Incompatible version"**. So first check yours: on the iPod, **Settings → System → Rockbox Info**.

1. Download the file for your iPod and your Rockbox version from [Releases](../../releases):

   | iPod | Rockbox 4.0 | Rockbox 3.15 | Daily build (Dec 2026 or newer) |
   |---|---|---|---|
   | nano 2G | `turntable-nano2g-rockbox4.0.rock` | `turntable-nano2g-rockbox3.15.rock` | `turntable-nano2g.rock` |
   | nano 1G | `turntable-ipodnano1g-rockbox4.0.rock` | `turntable-ipodnano1g-rockbox3.15.rock` | `turntable-ipodnano1g.rock` |
   | Color / Photo | `turntable-ipodcolor-rockbox4.0.rock` | `turntable-ipodcolor-rockbox3.15.rock` | `turntable-ipodcolor.rock` |
   | Video (5G / 5.5G) | `turntable-ipodvideo-rockbox4.0.rock` | `turntable-ipodvideo-rockbox3.15.rock` | `turntable-ipodvideo.rock` |
   | Classic (all generations) | `turntable-ipod6g-rockbox4.0.rock` | `turntable-ipod6g-rockbox3.15.rock` | `turntable-ipod6g.rock` |

   Rename it to `turntable.rock`.
2. Copy it to `/.rockbox/rocks/apps/` on the iPod.
3. Optional: copy the three `turntable_beat*.raw` files from [`beats/`](beats) to `/.rockbox/`. They play when the iPod has no songs.
4. On the iPod: **Plugins → Applications → turntable**.

On Rockbox 3.15 the plugin can't read the playlist, so it plays every song in the music folders instead.

If you run another daily build and it still says "Incompatible version", build it from source against your own Rockbox tree (below).

## Build from source

1. Set up the Rockbox build environment and get the source ([guide](https://www.rockbox.org/wiki/HowToCompile)).
2. Copy everything in [`plugin/`](plugin) into `apps/plugins/` of the Rockbox tree.
3. Add `turntable.c` to `apps/plugins/SOURCES` and `turntable,apps` to `apps/plugins/CATEGORIES`.
4. Configure for your iPod (`ipodnano2g`, `ipodnano1g`, `ipodcolor`, `ipodvideo` or `ipod6g`) and run `make`. The result is `apps/plugins/turntable.rock`.

It also runs in the Rockbox simulator. There the up and down arrows scratch, left and right change songs, Enter starts and stops, and Space switches 33/45.

### Graphics

The art is drawn in code with Node.js. [`art/scene.js`](art/scene.js) is the deck, and `intro.js`, `outro.js`, `change.js`, `speed.js` and `title.js` are the animations. To change it, edit the scripts, then run:

```sh
cd art
node export_c.js      # plugin/turntable_gfx.h
node export_anim.js   # plugin/turntable_anim.h, plugin/turntable_song.h
```

### Checks on a PC

[`tools/`](tools) has small C programs that run the plugin's logic on a computer. `wheel_check` scratches a song with a scripted thumb and writes a WAV, `shuffle_check` tests the random order, and `title_check` prints titles as ASCII.

```sh
gcc -O2 -I../plugin -o wheel_check wheel_check.c -lm
```

## How the scratch works

- The wheel's absolute position (96 steps per turn) is read every 6 ms. The record is pulled toward your thumb at a speed that follows the hand.
- The song is resampled at that speed with cubic interpolation. A soft low-pass cuts harshness when it runs fast, and the volume fades as the record slows to a stop.
- The motor has torque: it brings the record back up to speed in about a quarter of a second.

Open-source DJ software ([xwax](https://xwax.org), [Mixxx](https://mixxx.org)) was studied for the approach. No code was copied from them.

## Tested on

- **nano 2G, daily build:** on a real iPod, and in the Rockbox simulator.
- **Video and Color/Photo, daily build:** in the Rockbox simulator only. The picture is drawn at 176×132 and scaled up to fit the bigger screen.
- **nano 1G and Classic:** built, not tested yet. They use the same screen code as the Color (nano 1G) and the Video (Classic).
- **Rockbox 4.0 and 3.15 builds:** built for every model, not run anywhere yet.

If you try one of the untested builds, please open an issue and say how it went. iPods with a gray screen (mini, 1G–4G) are not supported.

## License

[GPL-2.0-or-later](LICENSE), the same as Rockbox. The pixel helpers in [`art/lib/codixel`](art/lib/codixel) are MIT licensed ([license](art/lib/codixel/LICENSE)). The demo beats were synthesized for this project and are free to use.

Not affiliated with Apple. iPod is a trademark of Apple Inc.
