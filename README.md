# UL-C Guide

UL-C Guide is a read-only NFC inspection and passive RF field-monitoring app for Flipper Zero (Unleashed-compatible external FAP).

## Modules

The native Flipper submenu keeps each function independently selectable:

- **Read NFC Card** — detects ISO14443-A cards and captures their UID, ATQA, and SAK. When the native scanner identifies MIFARE Ultralight, it routes the card to the Ultralight poller for page reads.
- **Page Viewer** — browses Ultralight pages captured by the reader with Up/Down, showing four raw bytes and printable ASCII. Only pages actually read are browsable.
- **Card Diagnostics** — displays UID, ATQA, and SAK for ISO14443-A cards; for Ultralight tags it also displays pages read/total, static lock bytes, and AUTH0/ACCESS configuration when those pages were exposed.
- **RF Field Monitor** — passively watches for an external 13.56 MHz NFC carrier and counts field-on transitions.
- **Skimmer Sweep** — runs the same passive field monitor with skimmer-audit labeling. It reports RF field activity; it cannot prove that a skimmer is present or distinguish a legitimate reader/phone from a malicious device.
- **Self-Test** — runs the app's software UID-length checks. Hardware checks require physical tags and a separate test pass.
- **3DES Known-Key Test** — accepts one 16-byte (32 hex character) key from the operator and tests it against an Ultralight C card only. It does not guess, enumerate, recover, or store keys persistently.

## Safety and limits

- Card memory is read-only. The app does not write, format, or lock tags.
- Ordinary reads skip authentication and read only data the tag exposes without a key.
- The 3DES test uses only the key explicitly entered for that run. The key is cleared from app memory after the authentication result or app exit.
- The RF monitor does not transmit NFC commands. A field indication is only evidence of a nearby 13.56 MHz carrier; it is not a skimmer verdict.
- The Flipper's built-in NFC antenna can detect nearby NFC fields, but it cannot inspect the inside of an ATM/POS slot or guarantee detection of passive, shielded, non-NFC, or intermittently powered skimmers.
- No payment-card data collection, credential extraction, cloning, or access-control bypass is implemented.

## Hardware test checklist

Use cards and readers you own or are authorized to test.

1. **Build/install:** install the latest successful `ulc-guide-fap` artifact from GitHub Actions.
2. **Software self-test:** open Self-Test and confirm the UID-length checks pass.
3. **Read path:** test a known Ultralight/NTAG tag and an Ultralight C tag. Confirm the status changes from searching to selected/read, UID appears, and the page count is plausible.
4. **Page viewer:** browse up and down; compare visible page bytes with the built-in NFC app's readout for the same tag.
5. **Diagnostics:** compare UID, ATQA, SAK, lock bytes, and any visible configuration bytes with the built-in NFC app or tag datasheet.
6. **Protected memory:** use a tag with protected pages and confirm the app reports only readable pages; it must not try dictionary keys.
7. **Known-key auth:** on an Ultralight C test tag, enter its known 16-byte key and confirm a correct key succeeds. Repeat with an intentionally incorrect key and confirm it fails. Do not use keys you are not authorized to test.
8. **RF monitor:** start the monitor with no nearby reader, then bring a known NFC reader/phone near the Flipper and move it away. Confirm the field state and event count change. Repeat in a different RF environment to observe false positives/background fields.
9. **Skimmer sweep:** perform the same field test around a known benign NFC reader. Treat any field activity as a prompt for physical inspection, not proof of a skimmer.

Record the Flipper model, Unleashed version, tag type, and observed result for each hardware test. CI compilation alone does not certify RF behavior on the device.

## Build

GitHub Actions builds the FAP with uFBT against the release SDK. Open the repository's **Actions** tab, select the latest successful **Build Flipper app** run, and download the `ulc-guide-fap` artifact ZIP.
