# Saffron media player

Saffron is a free and open source media player for Windows. It plays most
video and audio files, discs, devices and network streams, and it can convert
and stream them too. It has a redesigned interface with a dark and a light
theme, a media library for your Videos and Music folders, and a mini player.

Saffron media player is based on VLC media player 3.0.25. Unofficial; not
affiliated with or endorsed by VideoLAN.

Options, command-line switches and hotkeys are the same as in the upstream
3.0.x release, so the upstream documentation applies to them.

| Dark | Light |
| --- | --- |
| ![Saffron in the dark theme](modules/gui/qt/pixmaps/saffron/dark/prefs/sample_complete.png) | ![Saffron in the light theme](modules/gui/qt/pixmaps/saffron/light/prefs/sample_complete.png) |

## Download

Get the installer (`saffron-1.0.1-win64.exe`) or the portable archive
(`saffron-1.0.1-win64.zip` or `.7z`) from
[GitHub Releases](https://github.com/VijaySharmaaa/Saffron-Media-Player/releases).
Each release also carries the full source code of that version and of the
third-party libraries it is built with.

Saffron runs on 64-bit Windows. It installs into its own folder and keeps its
own settings, file associations and registry keys, so it can sit next to an
installation of the upstream player without either one changing the other.

## Building from source

Saffron is cross-compiled for 64-bit Windows with mingw-w64 on Linux (or in
WSL 2 on Windows), inside the upstream Windows build image for the 3.0 branch.

1. Start the build image from the root of the source tree:

   ```sh
   docker run --rm -it -v "$PWD":/src -w /src registry.videolan.org/vlc-debian-win64-3.0:20260930101942 bash
   ```

2. Inside it, point the build at the prebuilt third-party libraries and run
   the first full build:

   ```sh
   export VLC_CONTRIB_SHA="$(extras/ci/get-contrib-sha.sh win64)"
   export VLC_PREBUILT_CONTRIBS_URL="https://artifacts.videolan.org/vlc-3.0/win64/vlc-contrib-x86_64-w64-mingw32-${VLC_CONTRIB_SHA}.tar.zst"
   extras/package/win32/build.sh -a x86_64 -p
   ```

   If the prebuilt libraries for this commit are not published, leave out
   `-p` and the libraries are built from source, which takes one to two hours.
   Add `-d` for a debug build with debug symbols.

3. After a change, rebuild and refresh the package:

   ```sh
   make -C win64 -j"$(nproc)"
   make -C win64 package-win-common
   ```

   The runnable program is `win64/saffron-1.0.1/saffron.exe`. Run it with `-vvv`
   to see detailed messages.

4. To make the installer, run `make -C win64 package-win32-exe`; it writes
   `win64/saffron-1.0.1-win64.exe`. `make -C win64 package-win32-zip` and
   `package-win32-7zip` make the portable archives `saffron-1.0.1-win64.zip` and
   `.7z`, which unpack to a `saffron-1.0.1` folder.

## Licence

Saffron is free software, released under the GNU General Public License,
version 2 or later. See [COPYING](COPYING). The libraries it is built with
keep their own licences.

## Credits

Saffron is based on VLC media player 3.0.25, Copyright © VideoLAN and VLC
Authors. [AUTHORS](AUTHORS) and [THANKS](THANKS) list the people who made it,
and its source is at <https://code.videolan.org/videolan/vlc>. The Saffron
interface and artwork are by Vijay Sharma.

## Contact

Report problems with Saffron at
<https://github.com/VijaySharmaaa/Saffron-Media-Player/issues>.

Contact: vijaysharma9375@gmail.com
