# Glow-in-the-dark zen garden with bonsai, hidden UV LEDs and ESP8266

> 📖 **Full article with step-by-step explanations (in Italian):**  
> **[Giardino zen con bonsai che si illumina al buio - www.emgi.it](https://www.emgi.it/2026/12/24/giardino-zen-bonsai-si-illumina-al-buio/)**
>
> More electronics, Arduino, ESP32, Home Assistant and 3D printing projects at **[www.emgi.it](https://www.emgi.it)**

![Glow-in-the-dark zen garden with bonsai](images/cover.png)

A bonsai in a Chinese-style pot, with small trees, a pond with a bridge, a stone lantern and mushrooms. By day the foliage is white. In the dark it glows green, red, light blue and purple.

The glow comes from **phosphorescent filament**, charged by a 12 V UV strip hidden inside the big ring behind the bonsai, the *moon gate* of Chinese gardens. An ESP8266 starts the charging cycles by itself when the room gets dark.

## What it does

- **charges itself**: in the dark the UV LEDs stay on for one hour, off for one hour, and repeat until it gets light
- **hidden UV strip** in the inner channel of the ring
- reads the room light with a **photoresistor** set in the white ground
- **rear button** for manual on and off
- settings from a **web page** (in Italian) and from **Home Assistant** over MQTT discovery: light threshold, times, brightness
- works **without a network** too

![The garden by day](images/day.png)

## Step-by-step guides

| Guide | English | Italian |
|---|---|---|
| Assembly | [PDF](docs/assembly_guide_en.pdf) · [HTML](docs/assembly_guide_en.html) | [PDF](docs/guida_montaggio_giardino_zen.pdf) · [HTML](docs/guida_montaggio_giardino_zen.html) |
| Wiring | [PDF](docs/wiring_guide_en.pdf) · [HTML](docs/wiring_guide_en.html) | [PDF](docs/guida_cablaggio_giardino_zen.pdf) · [HTML](docs/guida_cablaggio_giardino_zen.html) |

## Hardware

| Part | Qty | Notes |
|---|---|---|
| Wemos D1 mini (ESP8266) | 1 | better on a socket |
| LM2596 step-down module | 1 | 43×21 mm, set to 5.0 V |
| 12 V UV LED strip | 45 cm | 10 mm wide at most |
| 5 mm UV LED, 395 nm | 1 | in the lantern |
| GL5528 photoresistor | 1 | 5 mm |
| 2SD882 and BC337 transistors | 1 + 1 | drive the LEDs |
| 1N5822 diode | 1 | reverse protection |
| 1/4 W resistors | 6 | three 10 kΩ, then 1 kΩ, 680 Ω, 100 Ω |
| 100 µF capacitor | 1 | on the 5 V |
| SS12D00G5 slide switch | 1 | main switch, 0.3 A |
| 6×6×8 mm tactile button | 1 | manual control |
| DC panel jack | 1 | 8 mm hole |
| Perfboard 70×30 mm | 1 | with 4 M2×6 self-tapping screws |
| 2-pin connectors | 3 | so the garden can be lifted off |
| 12 V power supply | 1 | 1 A or more |
| Cyanoacrylate glue |  | parts are joined with pins and glue |

## 3D printing

The finished garden is **200×130×224 mm**. It has 74 parts plus 19 alignment pins, each in **a single colour**, so a multi-colour printer is not needed. Branches and canopies have D-shaped pins and only fit one way.

| Filament | Used for | Weight |
|---|---|---|
| Brown | pot, stand, ring, trunks, bridge | about 285 g |
| Plain white | ground and 5 mushroom stems | 55 g |
| Grey | rocks and lantern | under 15 g |
| Glow, white → green | bonsai and low plants | 37 g |
| Glow, white → red | small trees and lotus flowers | 21 g |
| Glow, white → light blue | pond and one grass tuft | a few grams |
| Glow, white → purple | mushrooms | a few grams |

- 0.2 mm layers, 0.4 mm nozzle, 15 % infill, 3 walls (4 for the glow parts), **no supports**
- **hardened steel nozzle** for the glow filaments: they are abrasive
- **PETG for the ring**: the strip stays on for a long time and can warm up PLA
- **4 mm brim** on trunks, branches, mushroom stems and grass tufts

| Group | Time | Weight |
|---|---|---|
| Pot | 5 h 19 min | 157 g |
| White ground plate | 2 h 23 min | 55 g |
| Stand, panel, bridge, small tree trunks | 2 h 31 min | 51 g |
| Ring and cover | 1 h 35 min | 50 g |
| Bonsai trunk and branches | 2 h 07 min | 27 g |
| Green canopies and low plants | 2 h 37 min | 37 g |
| Red canopies and flowers | 1 h 29 min | 21 g |
| Pond, tuft, lantern, rocks | 54 min | 14 g |
| Mushrooms | 17 min | 3 g |

Times and weights come from slicing with a Kobra 3 Max profile: about **19 hours and 420 g** in total.

A ready project for the Kobra 3 Max is in [`downloads/zen_garden_kobra3max.3mf`](downloads/zen_garden_kobra3max.3mf) (Anycubic Slicer Next): 9 plates, one filament per plate, with quantities, walls and brims already set.

![All printed parts, numbered](images/parts.png)

| Folder | Parts (quantity if more than one) |
|---|---|
| `stl/2_white` | `mushroom_large_stem`, `mushroom_medium_stem` ×2, `mushroom_small_stem` ×2, `garden_plate` |
| `stl/6_glow_light_blue` | `tuft_2`, `pond` |
| `stl/5_glow_red` | `tree_1_canopy`, `tree_2_canopy`, `tree_3_canopy`, `tree_4_canopy`, `tree_5_canopy`, `tree_6_canopy`, `tree_7_canopy`, `lotus_flower` ×2 |
| `stl/4_glow_green` | `bonsai_canopy_1`, `bonsai_canopy_2`, `bonsai_canopy_3`, `bonsai_canopy_4`, `bonsai_canopy_5`, `bonsai_canopy_6`, `bonsai_canopy_7`, `bonsai_canopy_8`, `cypress`, `tuft_1`, `lantern_flame`, `moss_1`, `moss_2`, `water_lily_1`, `water_lily_2`, `water_lily_3` |
| `stl/7_glow_purple` | `mushroom_large_cap` ×2, `mushroom_large_stem`, `mushroom_medium_cap` ×3, `mushroom_medium_stem`, `mushroom_small_cap` ×3, `mushroom_small_stem` |
| `stl/3_grey` | `lantern_body`, `lantern_roof`, `rock_1`, `rock_2`, `rock_3`, `rock_4`, `rock_5` |
| `stl/1_brown` | `tree_1_trunk`, `tree_2_trunk`, `tree_3_trunk`, `tree_4_trunk`, `tree_5_trunk`, `tree_6_trunk`, `tree_7_trunk`, `bonsai_branch_1`, `bonsai_branch_2`, `bonsai_branch_3`, `bonsai_branch_4`, `bonsai_branch_5`, `bonsai_branch_6`, `bonsai_branch_7`, `bonsai_trunk`, `control_panel`, `stand`, `bridge_deck`, `bridge_railing` ×2, `moon_gate_cover`, `moon_gate_body`, `alignment_pin` ×19, `pot` |

## Assembly

1. Glue the pot to the stand with 4 pins.
2. Fit button, slide switch and jack in the control panel, then mount it on the back.
3. Fix perfboard and LM2596 inside the pot.
4. Stick the UV strip inside the ring and close the cover.
5. Join branches and canopies of the bonsai, then the small trees.
6. Push the ring into the ground plate, then bring the bonsai through it **from the front**.
7. Glue rocks, pond, lantern, mushrooms and plants in their seats.
8. Plug in the connectors and lower the plate on the pot, without glue.

![Ring first, then the bonsai from the front](images/ring_step.png)

## Wiring

![Wiring block diagram](images/wiring_diagram.png)

| D1 mini pin | Connection |
|---|---|
| D1 | 1 kΩ → base of the BC337, which drives the 2SD882 |
| D2 | button to GND |
| A0 | photoresistor to 3V3 and 10 kΩ to GND |
| 5V and GND | LM2596 output |

- Set the LM2596 to **5.0 V** before you connect the D1 mini.
- The slide switch is rated **0.3 A**: it only carries the LM2596 current, the strip current goes through the 2SD882.
- **Never USB and 12 V together** with the switch on I.
- **Do not stare at the lit UV LEDs.**

Full schematic: [images/schematic.png](images/schematic.png)

## Getting started

1. Install the **esp8266** core and the **PubSubClient** and **ArduinoJson** 7 libraries.
2. In `firmware/giardino_zen_bonsai` copy `secrets.example.h` to `secrets.h` and fill in WiFi, MQTT and OTA data.
3. Select **LOLIN(WEMOS) D1 R2 & mini** and upload from USB, with the 12 V disconnected.
4. Open `http://giardino-zen.local`. In the dark press **Usa la luce attuale come soglia** (use current light as threshold).

The photoresistor sits in the garden, so it also sees the UV LEDs. Every 10 minutes the firmware **turns them off for 3 seconds**, reads the real room light and turns them back on. A short press of the button switches the LEDs by hand for 60 minutes, a 2 second press returns to automatic.

| Setting (web page and Home Assistant) | Default | Range |
|---|---|---|
| Dark threshold | 15 % | 0 to 100 |
| Hysteresis | 5 % | 0 to 30 |
| Minutes on / off | 60 / 60 | 1 to 720 |
| LED brightness | 100 % | 5 to 100 |
| Manual time | 60 min | 0 = no limit |
| Light check interval | 10 min | 1 to 60 |

With an MQTT broker the device **Giardino Zen** appears in Home Assistant by itself. Without WiFi or MQTT the garden keeps working on its own.

The bonsai sits in the middle of the ring and gets most of the UV light. The front of the garden gets about one twentieth of it (calculated), so it takes longer to charge.

## Files

| Folder | Content |
|---|---|
| `stl/` | parts sorted by filament colour |
| `step/` | STEP files of the geometric parts |
| `cad/` | parametric CadQuery source |
| `firmware/` | Arduino sketch for the D1 mini |
| `docs/` | guides in English and Italian |
| `images/` | renders and wiring diagrams |
| `downloads/` | zip packages and a preview STL with all the parts |

Last modified: 24/12/2026

## License

- Code: [MIT](LICENSE)
- 3D models, diagrams and images: [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)

---

**Author:** Massimiliano Sandrin - **[eMGi.it](https://www.emgi.it)** · Questions and comments below the article on the website.
