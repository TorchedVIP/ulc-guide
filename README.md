# UL-C Guide

A small Flipper Zero external app that displays basic MIFARE Ultralight C
reference information. This starter version is a display-only guide; it does
not scan cards, read memory, authenticate, recover keys, or bypass protections.

## Build on GitHub (phone-friendly)

1. Create a new GitHub repository.
2. Upload the contents of this folder, keeping the `.github/workflows/build.yml`
   path intact.
3. Open the repository's **Actions** tab.
4. Select **Build Flipper app**, then **Run workflow** (or push a commit).
5. When the run finishes, open it and download the `ulc-guide-fap` artifact.
6. Extract the artifact ZIP to obtain the `.fap` file.

The app is built using the official Flipper Devices uFBT GitHub Action.
SDK compatibility with a particular Unleashed release should be tested before use.
