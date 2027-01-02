# Updates

New versions of Solis install over Wi-Fi: Settings → General → **Software Update**. The watch looks once a day (a switch turns that off) or when asked. Nothing is installed until **Install now** is tapped.

| From | When it's offered | How it's trusted |
| --- | --- | --- |
| The latest [release on GitHub](https://github.com/jjzcru/solis/releases) | Its version is after the one in `solis.json` | HTTPS, and the firmware's SHA-256 |
| The Mac the watch was last flashed from, while `tools/dev/fw.sh serve` runs | It's any other build than the one running | A signature, and the firmware's SHA-256 |

The Mac is asked first. GitHub sees the watch's internet address, as any server does; the request says nothing else about it.

## From your Mac

```sh
tools/dev/fw.sh serve     # builds, then offers it until Ctrl+C
```

Then, on the watch: Software Update → Check for updates. Both must be on the same network, and it must let devices talk to each other (guest networks often don't). macOS may ask whether Python may accept connections: allow it.

The first build on a Mac makes a key, `firmware/update-key.pem`, which decides who may offer updates: see [How installing is protected](#how-installing-is-protected).

### From more than one Mac

Any Mac can flash the watch over the cable. Over Wi-Fi, the watch trusts one key: the one in the last build flashed over the cable. To send updates from two Macs, give both the same key **before building on the second**:

1. Store `firmware/update-key.pem` in a password manager. In 1Password: New Item → Document, drag the file in, and keep it in a private vault.
2. On the other Mac, clone the repository, download the file from there to `firmware/update-key.pem`, and run `chmod 600 firmware/update-key.pem`.
3. If that Mac had already built the firmware, delete its `firmware/update-key.pub`. The next build makes it again from the key.

With the 1Password command line tool, from the repository's folder:

```sh
op document create firmware/update-key.pem --title "Solis watch update key"    # the first Mac
op document get "Solis watch update key" --out-file firmware/update-key.pem    # the other
```

**If the key is lost,** the next build makes a new one; flash it over the cable once. **If someone else may have it,** delete `update-key.pem` and `update-key.pub`, and do the same: the watch then stops trusting the old one.

## Publishing a release

1. Set the version in `solis.json` on the release branch, and finish the release (see [Contributing](Contributing.md)).
2. On GitHub, publish a release for the tag. The first line of its text is what the watch shows as what's new.
3. The **Release** workflow (`.github/workflows/release.yml`) builds the firmware and attaches `solis.bin` and `solis-update.txt`. It refuses a tag that doesn't match `solis.json`. To attach them to a release that lacks them, run it by hand from the Actions tab; the tag must be from after this feature.

Watches look at the release marked *Latest*. Don't attach a firmware built on your Mac: one from GitHub doesn't carry anyone's key.

`solis-update.txt`, written by `tools/update/manifest.py`:

```
version 1.2.0
build 0123456789abcdef
size 1859920
sha256 0123…
notes A new face.
```

## Installing

The flash holds two places for Solis (`ota_0`, `ota_1`; see [Board and Firmware](Board-and-Firmware.md)). The new version is written to the one not running, so until the very end nothing has changed: losing Wi-Fi or power in the middle leaves the watch as it was. It needs 20 % of charge, or the charger. Settings and data aren't touched.

After the restart, the new version is on trial. If it runs for 15 seconds (`SOLIS_UPDATES_KEEP_MS`) it's kept. If it crashes or the watch is turned off before that, the next start goes back to the version before.

Flashing over the cable always works, and always starts what was flashed.

## How installing is protected

Whoever can install firmware controls the watch, its saved Wi-Fi passwords included. So an update passes each of these, in this order:

1. **Is the offer genuine?**
   - *GitHub:* the connection is HTTPS, and the watch checks the server's certificate against the authorities built into ESP-IDF. Another server can't pass for GitHub.
   - *The Mac:* the offer must carry a valid signature (ECDSA with a P-256 key, over SHA-256). The Mac signs with the private half, `update-key.pem`; the watch checks with the public half, which can check signatures but not make them.
2. **Is it an answer to this question?** (the Mac) Each time, the watch makes up a 128-bit random number, and the signature covers it. An answer recorded earlier and sent again is refused.
3. **Does its description make sense?** It comes from outside, so it's read strictly: a missing, overlong or odd value refuses it all. From GitHub, the version must also be newer than the one running.
4. **Did the user say so?** Nothing is downloaded or installed until **Install now** is tapped.
5. **Is the file the one announced?** Its size and SHA-256 must match the description. This is why the Mac can send it over plain HTTP: a file changed on the way doesn't match.
6. **Is it a whole firmware for this chip?** ESP-IDF checks the image before the watch is told to start from it.
7. **Does it work?** It's on trial for its first 15 seconds, with the version before ready to return.

Until the sixth, the running version hasn't been touched, and failing any of them leaves it in place.

### What someone could try

| Attempt | What happens |
| --- | --- |
| Offer a fake update on the same Wi-Fi | No valid signature: ignored, and logged |
| Send again an offer recorded earlier | It was signed for another number: ignored |
| Change the firmware on its way | The SHA-256 doesn't match: not installed |
| Download the firmware while the Mac offers it | They can. It holds only the public half of the key, and no passwords |
| Ask the Mac for other files | It serves `/solis.bin` and nothing else |
| Flood the network with false answers | The watch may miss the Mac's offer. Nothing gets installed |

### Where the key lives

- The private half is only in `firmware/update-key.pem`, readable by your user alone. Git ignores it (`.gitignore`), and it's never built into the firmware or sent to the watch.
- It isn't encrypted there: anyone who can read your files can copy it.
- The public half is in the firmware and in the watch's storage. It isn't a secret. Settings → General → Transfer or Reset → Erase Everything removes it from the storage, but a firmware built on your Mac puts it back when it starts. To stop trusting a Mac, install a release from GitHub, then erase everything.

### What this doesn't protect against

- **Someone with the watch and a cable.** They can flash anything over USB, and read the flash, saved Wi-Fi passwords included. ESP32's Secure Boot and flash encryption would prevent it, but they change the chip for good, and a mistake or a lost key can leave the board unusable. They're off.
- **Someone with your GitHub account, or write access to the repository.** A release they publish looks like any other. Releases aren't signed with a key of their own, only protected by HTTPS and GitHub. Use two-factor sign-in, and read the release before tapping Install now.
- **Someone with your `update-key.pem`, on the same Wi-Fi.** They can make a valid offer. It still has to be installed by hand.
- **A bad version that runs longer than 15 seconds.** It's kept. Flash over the cable, or install a fixed one.

## Where things are

| | |
| --- | --- |
| `ui/updates/solis_updates.c` | When to look, the battery rule, keeping the new version, restarting |
| `ui/updates/solis_update_info.c` | Reading the description and comparing versions; tested by `simulator/test_update.c` |
| `ui/apps/settings/page_update.c` | The page |
| `firmware/main/update.c` | GitHub, the Mac, writing the flash |

In the simulator updates are pretend ones, and tests say what there is with `sim_update()`.
