# exDesktop

exDesktop is a Telegram client for Windows, Linux and macOS based on Telegram Desktop. It adds the exteraGram plugin engine (Python plugins written for exteraGram run on desktop), a Material Design 3 interface, features from AyuGram Desktop and its own settings section.

## Repository layout

- `Telegram/SourceFiles/exd/`: exDesktop code: settings section, plugin engine bridge, plugin windows, MD3 interface, updates, AI chat.
- `Telegram/SourceFiles/exd/python/`: the plugin SDK. It emulates the exteraGram, Android and Java APIs that plugins use and connects plugin hooks to desktop client events.
- `Telegram/SourceFiles/ayu/`: features from AyuGram Desktop.
- `Telegram/lib_ui/`: interface library, fork at https://github.com/metawka/lib_ui.
- The rest of the tree is Telegram Desktop.

## Building

Build instructions: [Windows](docs/building-win.md), [Linux](docs/building-linux.md), [macOS](docs/building-mac.md).

## Plugins

Plugin development is documented at https://exdesktop.xyz/docs/.

## License

The project is distributed under the [GNU General Public License v3.0](LICENSE) with [additional terms](ADDITIONAL-TERMS.md). Forks and clients that reuse exDesktop code: see [FORKS.md](FORKS.md).
