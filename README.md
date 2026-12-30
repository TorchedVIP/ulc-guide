# UL-C Guide

UL-C Guide is a Flipper Zero external app focused on MIFARE Ultralight C
card identification and read-only inspection.

## Current functionality

- **Scan NFC Card:** uses the firmware NFC scanner and protocol pollers to
  search for supported contactless card protocols. The scan view displays
  the detected protocol names and continues scanning until Back is pressed.

The scanner follows the same protocol-discovery architecture used by the
built-in Flipper NFC application. It is a first identification step; it does
not yet perform a full Ultralight C memory read or display the card UID.

## Planned read-only features

- Identify MIFARE Ultralight C specifically using its version response.
- Display UID, ATQA, SAK, and supported card metadata.
- Read accessible pages and configuration information without modifying them.
- Test authentication only with a key supplied by the card owner.

The app will not recover secret keys, extract credentials, bypass authentication,
or write/lock card memory.

## Controls

- **Up / Down:** navigate the native Flipper submenu.
- **OK:** start scanning for a card.
- **Back:** stop scanning and return to the menu.

## Build

The GitHub Actions workflow builds the external app with uFBT and uploads
the resulting `.fap` as the `ulc-guide-fap` artifact. Open the repository's
Actions tab, select the latest successful **Build Flipper app** run, and
download the artifact ZIP.
