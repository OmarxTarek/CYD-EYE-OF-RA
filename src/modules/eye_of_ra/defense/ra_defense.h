#pragma once

namespace eye_of_ra {

// Feature #1: Evil-Twin & Security Downgrade Guard (0 TX passive beacon monitor)
void runRaWatchdog();

// Feature #2: BLE Personal Tracker & AirTag / SmartTag / Tile Guard (0 TX passive BLE scan)
void runBleSentinel();

// Feature #4: Portable 2.4 GHz Wireless IDS (Deauth + Beacon-Spam detector with SD CSV logging)
void runRaShieldIds();

} // namespace eye_of_ra
