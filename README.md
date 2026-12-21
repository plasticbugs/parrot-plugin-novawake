# Nova Wake

A 3D rail shooter in flat-shaded polygons. Fly the Lark through four stages of the Shard swarm, chain your lock-on lances, and break the four guardians at the end of each stage.

## Controls

- Stick: fly the Lark. Up climbs and down dives, unless you switch the yoke to inverted, so that up dives and down climbs, as in a plane.
- Left fire, held: lasers
- Right fire, held: lock on to up to six targets near your sights. Let go to fire a homing lance at each one. Two or more kills from one volley make a chain: 200, 400, 800 and up.
- Stick left or right twice, quickly: phase skip, a sideways dash that nothing can touch. On a USB pad, the L or R shoulder button does it too.
- \*: nova bomb. It clears the enemy shots and hits everything in front of you.
- \#: pause
- On the title: up and down choose a line, and left and right change it. START AT STAGE picks the stage to start from, once you've reached it (keypad 1 to 4 do too). YOKE switches between normal and inverted.
- While paused: left or right switches the yoke between normal and inverted
- RESET, or both fire buttons and \* held for 2 seconds (Select and Start on a USB pad): back to the cart's menu

A USB game pad works like the console's controller, and its left stick steers as far as you push it. For game pads, you need a powered USB hub between them and the cart, because the cart can't power them.

## How to play

- Your shield is the bar at the bottom left. When it's gone, you lose a Lark. You get an extra one at 30,000 points and every 50,000 after that.
- Destroy a whole formation for 1,000 points and a pickup: a green cube (shield), a cyan gem (twin laser, then hot laser) or a gold gem (one more nova bomb, shown as \* at the bottom right).
- At the end of each stage, you get bonuses for your hit rate, the shield you have left, and a stage with no hits taken.
- A guardian's heart is armoured until you destroy what protects it.

The stages:

1. The Scatter: an asteroid field, and the Breaker
2. Glass Rings: ice and needles, and the Lantern
3. Ember Veil: mines in a nebula, and the Twin Coils
4. The Hive: the Shard's home, and its Queen

The best six scores, the furthest stage you've reached and the yoke setting are saved in `/Nova Wake/NOVAWAKE.SAV`. Nova Wake makes the folder `/Nova Wake` if it isn't there.

## Credits

Nova Wake's game, ships, stages and music are by plasticbugs.

- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Source: <https://github.com/plasticbugs/parrot-plugin-novawake>

## License

MIT. See LICENSE. THIRD-PARTY.md lists the parts that came from other projects.

## Building

To build `build/NOVAWAKE.CVP`:

```sh
cmake -B build -G Ninja \
  -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

The code is in `src/`:

- `game.c`: the stages, the enemies, the guardians, scoring and the screens
- `r3d.c`: the 3D renderer: flat-shaded triangles, painter's order, clipped at the near plane
- `models.c`: every shape
- `vid.c`: the picture turned into the console's Graphics II tables, two colours to each 8-pixel run, and each TV frame's list carrying what changed
- `sound.c`: the music and sound effects, on the console's SN76489
- `main.c`: the loop, the controls and the save

Testing:

- `test/run.sh novawake novawake-usb novawake-card` tries it on a model of the console
- `sim/run.sh src` plays it in a window, with sound and controls
- `sim/run.sh src --define NW_TEST_BOSS=1` starts each stage at its guardian, with every stage on the title
- `test/bench.c` times it on the cart's M33 with tools/armcount (its first lines say how)
- docs/release-checklist.md: what to check before you tag a release
