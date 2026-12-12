# CYD-EYE-OF-RA (Phase 1) — 3D Print & Assembly Guide

Custom 3-piece, **100% support-free** handheld enclosure for this semester's portable **CYD-EYE-OF-RA** build (`ESP32-2432S028R` + `3.7V LiPo 500–600mAh` + `TP4056 USB-C` + `MT3608 5V Boost` + `3-Pin SPDT Mini Slide Switch` + `microSD`).

---

## 1. Files Included

| File | Purpose | Print? | Dimensions (L × W × H) |
| :--- | :--- | :---: | :--- |
| `eye_of_ra_front_bezel.stl` | Front faceplate with 45° touch chamfer & debossed Eye of Ra emblem | **Yes** | `102.0 × 67.0 × 7.6 mm` |
| `eye_of_ra_mid_guard.stl` | Internal electrical-isolation divider & CYD PCB support tray | **Yes** | `96.1 × 63.0 × 6.8 mm` |
| `eye_of_ra_back_shell.stl` | Rear shell with LiPo/TP4056/MT3608/Switch cradles & ports | **Yes** | `102.0 × 67.0 × 21.8 mm` |
| `eye_of_ra_full_assembly_preview.stl` | Combined CAD preview for visual inspection | **NO** | `102.0 × 67.0 × 29.4 mm` |
| `generate_case.py` / `eye_of_ra_case_phase1.scad` | Parametric CAD sources (edit tolerances & regenerate if needed) | Source | — |

---

## 2. Verified Dimensions & Clearances

* **Assembled Outer Size:** **`102.0 mm (W) × 67.0 mm (H) × 29.4 mm (Thickness)`**
* **CYD 2.8" (`ESP32-2432S028R`) Fit:**
  * PCB pocket: `86.7 × 50.7 × 1.6 mm` (`+0.35 mm` per-side print clearance), with left ESP-WROOM-32 antenna relief (`1.6 mm`) and right `P1` internal JST wire bay (`8.5 mm` deep — keeps your battery wires 100% inside the case!).
  * **Zero-Ghost-Touch Protection:** The Front Bezel clamps strictly on the bare yellow PCB outer margins (`x = 0..6.8` & `78.2..86.0 mm`) while leaving a **`0.4 mm` air gap** over the `70 × 50 mm` resistive XPT2046 touchscreen glass so it never triggers phantom touches.
  * **Off-Center Active LCD Window:** `59.0 × 44.6 mm` aperture shifted toward the WROOM side (`11.0 mm` from left edge, `17.4 mm` from USB right edge) to align with the CYD's `57.6 × 43.2 mm` active pixels, plus a `45°` outward chamfer for stylus/finger access.
* **Internal Power Cradles (Rear Compartment, `12.8 mm` clear Z-height):**
  * **LiPo Battery Bay:** `47.0 × 35.0 × 12.8 mm` (fits `503035`, `602535`, `603035`, `503040` `500–600 mAh` cells) behind a smooth `2.2 mm × 5.0 mm` protective firewall rib.
  * **TP4056 USB-C Charger:** `30.5 × 18.4 mm` pocket with a solid rear backstop wall (absorbs USB-C plug force) + back-face **Charge LED viewport hole**.
  * **MT3608 5V Boost Converter:** `39.5 × 18.4 × 12.8 mm` pocket (clears tall vertical trimpots up to `11.5 mm`) + rear cooling louvers.
  * **Mini Slide Switch (3-Pin SPDT):** `9.2 × 4.6 mm` top-wall pocket (`SS12D00` / `SS12F15` standard) with a `6.8 × 3.6 mm` top toggle slot.
* **External Access Ports (All Verified `0.000 mm³` Clearance):**
  * **Right Edge (Lower):** Deep recessed **Micro-USB (`USB1`)** firmware flashing window (`FLASH`).
  * **Right Edge (Upper):** **USB-C (`TP4056`)** battery charging port (`CHG`).
  * **Bottom Edge:** **microSD (`TF`)** card slot with deep `24 mm` ergonomic thumb-scoop.
  * **Top Edge:** **ON / OFF** slide switch slot.
  * **Back Face:** **`RESET`** & **`BOOT`** paperclip/stylus pinholes + **TP4056 Charge LED** hole.

---

## 3. Recommended 3D Printer / Slicer Settings

All 3 printable `.stl` files are **pre-oriented flat on `Z = 0`** in their optimal print orientation:
* **Material:** PLA or PETG (matte black/dark obsidian body + gold/amber front bezel looks great for *Eye of Ra*!)
* **Nozzle:** `0.4 mm`
* **Layer Height:** `0.20 mm`
* **Wall Loops / Perimeters:** `3` (`1.2 mm` shells)
* **Top / Bottom Shell Layers:** `4–5`
* **Infill:** `20%` Gyroid or Grid
* **Supports:** **OFF (None required!)**
* **Brim:** Optional (not needed on clean PEI beds)
* **Estimated Filament:** ~67.5 cm³ (~80 g PLA total for all 3 parts)

---

## 4. Hardware Needed for Assembly

* **`4 × M3 × 16 mm`** machine or socket-head cap screws *(inserts into rear counterbores and self-taps `5.0 mm` directly into the Front Bezel's `Ø 2.60 mm` pilot bores — no nuts or heat-set inserts required!)*
* Thin **foam double-sided tape** (or hot glue dab) to hold the LiPo pouch, TP4056, MT3608, and Mini Slide Switch firmly in their printed cradles.

---

## 5. Step-by-Step Assembly & Safety Checklist

1. **STOP — Calibrate MT3608 FIRST:** Before putting anything inside the case, wire `LiPo → TP4056 → Slide Switch → MT3608`, turn the switch **ON** with the CYD **disconnected**, and adjust the MT3608 brass trim screw until a multimeter reads **`5.00 V`** across `OUT+`/`OUT-`. Flip the switch **OFF**.
2. **Seat Rear Power Modules in `Back Shell`:**
   * Stick the **3.7V LiPo** flat inside the left Battery Bay (leads exiting top-right notch).
   * Seat **TP4056** into the top-right cradle so its USB-C port aligns with the right-wall slot and its rear edge touches the solid backstop wall.
   * Seat **MT3608** into the bottom-right cradle above the cooling vents.
   * Press-fit the **3-Pin SPDT Mini Slide Switch** into the top-wall pocket so the toggle pokes through the top slot (secure with a tiny dab of hot glue on its rear tabs if loose).
   * Route the 2-wire `5V / GND` `P1` JST pigtail upward at the right side (`x ≈ 86–94 mm, y ≈ 29–40 mm`).
3. **Drop In `Mid-Guard` Isolation Tray:**
   * Pass the `P1` JST plug up through the right-hand slot in `Mid-Guard`.
   * Seat `Mid-Guard` flat onto the 4 corner ledges inside `Back Shell` (its 4 corner collars self-center into the Back Shell wall scallops).
4. **Install `ESP32-2432S028R` (CYD) & `Front Bezel`:**
   * Plug the 2-wire power plug into **`P1`** (confirm `VIN` & `GND` match your board's silkscreen!).
   * Drop the CYD face-up onto `Mid-Guard`'s 4 support pads (check that `USB1` aligns with the lower-right window and `TF` microSD aligns with the bottom thumb-scoop).
   * Place `Front Bezel` over the CYD (it clamps gently on the yellow PCB margins without touching the screen glass).
5. **Fasten with `4 × M3 × 16 mm` Screws:**
   * Drive all 4 M3 screws in from the recessed rear corner holes until snug (do not overtighten into PLA).
6. **Daily Use Rule:**
   * Charge the battery **only** via the upper-right **TP4056 USB-C** port.
   * **Always flip the Top Slide Switch OFF** before plugging a Micro-USB cable into the lower-right **CYD `USB1`** port for firmware flashing!
