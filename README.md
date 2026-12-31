# Music Player

A thoughtfully designed music player for the Cutefish desktop.

<img src="screenshots/music-player.png" alt="Music Player" width="945">


## Dependencies

Music Player requires cutefish-toolkit, libmpv, ICU and FFmpeg.

```sh
sudo apt install cmake pkg-config libmpv-dev libicu-dev \
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev
```

## Build and install

```sh
mkdir build
cd build
cmake -DCMAKE_INSTALL_PREFIX=/usr ..
make
sudo make install
```

## Debian package

`packaging/` holds a Debian source package (`debian/`) and two scripts:
`install-build-deps.sh` adds the Cutefish APT repository and installs
the build dependencies on a Debian 13 machine, and `build-deb.sh`
builds the `.deb` from the committed `HEAD` with `dpkg-buildpackage`:

```sh
packaging/install-build-deps.sh   # as root, once
packaging/build-deb.sh out        # writes out/*.deb
```

`.github/workflows/package.yml` runs the same steps for `amd64` and
`arm64` when `release.yml` calls it on a `v*` tag.

## Special Thanks

Some parts of the code are derived from core Cutefish apps, namely [video-player](https://github.com/cutefishos/video-player) and [filemanager](https://github.com/cutefishos/filemanager).

I would also like to thank [gnugomez](https://github.com/gnugomez), who's github build scripts inspired the ones used in this repo.

## License

BSD-3-Clause; see [LICENSE](LICENSE).