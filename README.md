# UL-C Guide

UL-C Guide is a compact Flipper Zero utility for MIFARE Ultralight C
development and NFC field diagnostics.

## Menu

The app uses Flipper's native Submenu view, so Up/Down selection, scrolling,
OK activation, and Back navigation behave like built-in Flipper applications.
The static reference/topic pages have been removed.

Current tool:
- **NFC Field Monitor:** detects an active reader's 13.56 MHz RF field using
  the Flipper NFC chip's external-field detector and counts field transitions.

## NFC field monitor scope

The monitor detects an active reader field. It does not detect an unpowered
passive card by itself, identify the card, or decode NFC commands and responses.
It is an RF field detector, not a passive packet sniffer.

The app does not recover keys, extract credentials, bypass authentication,
or modify card memory.

## Controls

- **Up / Down:** navigate the native scrolling menu.
- **OK:** launch the selected tool.
- **Back:** return from a tool or exit from the main menu.

## Build

The workflow in `.github/workflows/build.yml` builds the external app with
the Flipper Devices uFBT GitHub Action and uploads the resulting `.fap` as
the `ulc-guide-fap` Actions artifact.

1. Open the repository's **Actions** tab.
2. Select **Build Flipper app**.
3. Open the completed run and download **ulc-guide-fap**.
4. Extract the artifact ZIP to get the `.fap` file.

The app targets the release uFBT SDK. Verify compatibility with the exact
Unleashed firmware build installed on your Flipper Zero.
