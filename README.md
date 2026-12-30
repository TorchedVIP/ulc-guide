# UL-C Guide

UL-C Guide is an educational, button-driven reference for the MIFARE
Ultralight C (MF0ICU2) contactless IC. It is designed as an external Flipper
Zero app and can be built with the official uFBT GitHub Action.

## In-app topics

- **Overview:** interface, UID, page count, and user-memory capacity.
- **Memory map:** manufacturer/lock bytes, OTP, user pages, counter,
  configuration, and key-page locations.
- **3DES authentication:** a high-level explanation of mutual authentication.
- **Access protection:** the roles of AUTH0 and AUTH1.
- **Locks and counter:** irreversible lock behavior and the one-way counter.
- **Diagnostics:** basic reader/tag compatibility checks.

## Controls

- **Up / Down:** move through the topic list.
- **OK:** open the selected topic.
- **Back:** return to the list, or exit from the list.

## Safety and scope

This app is a read-only educational reference. It does not communicate with
cards, read or write card memory, perform authentication, handle keys, recover
credentials, or bypass access controls. Never set irreversible lock bits or
change authentication settings on a card unless you are authorized and have
verified the intended configuration.

## Build

The workflow in `.github/workflows/build.yml` builds the external app with the
Flipper Devices uFBT GitHub Action and uploads the resulting `.fap` as the
`ulc-guide-fap` Actions artifact.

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
