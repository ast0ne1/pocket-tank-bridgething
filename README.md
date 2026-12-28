# pocket-tank 🐟 for the Spotify Car Thing

> [!IMPORTANT]
> **This is a fork, not the original project.** It ports [Pocket Tank](https://github.com/mediacutlet/pocket-tank) to the Spotify Car Thing as a Bridgething app. Pocket Tank was created by Strato Doumanis (StratoBuilds).

This README is adapted from the original. Files it mentions that aren't in this repo are in the [original repo](https://github.com/mediacutlet/pocket-tank).

**A tiny language model keeps a fish tank alive on a Spotify Car Thing.**

A 14-million-parameter transformer, distilled from a 26-billion-parameter
teacher, runs entirely on a Spotify Car Thing and makes every
high-level decision for a small aquarium of virtual fish: when to eat,
explore, socialize, rest or play. No network. No cloud. The whole brain is a
7.56 MB file loaded into memory, and the tank lives on an 800×480 touchscreen
you can hold in one hand. (The original runs on an ESP32-S3, a chip that costs
about $8.)

<img src="docs/media/hero-tank.png" width="448" alt="A Pocket Tank: five fish, two of them paragons, with a volcano, a castle, a coral, a crab, an octopus, a seahorse and a snail">

**[Install](https://pocketank.com/install/)** ·
**[Manual](https://pocketank.com/manual/)** ·
**[Updates](https://pocketank.com/updates/)** ·
**[Help](https://pocketank.com/help/)** ·
**[Discord](https://pocketank.com/discord)** ·
**[Video](https://youtu.be/C2z7x47xxdM)**

The fish aren't scripted. Each one periodically describes its situation to
the model as a single line of text (hunger, energy, who's nearby, its own
personality) and the model completes the line with a goal and an urgency. A
reflex layer turns that goal into motion every frame. When the model isn't
sure, the fish visibly *hesitates*.

```
zone 2 hunger 7 energy 5 stress 2 curiosity 8 bold 4 social 6 stage adult
trust 6 bored 3 food near 12 friend mid 3 bubble mid 10 reef far 7
wall clear last explore time day  ->  seek_food urgency 8
```

The [original repo](https://github.com/mediacutlet/pocket-tank) is the complete project: the trained model, the distillation
pipeline that made it, a PC simulator, and the firmware. The current release
is **v0.4.5** (alpha).

**Just want a tank?** Get one of the [original boards](https://github.com/mediacutlet/pocket-tank/tree/v0.4.5#the-boards), open the
[install page](https://pocketank.com/install/) in Chrome or Edge, and click
Install. No toolchain needed, and after that the tank updates itself over
Wi-Fi. Everything a keeper can do is in the
[manual](https://pocketank.com/manual/).

## Contents

- [The Car Thing](#the-car-thing)
- [The numbers](#the-numbers)
- [How it's put together](#how-its-put-together)
- [What the fish do](#what-the-fish-do)
- [The living tank](#the-living-tank)
- [Build it for real hardware](#build-it-for-real-hardware)
- [Train your own](#train-your-own)
- [Layout](#layout)
- [Documentation](#documentation)
- [License](#license)

## The Car Thing

The tank on a Spotify Car Thing, running as a [Bridgething](https://www.npmjs.com/package/@bridgething/client) webapp. It uses Pocket Tank's own renderer, keeper loop and `model_q4.bin` weights, compiled to WebAssembly and drawn on a canvas. The model runs on the device.

<img src="docs/media/car-thing.png" width="720" alt="Pocket Tank running on a Spotify Car Thing: three fish, a castle, a coral and a Christmas tree, with the dial and Back button on the right">

| | The Car Thing |
|---|---|
| Glass | 800×480, landscape, touch |
| Controls | A dial, a Back button and four presets |
| Based on | Pocket Tank v0.4.5 |
| Not in this port | Sound, over-the-air updates and the tank-to-tank radio link |

### Controls

Touch is the keeper: tap the surface to feed, hold a still finger for trusting fish, two taps for the tank light. Hold **M** to leave for the launcher.

| Control | Action |
| --- | --- |
| Dial | Move through the fish, or the buttons on a page |
| Dial click | Open what is selected |
| Back | Close the page or card |
| Preset 1 | Feed |
| Preset 2 | Tank light |
| Preset 3 | Keeper page |
| Preset 4 | Shop |

The settings page in the bridgething app changes what each preset does and which way the dial turns.

The same page turns on the bubble clock, which shows the time in bubbles over the tank when nobody has touched it for a while. It can also go on a preset. Choose a town there and the clock adds the weather from [Open-Meteo.com](https://open-meteo.com) (CC BY 4.0). That is the only thing in the app that uses a connection, and it is off until you choose a place. The idea comes from [g7customs22's fork](https://github.com/g7customs22/pocket-tank).

### What changed from the original

The parts of upstream this port needs (commit `0436a5f`) are in `apps/pocket-tank-bridgething/vendor/pocket-tank/`. `SOURCE.txt` there lists what was kept and dropped. These upstream files were changed for the Car Thing:

- `common/render.c`, `common/render.h`, `common/tank.h`, `common/version.h`
- `common/llm/advisor_core.c`, `common/llm/advisor_core.h`
- `fw/board_pins.h`
- `sim/persist_port_sim.c`

`host/` in that folder was added for the port. The webapp is in `apps/pocket-tank-bridgething/`, with the WebAssembly glue in its `wasm/`.

## The numbers

| | Teacher | Student (what ships) |
|---|---|---|
| Model | gemma4:26b | pocket-tank 14.3M (dim 384, 8 layers, 8 heads) |
| Parameters | ~26,000,000,000 | 14,300,000, about 1,818× fewer |
| Size | ~18 GB (Q4_K_M) | 57 MB fp32 → **7.56 MB 4-bit** |
| Vocabulary | ~262K tokens | **54 tokens** (a closed schema lexicon) |
| Runs on | A desktop GPU | ESP32-S3 from flash, or the Car Thing from memory, no network |
| Agreement | | 72% picks the teacher's goal (the teacher agrees with *itself* 82%) |

On the Car Thing a decision takes about 3.5 seconds, a little quicker than on
the original boards, and the tank runs at close to 60 frames per second while
the fish think:

| | Original boards (ESP32-S3) | Spotify Car Thing |
|---|---|---|
| One decision | about 4 seconds | **about 3.5 seconds** |
| Frame rate | over 20 fps | **about 59 fps** |
| Tank size | 448×368 on the 1.8 | 800×480 |

The board figures are the original project's. The Car Thing figures were
measured on one device over 90 seconds of normal running (11 decisions, 3.46 to
3.63 seconds each).

The model was trained on 51,613 teacher-labeled situations. Every measured number, learning curve, and the
methodology: [docs/stats.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/stats.md).

## How it's put together

Three layers, strictly separated, all in `common/` and compiled unchanged
into both the simulator and the firmware:

- **Reflex layer** (`tank.c`). Physics, steering, schooling, touch, feeding,
  the hunger economy, plants and algae. Runs every frame and never blocks on
  the model.
- **LLM advisor** (`llm/`). A llama2.c-style 4-bit inference engine, a
  word-level tokenizer, and one shared state encoder. Fish are re-asked only
  when their situation meaningfully changes, so a full tank (five fish and
  two visitors) shares one brain without anyone starving for a turn. The
  model runs on the second core with SIMD dot products; the weights are
  memory-mapped from flash and never copied.
- **Progression** (`progression.c`). The long game: growth, births, trait
  drift, badges, sand dollars, persistence. Everything survives a power cut.

One deliberate rule: **the model owns its decisions.** There are no fallback
heuristics second-guessing it. If the model picks a goal, the fish commits.
Uncertainty shows up as visible hesitation, not a silent override.

## What the fish do

Seven goals: `seek_food`, `follow_friend`, `inspect_reef`, `visit_bubbles`,
`explore`, `rest`, `dart_play`. Each fish has five drives (hunger, energy,
stress, curiosity, boredom), three personality traits (bold, sociable,
lazy), a trust score toward you, and a life stage. All of it is in the state
line, so a bold fish and a shy one answer the same situation differently,
and the model was taught by example rather than by rules.

Boredom keeps the tank moving: a fish that has been at one pastime for about
a minute goes stale and moves on. The model samples its own distribution
instead of always taking the top answer, which keeps the variety the teacher
had and costs nothing on survival (a starving fish still picks `seek_food`
at least 89% of the time across every personality). The schema is in
[model/schema.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/model/schema.md).

## The living tank

A new tank starts with two fry that you design and name. Feed them and they
grow up over days, come to trust your finger, and raise families whose looks
are inherited from both parents. Grass grows and algae films the glass, so
there is something to trim and wipe. Caring for the tank earns sand dollars,
and the shop spends them on plants, decorations, backgrounds and critters
(a snail, shrimp, a crab, a seahorse, an octopus). Put two tanks side by
side and the fish visit each other over a direct radio link.

None of it is scripted, and all of it is saved.

![The shop](docs/media/sim-shop.png)
![A new fry's family page: what it inherited](docs/media/sim-birth-family.png)

**The full tour is the [manual](https://pocketank.com/manual/)**, and what
changed in each release is on the
[updates page](https://pocketank.com/updates/).

## Build it for real hardware

The real hardware here is a Spotify Car Thing running Bridgething, connected
over USB. The build is Windows only for now, because the WebAssembly step is a
PowerShell script. You need:

- [Bun](https://bun.sh)
- [Emscripten](https://emscripten.org), with `emcc` on `PATH` or installed in
  `%USERPROFILE%\emsdk`

```bash
bun install
bun run push         # build everything and install it on the Car Thing
```

`push` compiles the tank and the model engine to WebAssembly, bundles the model
with them, copies the app to `bridgething.local` over SSH and switches the
screen to it. To take it one step at a time:

| Command | What it does |
|---|---|
| `bun run wasm` | Compiles the tank and the model engine, and copies in the model |
| `bun run build` | The same, plus the web page, into `dist/` |
| `bun run dev` | Runs the page in a browser on your PC (run `wasm` first) |
| `bun run dev:device` | Shows that same page on the Car Thing's own screen |
| `bun run share` | Zips the last build, to install from the Bridgething companion app |

**The original boards.** To build for the ESP32-S3 boards, see
[the original instructions](https://github.com/mediacutlet/pocket-tank/tree/v0.4.5#build-it-for-real-hardware).

## Train your own

The whole distillation pipeline is here. `model/gen_traces.py` runs the
headless tank against any Ollama-served teacher and logs state→goal pairs;
`train_tokenizer.py`, `train.py` and `export_q4.py` take it from JSONL to a
flashable 4-bit binary; `eval.py` measures agreement with the teacher on
fresh situations. It builds on a clone of
[karpathy/llama2.c](https://github.com/karpathy/llama2.c) in
`model/llama2.c/`.

Step-by-step commands: [docs/pipeline.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/pipeline.md). Two things the
project learned the hard way, both in [docs/stats.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/stats.md): the
teacher prompt is the DNA of the whole dataset (one sentence moved a goal
from 45% of labels to 14%), and a seven-minute prompt check before an
overnight run is always worth it.

## Layout

- `common/`: everything shared verbatim by the simulator and the firmware
  (the reflex layer, the renderer, progression, the tank link, `llm/`)
- `sim/`: the PC simulator and the self-tests
- `firmware/`: the ESP-IDF app, with the display, touch, battery, motion,
  clock, audio and radio ports for each board, and the QEMU harness
- `model/`: the schema, trace generation, training, evaluation and the
  4-bit export
- `installer/`: the browser installer page
- `tools/`: build helpers (icons, sounds, installer, release manifest,
  touch calibration)
- `assets/`: pixel-art sources and sound cues

## Documentation

**The model**
- [docs/stats.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/stats.md): every measured number, dated
- [docs/pipeline.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/pipeline.md): teacher to flashable binary
- [model/schema.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/model/schema.md): the state encoding and goal output
- [docs/retrain-v3.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/retrain-v3.md),
  [docs/retrain-v4.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/retrain-v4.md),
  [docs/retrain-next.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/retrain-next.md): the retrain runbooks

**The tank**
- [docs/progression.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/progression.md): the progression contract
  (growth, hunger, trust, upkeep, sleep, breeding), with the evidence in
  [docs/progression-next.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/progression-next.md)
- [docs/genetics-0.4.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/genetics-0.4.md): bodies, fins, markings and
  heredity
- [docs/tank-link-0.4.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/tank-link-0.4.md): tanks side by side
- [docs/swim-depth.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/swim-depth.md),
  [docs/render-stack.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/render-stack.md),
  [docs/decoration-shelf.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/decoration-shelf.md): what draws in front
  of what, and the shelf
- [docs/AUDIO.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/AUDIO.md): the sound design

**The hardware**
- [docs/BOARDS.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/BOARDS.md): what the boards share and where they
  differ, with each board's own notes linked from it
- [docs/bringup.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/bringup.md): the bring-up checklist
- [docs/DEVICE.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/DEVICE.md): the flash rule
- [docs/OTA.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/OTA.md): updates over Wi-Fi
- [docs/memory_budget.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/memory_budget.md): flash, PSRAM and SRAM
- [docs/PORTS.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/docs/PORTS.md): community ports to other boards

## License

**Pocket Tank was created by Strato Doumanis (StratoBuilds).** This repo is a
fork of that work for the Spotify Car Thing. The credit for Pocket Tank belongs
to its creator, and must stay with every copy of this fork, changed or not.

If you share this fork, or anything built from it, the license requires you to
pass on:

- the license terms, or a link to them
- these notices, exactly as written:

> Required Notice: Copyright (c) 2026 Strato Doumanis\
> Required Notice: Pocket Tank, by StratoBuilds. Free for everyone at https://pocketank.com\
> Required Notice: For any commercial use, ask first: strato@pocketank.com

Please also say that it is a modified version, and link to the
[original project](https://github.com/mediacutlet/pocket-tank).

Like the original, this fork is free to use, change and share for any
noncommercial purpose. That covers keepers, hobbyists, schools and clubs.
Selling it, or selling anything built on it, needs written permission from the
creator first: strato@pocketank.com. This fork can't give that permission.

The terms are the [PolyForm Noncommercial License 1.0.0](LICENSE), unchanged from
the original. Original versions up to v0.3.9.2 were released under MIT and stay
under it; see [NOTICE](NOTICE), which also credits other contributors and
third-party code.

Want to contribute to Pocket Tank itself? Read the original project's
[CONTRIBUTING.md](https://github.com/mediacutlet/pocket-tank/blob/v0.4.5/CONTRIBUTING.md).
