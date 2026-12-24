# Video creation prompt

Create a polished, **45–60 second product demonstration video** of Waterline, a smart rotary controller for managing a swimming pool and two spas.

## Source material

Work from the root of the Waterline checkout.

- Run `python build_demo.py` and open `Waterline-demo.html` for the fully interactive offline simulator.
- Read `README.md` and `ELECROW.md` to understand the functionality.
- Review `dial.js` and `session.js` for the rendering and simulation logic.

Use the actual simulator to generate the video. You may create a dedicated recording harness to automate interactions, advance simulated time and render smooth, high-resolution footage. Preserve the actual interface design.

**Do not connect to or change any real pool equipment.**

## Creative direction

Produce a premium, minimalist product demonstration in the style of an Apple or Nest hardware launch video.

- 1920 × 1080, 16:9, preferably 60 fps.
- Feature the silver, knurled rotary knob prominently against a clean, softly lit background.
- Preserve the circular display, metallic bezel, animated temperature ring and matching RGB ambient lighting.
- Hide the browser, dashboard, simulator controls and development tools.
- Use gentle camera movements, close-ups and elegant transitions.
- Illustrate touch, rotation and physical push interactions with subtle visual cues.
- Use short, readable on-screen captions synchronized with each demonstration.
- No narration. Subtle instrumental background music is optional.

## Storyboard

### 0–5 seconds — Introduction

Reveal the knob with its blue illuminated ring.

*Waterline*\
*Your pool and spas. One simple control.*

### 5–10 seconds — Choose your water

Rotate through Pool, Pool Spa and Master Spa, showing their individual temperatures.

*Rotate to choose.*

### 10–16 seconds — One-touch heating

Tap Start spa. Show the rotating red-and-blue ring, matching ambient illumination, current water temperature, estimated time to target and two-hour countdown.

*One touch to start.*\
*Know when it’ll be ready.*

### 16–21 seconds — Adjust the temperature

Tap the temperature, rotate the bezel to adjust the target, and save.

*Tap. Rotate. Set.*

Mention the default temperatures of 89°F for the pool and 104°F for spas, with temporary overrides.

### 21–30 seconds — Automatic jets and air

Select Air while the spa is warming. Show the queued indicator and “Jets start at 102°” message.

Accelerate the simulation to demonstrate automatic jet activation two degrees below target, with streaming water and rising air bubbles.

Demonstrate tapping the jet text to start early, tapping the spray to stop, and toggling Air independently.

*Jets start automatically.*\
*Add air or take control anytime.*

### 30–34 seconds — Ready

Reach 104°F. Show the solid red ring and matching ambient glow.

*Ready when you are.*

### 34–40 seconds — Lighting

Physically push the knob to enter its menu, rotate to Light color, push to select, and rotate through several solid colors and animated lighting programs. Show the matching color previews.

*Push for more.*\
*Set the mood.*

### 40–46 seconds — Temperature history

Open Daily log. Rotate through different days of water and air temperature graphs. Tap to switch to the minute-by-minute log and rotate to scroll.

*Explore your temperature history.*

### 46–53 seconds — Automatic shutdown

Demonstrate Stop, the two-hour automatic spa timeout, and restoration of pool heating when the attached spa finishes. Briefly illustrate the overnight reset of temporary settings and lighting overrides.

*Automatic two-hour spa shutoff.*\
*Temporary settings reset overnight.*

### 53–60 seconds — Closing product shot

Return to a beautifully lit close-up of the physical knob with its blue ambient glow. Finish with a clean title card containing the following text.

**Waterline**\
*Pool & Spa Control*

Designed for the\
**ELECROW CrowPanel 1.28″ ESP32-S3 Rotary Display**\
240 × 240 IPS Capacitive Touchscreen\
**Part No. DHE38128D**

Include a discreet “Interactive prototype” designation so the video accurately represents the current development stage.

## Deliverables

Produce the finished MP4 video, a high-quality poster frame and the reusable video-generation source files. Keep the production files in a separate temporary project folder outside the checkout.

Render and inspect the finished video before delivery. Ensure captions are legible, interactions are accurate, animation is smooth, temperatures are consistent and the ambient lighting matches the display throughout.

Prioritize a compelling, concise product demonstration over a tutorial. The viewer should understand the entire product without hearing a single spoken word.
