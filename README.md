# Grouping-Client (ncmpcpp fork)

## Featureful ncurses-based MPD client with native Grouping tag management

**Grouping-Client** (`0.10.2-Anakor`) is an extended fork of [ncmpcpp](https://github.com) by Andrzej Rybczak. It introduces a dedicated workflow to organize, tag, and play your music collection using the `Grouping` metadata tag.

### Key Additions in this Fork
* **Grouping Editor (Key `9`):** A 4-column view (*Groupings → Album Artists → Albums → Tracks*) to browse and manage groupings.
* **Batch Tagging:** Select multiple artists, albums, or tracks (`Space`) and assign or remove `Grouping` tags (`Enter`) directly in your audio files, automatically triggering an MPD database update.
* **Quick Group Playback:** Press `Enter` on any existing grouping in the first column to append all matching tracks to your current playlist.
* **Session Persistence:** Active playlist groupings are automatically saved on exit and restored when restarting the client.
* **Smart Album Artist Fallback:** Automatically falls back to the `Artist` tag when `AlbumArtist` is empty in both the Grouping Editor and Media Library.

### Standard Features (inherited from ncmpcpp)
* Tag editor & tiny tag editor
* Playlist editor & search engine
* Media library (2- and 3-column views)
* Music visualizer
* Last.fm artist info & lyrics fetcher
* Classic and alternative user interfaces

### Dependencies
* C++20 compatible compiler (e.g. GCC >= 10 or Clang >= 11)
* [boost](https://boost.org) (>= 1.60)
* [libmpdclient](https://musicpd.org) (>= 2.8)
* [ncursesw](https://invisible-island.net)
* [readline](https://case.edu)
* [curl](https://curl.se)
* [taglib](https://taglib.org) *(required for the Grouping Editor and Tag Editor to write metadata)*

#### Optional libraries
* [fftw3](http://fftw.org), for frequency spectrum music visualization mode

### Screenshots

![Grouping Editor](screenshots/grouping-editor.png)
*4-column Grouping Editor (Groupings → Album Artists → Albums → Tracks) with live progress indicator*

### Installation
1. Extract the release tarball (or clone the repository and run `autoreconf -fiv`).
2. Run `./configure` with TagLib and all optional screens enabled:
   ```bash
   ./configure --with-taglib --enable-outputs --enable-visualizer --enable-clock
   ```
   *(Note: `--enable-outputs` and `--enable-visualizer` are required if you want screens `7` and `8` to be available.)*
3. Compile and install:
   ```bash
   make -j\$(nproc)
   sudo make install

### Configuration Note
To allow the Grouping Editor to write `Grouping` tags directly into your audio files, make sure `mpd_music_dir` is properly set in your `~/.config/ncmpcpp/config` (or `~/.ncmpcpp/config`) and that your user has write permissions to the music directory.

Detailed generic installation instructions can be found in the `INSTALL` file.

- Original README --------------
# NCurses Music Player Client (Plus Plus)

## ncmpcpp – featureful ncurses based MPD client inspired by ncmpc

### Project status

The project is officially in maintenance mode. I (Andrzej Rybczak) still use it
daily, but it's feature complete for me and there is very limited time I have
for tending to the issue tracker and open pull requests.

No new, substantial features should be expected (at least from me). However, if
there are any serious bugs or the project outright stops compiling because of
new, incompatible versions of dependencies, it will be fixed.

### Main features:
* tag editor
* playlist editor
* easy to use search engine
* media library
* music visualizer
* ability to fetch artist info from last.fm
* new display mode
* alternative user interface
* ability to browse and add files from outside of MPD music directory
…and a lot more minor functions.

### Dependencies:
* [boost](https://www.boost.org/)
* [ncurses](https://invisible-island.net/ncurses/announce.html)
* [readline](https://tiswww.case.edu/php/chet/readline/rltop.html)
* [curl](https://curl.se), for fetching lyrics and last.fm data
#### Optional libraries
* [fftw](http://www.fftw.org), for frequency spectrum music visualization mode
* [taglib](https://taglib.org/), for tag editing

### Known issues:
* No full support for handling encodings other than UTF-8.

### Installation:
The simplest way to compile this package is:

  1. `cd` to the directory containing the package's source code.

  For the next two commands, `csh` users will need to prefix them with
  `sh `.

  2. Run `autoreconf -fiv` to generate the `configure` script.

  3. Run `./configure` to configure the package for your system.  This
     will take a while.  While running, it prints some messages
     telling which features it is checking for.

  4. Run `make` to compile the package.

  5. Type `make install` to install the programs and any data files
     and documentation.

  6. You can remove the program binaries and object files from the
     source code directory by typing `make clean`.

Detailed intallation instructions can be found in the `INSTALL` file. 

### Optional features:
Optional features can be enable by specifying them during configure. For
example, to enable visualizer run `./configure --enable-visualizer`. 

Additional details can be found in the INSTALL file. 
