# UL-C Guide

UL-C Guide is a button-driven reference and RF field monitor for the MIFARE
Ultralight C (MF0ICU2) contactless IC. It is designed as an external Flipper
Zero app and can be built with the official uFBT GitHub Action.

## In-app topics

- **Overview:** interface, UID, page count, and user-memory capacity.
- **Memory map:** manufacturer/lock bytes, OTP, user pages, counter,
  configuration, and key-page locations.
- **3DES authentication:** a high-level explanation of mutual challenge-response.
- **Access protection:** the roles of AUTH0 and AUTH1.
- **Locks and counter:** irreversible lock behavior and the one-way counter.
- **Diagnostics:** basic reader/tag compatibility checks.
- **NFC Field Monitor:** uses the Flipper NFC transport in ISO14443-A listener
  mode to count RF field-on and field-off events.

## NFC monitor scope

The field monitor reports when an ISO14443-A reader field is detected or lost.
It is an RF activity indicator, **not a passive packet sniffer**: it does not
capture arbitrary reader-to-card traffic, decode complete command/response
sessions, or record authentication exchanges. The Flipper's NFC transport
API and hardware mode determine which events are exposed to an app. A full
two-sided passive sniffer would require additional hardware/API support.

The app does not recover keys, extract credentials, bypass authentication,
or modify card memory.

## Controls

- **Up / Down:** move through the topic list.
- **OK:** open the selected topic or start the field monitor.
- **Back:** return to the list, stop the monitor, or exit from the list.

## Build

The workflow in `.github/workflows/build.yml` builds the external app with
the Flipper Devices uFBT GitHub Action and uploads the resulting `.fap` as
the `ulc-guide-fap` Actions artifact.

1. Open the repository's **Actions** tab.
2. Select **Build Flipper app**.
3. Run the workflow, or push a commit to trigger it.
4. Open the completed run and download **ulc-guide-fap**.
5. Extract the artifact ZIP to get the `.fap` file.

The app targets the release uFBT SDK. Verify compatibility with the exact
Unleashed firmware build installed on your Flipper Zero.

## Reference

Memory organization and authentication configuration are based on NXP's
[MIFARE Ultralight C (MF0ICU2) documentation](https://docs.nxp.com/bundle/MF0ICU2/page/topics/memory_organization.html).
