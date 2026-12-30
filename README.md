# UL-C Guide

UL-C Guide is a button-driven MIFARE Ultralight C (MF0ICU2) reference with
an NFC reader-field detector for Flipper Zero.

## In-app topics

- **Overview:** interface, UID, page count, and user-memory capacity.
- **Memory map:** manufacturer/lock bytes, OTP, user pages, counter,
  configuration, and key-page locations.
- **3DES authentication:** a high-level explanation of mutual challenge-response.
- **Access protection:** the roles of AUTH0 and AUTH1.
- **Locks and counter:** irreversible lock behavior and the one-way counter.
- **Diagnostics:** basic reader/tag compatibility checks.
- **NFC Field Monitor:** passively detects a nearby ISO14443-A reader's RF
  carrier using the Flipper NFC chip's external field detector.

## NFC monitor scope

The monitor detects an active reader field. It does not detect an unpowered
passive card by itself, identify the card, or decode NFC commands and responses.
A full protocol sniffer is a separate capability and must not be confused with
RF field detection.

The app does not recover keys, extract credentials, bypass authentication,
or modify card memory.

## Controls

- **Up / Down:** move through the menu.
- **OK:** open the selected topic or start the field monitor.
- **Back:** return to the menu, stop the monitor, or exit.

The menu uses the full display area; there is no on-screen button legend.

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

## Reference

Memory organization and authentication configuration are based on NXP's
[MIFARE Ultralight C (MF0ICU2) documentation](https://docs.nxp.com/bundle/MF0ICU2/page/topics/memory_organization.html).
