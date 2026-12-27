# Aquarius+ releases and rollback

Keep using your current firmware during the repository handoff. If you need a fresh copy of stock V1.8, download it from the [V1.8 release page](https://github.com/fvdhoef/aquarius-plus/releases/tag/V1.8).

## Find your download

| Release | Downloads |
| --- | --- |
| V1.8 and earlier | [Archived Aquarius+ releases](https://github.com/fvdhoef/aquarius-plus/releases) |
| Releases published after the handoff | [1stage Aquarius+ releases](https://github.com/1stage/aquarius-plus/releases) |

Open the release for the version you want and use its **Assets** list. Choose the firmware for your board, the emulator for your platform, or the matching SD card ZIP.

## Install or roll back firmware from SD

1. Check your board revision and current firmware version, and back up the SD card.
2. Download `aquarius-plus.bin` for the target release and copy it to the root of the SD card. If the historical release supplies a firmware ZIP, follow that release’s installation instructions.
3. On the Aquarius+, open **Ctrl+Tab → ESP settings → System update from SD card**. Let the update finish and the board restart.
4. Open **Ctrl+Tab → Version** and check the installed firmware version under **ESP**. If you want to use the BASIC ROM bundled with the firmware, move any SD-root `sysrom.bin` override aside and restart.

Installing stock V1.8 also restores the archived repository as the board’s GitHub update source. [Hardware update instructions](https://github.com/1stage/aquarius-plus/wiki/AquariusPlus-User-Guide-%E2%80%90-Setting-Up-the-System#hardware-updates)

## Switch to 1stage when a migration release is available

Stock V1.8 checks the archived repository when you choose **System update from GitHub**. Once the [1stage Releases page](https://github.com/1stage/aquarius-plus/releases) offers a stable migration firmware for your board, follow that release’s instructions to install it from SD. After the board reboots into the migration firmware, its GitHub updater will check 1stage for later releases.

## Roll back the emulator

Download the emulator for your platform from the target release. On Windows, extract the portable ZIP into its own directory. Use the bundled SD folder or the matching `AquariusPlusDisk` ZIP if the release supplies it separately. Keep a backup of your projects and saves before opening them in an older emulator.
