# Update your Aquarius+ to V1.8a

Install V1.8a from an SD card once. After that, your Aquarius+ can download future firmware updates from the 1stage repository.

## Find your download

| Firmware version | Downloads |
| --- | --- |
| V1.8 and earlier | [Archived Aquarius+ releases](https://github.com/fvdhoef/aquarius-plus/releases) |
| V1.8a (Repo Transition) | [V1.8a firmware release](https://github.com/1stage/aquarius-plus/releases/tag/V1.8a) |

## Install V1.8a from SD

1. On the Aquarius+, open **Ctrl+Tab → Version** and check the version under **ESP**. If it shows V1.8a or later, go to [Future updates](#future-updates).
2. Back up your SD card. Download `aquarius-plus.bin` from the **Assets** list on the [V1.8a release page](https://github.com/1stage/aquarius-plus/releases/tag/V1.8a). Copy it to the top level of the SD card, outside any folder.
3. Open **Ctrl+Tab → ESP settings → System update from SD card** and wait for the Aquarius+ to restart.
4. Open **Ctrl+Tab → Version** again and confirm that **ESP** shows **V1.8a**.

## Future updates

Open **Ctrl+Tab → ESP settings → System update from GitHub**. Select the version shown if it is newer than the one you have installed. The updater checks the [1stage Releases page](https://github.com/1stage/aquarius-plus/releases).

## Roll back to older firmware

Put the [stock V1.8 `aquarius-plus.bin`](https://github.com/fvdhoef/aquarius-plus/releases/download/V1.8/aquarius-plus.bin) at the top level of the SD card and choose **Ctrl+Tab → ESP settings → System update from SD card**. After restarting, check for **V1.8** under **ESP**. Stock V1.8 checks Frank’s archived repository for GitHub updates. For an earlier release, follow the instructions on its [release page](https://github.com/fvdhoef/aquarius-plus/releases).
