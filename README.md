# Heavenfall for Android

**Heavenfall for Android is a modified version of [4u-native](https://github.com/khorne-hub/4u-native) (MH4U for Android
and PC) by khorne-hub. It is not the original, and it is not made or endorsed by khorne-hub.**

Play your own copy of Monster Hunter 4 Ultimate on Android with the mod Heavenfall, natively and with touch controls made
for phones. It is not an emulator: the game's code is recompiled into native code for your phone, and runs on a runtime
of its own that does the console's work, with its graphics drawn through Vulkan.

[Lee esta guía en español](README.es.md)

**This project includes no game code, game files, ROMs or keys. You need your own copy of the game.** The app and its
releases hold no game data. The game's code is built on your phone, from your own dumps of the game, and stays there:
never share it.

## The app

Heavenfall is one app that sets the mod up, keeps it up to date and starts the game. Nothing of the game is in the app or
in its releases: everything is made on your phone from your own copy of the game.

**What the first run asks for.** A guide walks you through it, and you can leave it and come back:

1. Let the app read files, and choose the folder on your phone where your game files are (or will be).
2. Your own decrypted copy of Monster Hunter 4 Ultimate, European or American (a `.3ds`, `.cci` or `.cxi` file).
3. Your own decrypted copy of that same game's 1.1 update (a `.cia` file). It is the game's only update.
4. Optional: your own decrypted copy of Monster Hunter XX, to add its gear looks and rare materials. You can skip it.
5. On Android you can also copy your decrypted Monster Hunter 4G 1.2 (Rev 1) into the same folder, with or without
   Monster Hunter XX. Open **More → Monster Hunter 4G** to check it. Update Heavenfall to add its exclusive weapons,
   armor, Palico gear and event quests. If you remove MH4G and update, the gear stays in your save until you add it again.
   On Windows, choose it in the Heavenfall Beta Installer or on the **Heavenfall** page of the settings.

**Which game works.** The European and the American Monster Hunter 4 Ultimate both do, on Android and on Windows. Each one
needs its own 1.1 update, of the same region: a European game with an American update, or the reverse, does not work. Some
programs show the European update as version 1.1.0 and the American one as 1.3.0; both are the 1.1 update. You still need MH4U
to play, even with Monster Hunter 4G in the folder.

**If your European game never started in version 1.2.0 on Android** (it built the game's code and closed on Play, every
time): the fault was the app's, and your files and your save are fine. Update the app, open it and tap the button on the
first screen: it builds the game's code again, once, and then Play starts the game. Keep the phone plugged in, as it can
take as long as the first time. Don't uninstall the app: that deletes the save kept in it. If your hunters are not there,
More, Your save, Import save lists the save the other region's place kept.

Copy the files into the folder with a USB cable or a file manager, then tap Check again. Encrypted copies cannot be used:
dump your own game decrypted from your 3DS (for example with GodMode9). The app checks each file and says what is wrong.

**The button on the first screen** says what the app will do, and it does it all under one bar:

- **Install:** downloads the mod's files, makes the mod from your dumps and builds the game's code.
- **Update to a version:** the same for a newer app, a newer mod or both. The app asks to be allowed to install itself the
  first time, and shows how to do it. When the app itself is new, everything else is done first; then the app closes by
  itself to install its new version (never with the game open), whatever is left goes on in the notifications, and a
  last notification says how it ended (tap it to open the app).
- **Build:** builds only the game's code again (it is missing, or it was made for another mod). More has Build again and
  Reinstall too.
- **Reinstall:** the mod's files on the phone were changed or are gone: the mod is made again before anything is built
  or played.
- **Resume:** goes on where a job stopped. What was done is not done again. Play stays beside it while the installed
  game can start, and Discard drops what the job left (the installed game stays).
- **Apply your Heavenfall options:** Single Screen Mode or the HUD size changed in Options: the app sets up that version
  of the mod and builds the part of the game's code it changes.
- **Play:** starts the game.

Before an update starts, the first screen says what it costs: its download, whether it builds the game's code again and
about how long, and whether the app is replaced. **Skip this update** keeps what you have; a newer release is offered
again, and More, Check for updates, offers the skipped one.

**How long it takes.** Downloading the mod takes minutes. Building the game's code is the long part: it can take many
minutes and, on a modest phone, hours. Keep the phone plugged in. You can use other apps meanwhile, but don't close
Heavenfall from the recent apps: some phones stop it then (on those, the app suggests locking it there). The job goes
on with a notification (Android 13 and later ask first whether to show it; the job runs the same without it), and the
first screen shows the time left. Before the first build the app asks once to run without battery limits; you can say
no. If the phone stops the build, it goes on by itself the next time you open the app; if you cancel, Resume goes on
from where it stopped. Uninstalling to try again throws away what was built: use More, Build again, instead. A later build for a new mod version reuses the parts that did not change, so it takes minutes. Building needs
free space and memory: the app says so before it starts if the phone has too little.

**Options.** Options, on the first screen (or the gear in the game), opens the settings without starting the game, on
the section you left them on; Search options finds a setting by its name, and Changed by you lists what you changed,
each with a way back. The **Heavenfall** section, the first one, has Single Screen Mode, the HUD size (100 to 50 %),
Layered Gear, the Jukebox and the Cheats (the last three change at the game's next start), and a page for each group
of the game's Mod Settings. Back to the game, Restart, Back to Home and Exit game are at the foot of every page. The app's own settings that Heavenfall also has
are left out (Heavenfall's own decide), and the app's cheat codes page is hidden while Heavenfall is installed. In the
game, System, Back to Home closes the game and opens the first screen.

**Your save.** More, Your save, has Import save: it finds your save from Azahar, Citra, a Checkpoint or JKSM backup
or a folder (the European game's too), and keeps the save you had first; Undo the import brings that one back. Export
save, Save folder (one a sync app shares) and DLC and event quests are there too.

**Controllers.** Any controller Android sees works, Bluetooth too: Options, Controls, Controller, has Connect a
controller (Android's Bluetooth page) and lists the ones connected; Map a controller sets its buttons. While one is
connected, the touch controls hide (the gear stays). The first screen, More and the guide work with it too.

**Android 9 and 10.** On these versions the app keeps everything of its own, your save included, where no other app can
read it. To copy your save out or back, use More, Your save: Export save or Save folder.

The game's code stays on your phone: never share it.

### Name, id and releases

- **Name and id:** "Heavenfall", application id `io.github.popzol.heavenfall`. It installs beside 4u-native as an app of
  its own: they don't share a save, a setting or an update.
- **Test builds:** the debug build is "Heavenfall test", application id `io.github.popzol.heavenfall.test`, so a test
  build never replaces your install.
- **Releases:** `Heavenfall-android.apk` and its checksum `Heavenfall-android.apk.sha256`, in this repository's
  [Releases](https://github.com/popzol/Heavenfall-Ports-recomp/releases). Every release is signed with the same key.
  To check the file on a PC: `sha256sum -c Heavenfall-android.apk.sha256`.
- **Version:** `heavenfall/VERSION` is the app's version (`versionName`; `versionCode` grows with it). The file `VERSION`
  is 4u-native's, names the engine, and stays as it is.
- **Everything else in the app, how to set up the game and its settings,** is as in 4u-native's own guide, which says it
  for the original: [README](https://github.com/khorne-hub/4u-native/blob/main/README.md).

## What is changed from 4u-native

- The name, the application id, the icon and the releases (above), and the key the releases are signed with.
- The app opens on its own first screen and first-run guide (above), which install the mod Heavenfall from its
  releases, keep it and the app up to date, and start the game.
- The engine carries Heavenfall's needs: the mod's own code recompiled with the game's, and its interface hooks.
- Building on the phone tries a stopped build once more and writes where it stopped in its log.
- The app's credits say it is a modified version, and where the original is.
- 4u-native's check of its own releases, and its warning about the APK's signing certificate, are taken out.
- The log's share authority follows the application id.

The changes are in this repository's history, and the original's own history is in it too.

## Building the app

On Windows (Git Bash), Linux or macOS, with the Android SDK (platform 35) and NDK 27.0.12077973, CMake 3.25 or newer,
Ninja, Python 3.10 or newer and a JDK 17:

```
sh scripts/build_sdl3.sh    # SDL 3.4.18 from its release, once
sh scripts/build_apk.sh     # libmain.so, the hook libraries, the on-phone builder's launchers and tools, then Gradle
```

Gradle builds the app's own native library (`libheavenfall.so`) with the SDK's CMake 3.22.1: install it with the SDK
manager (`sdkmanager "cmake;3.22.1"`), or name another CMake with `cmake.dir` in `android/local.properties`.

`scripts/android_env.sh` says where each tool is looked for. Without `android/keystore.properties` and
`android/mh4u.keystore` you get the debug APK, `android/app/build/outputs/apk/debug/app-debug.apk`. The unit tests:
`cd android && sh ./gradlew testDebugUnitTest`.

A release is made by GitHub Actions (`.github/workflows/build.yml`) in two jobs:

- **build** (every push, pull request and tag) builds the debug APK and runs the tests; on a tag `v<version>` (the
  version in `heavenfall/VERSION`) it also builds the release APK, unsigned. It never sees the signing key.
- **release** (tags only) runs in the GitHub environment `release`, and only for a tag whose commit is on `main`. It
  signs that APK with the environment's secrets `KEYSTORE_BASE64`, `KEYSTORE_PASSWORD`, `KEY_ALIAS` and
  `KEY_PASSWORD`, checks it (16 KB alignment, the signature, never the debug key) and creates the release with
  `Heavenfall-android.apk`, `Heavenfall-android.apk.sha256` and `Heavenfall-android-release.json` (the release's files
  in the shape of GitHub's own answer, which the app reads when GitHub's API is out of reach). Without the four secrets
  it fails: it never signs with the debug key.

Once, before the first release, the repository's owner sets the environment up: Settings, Environments, New
environment `release`; under Deployment branches and tags, the tags `v*` only; then the four secrets as the environment's
secrets (and deleted from the repository's secrets). No reviewer is set: a tag's release is signed and published by itself
once both builds pass.

The actions are pinned to their commits, the CI's CMake and Ninja to their wheels' hashes
(`.github/ci-requirements.txt`), and the Gradle wrapper to its distribution's checksum (`distributionSha256Sum`); the
wrapper's jar is checked against Gradle's own.

`app_native/` is the app (SDL3 and Dear ImGui), `android/` its Android side, `heavenfall/` what is this version's own
(its version and its icon: `python heavenfall/tools/make_icons.py` makes the launcher icons), and `mh4n/` the runtime and
the recompiler (see [mh4n/README.md](mh4n/README.md)).

## Legal

This project is not affiliated with, endorsed by or sponsored by the Great C or the Great N. Monster Hunter is a trademark of
the Great C. The 3DS is a trademark of the Great N.

This repository and its releases contain no game code, game data, ROMs or keys. Use it only with a copy of the game you own.
Requests for game files, keys or ready-made `libmh4u_code_native.so` files will be closed.

Rights holders: please open an issue to get in touch.

## Credits

- The game's recompiler and the native runtime come from [MH4UltimateDC](https://github.com/CompaLarios18/MH4UltimateDC)
  by CompaLarios18 and its contributors.
- Parts of the runtime are derived from [Azahar](https://github.com/azahar-emu/azahar) and Citra.
- From the same author: [MHGU for Android and PC](https://github.com/khorne-hub/gu-native), Monster Hunter Generations
  Ultimate recompiled for Android and Windows the same way. Parts of the PC version (its stats readout, its zip reader and
  Discord Rich Presence) follow MHGU for PC's.
- The single-screen mod is [jM5557's](https://github.com/jM5557/mh4u-single-screen-mod), and is not part of this project.
- Contributed to development:
  - tabarong
  - Klark231
  - Alfonso Matador
  - popzol
  - BlitzWOLF
  - jM5557
- Single-screen mode places the menus where [Heavenfall](https://github.com/popzol/4u-heavenfall-mod-beta)'s
  single-screen mode puts them, by popzol and BlitzWOLF (GPL-3.0), without Heavenfall's changes to the game.
- The app's builder, which makes the game's code on the phone, downloads Python ([python.org](https://www.python.org), PSF
  License) and [Zig](https://ziglang.org) (MIT; with LLVM, Apache 2.0 with LLVM exceptions) the first time it runs; their
  licenses are in the app's **Licenses** too.
- The libraries this project uses, with their licenses, are listed in [THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES). Their
  licenses are also in the app: gear, **Credits & Licenses**, **Licenses**.

## License

MH4U for Android and PC is free software under the [GNU General Public License, version 3](LICENSE) or (at your option) any later
version, like the MH4UltimateDC runtime it builds on. The third-party parts keep their own licenses.

The code by khorne-hub carries [additional terms](ADDITIONAL-TERMS), which section 7 of the GPL allows. Whoever shares the
app, changed or not, must:

- keep the author's credits: the ones the app shows when it opens, its **Credits & Licenses** page, and this file's
  **Credits** and **License** sections;
- mark a changed version as changed, and not present it as the official one;
- give, with the app, its license and its complete source code, as the GPL requires.
