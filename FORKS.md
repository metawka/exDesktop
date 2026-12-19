# Forks of exDesktop

exDesktop is free software under the [GNU General Public License v3.0](LICENSE) with the [additional terms](ADDITIONAL-TERMS.md) for the exDesktop Original Material. You can fork it, change it and publish your own client. This page lists what a fork must keep.

## Required

1. **The exDesktop settings section stays as it is.** Its title "exDesktop" and the project links inside it are author attributions and cannot be renamed or removed.
2. **Your own settings go into your own section.** Name it after your client and place it after the exDesktop section. Your links can also go into your About or Other sections.
3. **The plugin catalog keeps its name.** You may use the exDesktop plugin catalog if it is shown as "exDesktop Catalog".
4. **Your README and website say the client is based on exDesktop** and link to https://github.com/metawka/exDesktop.
5. **Your client uses its own update channel.** Do not point updates, crash reports or the bot to exDesktop services.
6. **Your client has its own name and logo.** The name exDesktop and its logo are not licensed for other clients.

## Allowed

- Renaming the client, its icon and the strings that come from Telegram Desktop.
- Adding, changing and removing your own features.
- Using the plugin SDK and the exDesktop Catalog with the attribution above.
- Publishing the fork as a GitHub fork or as a separate repository.

## Your own client with exDesktop features

Writing your own client and moving some exDesktop features, methods or files into it is allowed. In that case the exDesktop settings section and the catalog name are not required. Add exDesktop to the credits or acknowledgements of your repository with a link to https://github.com/metawka/exDesktop, the same way exDesktop credits Telegram Desktop, AyuGram Desktop and exteraGram. Copied code stays under GPL-3.0.

## Settings layout

```
Settings
├── My Account, Notifications, Privacy, ...   (Telegram Desktop)
├── exDesktop                                  (kept as is)
└── <Your client>                              (your features and links)
```

The same layout is used by AyuGram on Android: the exteraGram section stays, and AyuGram adds its own section after it.
