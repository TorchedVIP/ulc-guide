# UL-C Guide

UL-C Guide is a read-only NFC inspection and passive RF field-monitoring app for Flipper Zero (Unleashed-compatible external FAP).

## Modules

The native Flipper submenu keeps each function independently selectable:

- **Read NFC Card** — detects ISO14443-A cards and captures their UID, ATQA, and SAK. When the native scanner identifies MIFARE Ultralight, it routes the card to the Ultralight poller for page reads.
- **Page Viewer** — browses Ultralight pages captured by the reader with Up/Down, showing four raw bytes and printable ASCII. Only pages actually read are browsable.
- **Card Diagnostics** — displays UID, ATQA, and SAK for ISO14443-A cards; for Ultralight tags it also displays pages read/total, static lock bytes, and AUTH0/ACCESS configuration when those pages were exposed.
- **MIFARE Classic skimmer** — not implemented yet. The previous RF field monitor and Skimmer Sweep were the same passive field detector and have been removed rather than presented as two different functions.
- **Self-Test** — runs the app's software UID-length checks. Hardware checks require physical tags and a separate test pass.
- **3DES Known-Key Test** — accepts one operator-supplied 16-byte key for a controlled Ultralight C authentication test. It does not guess or recover keys.
- **NFC Sniff** — a separate app for operator-started passive RF captures. It supports ISO14443-A/B, ISO15693, and FeliCa, decodes frames, and can save/open traces. It uses the ST25R3916 transparent receiver and DMA sampling; it is not the lightweight Listener Test.

## Current implementation status

- The native read, page viewer, diagnostics, software self-test, and operator-supplied 3DES authentication path are present in the current app source. The 3DES callback now uses the firmware poller's `tdes_key` authentication field rather than the dictionary-attack interface.
- NFC Sniff is built as a separate FAP with its protocol decoders embedded as plugins. Its capture ring, trace log, and decoder workspace are allocated only after the sniffer starts; UL-C Guide itself does not reserve that memory. Capture uses exclusive NFC-chip access and restores the saved receiver registers and HAL power state before releasing the bus. A capture can still fail on a device with insufficient free contiguous heap, and the app reports overruns or incomplete traces rather than silently treating them as complete.
- The sniffer is passive and does not transmit, emulate, replay, authenticate to, or modify cards. Treat saved traces as sensitive because raw RF frames may contain information exchanged by nearby devices; only capture systems you own or are authorized to test.

## NFC Sniff attribution and license

The NFC Sniff capture and decoder components are derived from [NFC_Sniff](https://github.com/zinongli/NFC_Sniff) by Torron and are licensed under GPL-3.0-or-later. The upstream license is included at `nfc_sniff/LICENSE`. The passive receiver setup also includes attribution in its source header to the Fantasi project.

## Safety and limits

- Card memory is read-only. The app does not write, format, or lock tags.
- Ordinary reads skip authentication and read only data the tag exposes without a key.
- The 3DES test uses only the key explicitly entered for that run. The key is cleared from app memory after the authentication result or app exit.
- The app does not perform covert credential collection, card cloning, or key-recovery attacks. A future MIFARE Classic module should be an explicitly operated, read-only card-audit tool for cards the operator owns or is authorized to test.
- No payment-card data collection, credential extraction, cloning, or access-control bypass is implemented.

## Hardware test checklist

Use cards and readers you own or are authorized to test.

1. **Build/install:** install the latest successful `ulc-guide-fap` artifact from GitHub Actions. The same build also produces the separate `nfc-sniff` app.
2. **Software self-test:** open Self-Test and confirm the UID-length checks pass.
3. **Read path:** test a known Ultralight/NTAG tag and an Ultralight C tag. Confirm the status changes from searching to selected/read, UID appears, and the page count is plausible.
4. **Page viewer:** browse up and down; compare visible page bytes with the built-in NFC app's readout for the same tag.
5. **Diagnostics:** compare UID, ATQA, SAK, lock bytes, and any visible configuration bytes with the built-in NFC app or tag datasheet.
6. **Protected memory:** use a tag with protected pages and confirm the app reports only readable pages; it must not try dictionary keys.
7. **Known-key auth:** on an Ultralight C test tag, enter its known 16-byte key and confirm a correct key succeeds. Repeat with an intentionally incorrect key and confirm it fails. Do not use keys you are not authorized to test.
8. **NFC Sniff:** test only with a reader and card you own or are authorized to test. Start with short captures, confirm reader/tag frame counts and CRC status, then check that the built-in NFC app and other NFC functions still work after leaving the sniffer. If a trace reports data loss or is marked incomplete, do not rely on it for protocol conclusions.
9. **Retry handling:** intentionally move a tag away during a read, confirm the incomplete state appears, then press the center button to retry while holding the tag still.

Record the Flipper model, Unleashed version, tag type, and observed result for each hardware test. CI compilation alone does not certify RF behavior on the device.

## Build

The NFC Sniff plugin entrypoint and protocol decoders are built as separate embedded FAL plugins with paths relative to their source directories. Its small UI icon assets are included under `nfc_sniff/images`.

GitHub Actions builds the FAP with uFBT against the release SDK. Open the repository's **Actions** tab, select the latest successful **Build Flipper app** run, and download the `ulc-guide-fap` artifact ZIP. The ZIP is expected to contain both `ulc_guide.fap` and `nfc_sniff.fap`; the NFC Sniff protocol plugin headers use explicit relative paths so each embedded plugin compiles independently.
