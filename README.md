# Topbar Installer

![Topbar Installer](screenshot.png)

A one-window app that restores the backed-up Omarchy topbar plugins and puts
them back on the bar in their usual order. The plugin archive is embedded in
the binary, so the app alone is enough after reinstalling Omarchy.

- Restores `naongagondwe.android-mount`, `naongagondwe.file-transfers`,
  `naongagondwe.audio`, `naongagondwe.agents`, `tahayvr.theme-marketplace`, and
  (left off the bar) `wian47.removable-drives`.
- Backs up any existing copy of a plugin to
  `~/.local/state/omarchy/plugin-backups/` first.
- Places the active plugins on the right bar section in order, either through
  the running shell or by writing `~/.config/omarchy/shell.json` when it is
  offline, and restarts the shell when live.
- Reports missing packages (`glib2`, `wl-clipboard`, `gvfs-mtp`) and can
  install them with `pkexec pacman`.

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Install the topbar plugins |
| ? | Show or hide the shortcuts |
| Q | Quit |

## Build

```bash
bin/build
bin/test
cmake --install build --prefix ~/.local
```

After the package ships, remove the local copy with
`xargs rm < build/install_manifest.txt`.
