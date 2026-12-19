# Private graph fonts

The diagram application ships the unmodified Regular and SemiBold TrueType
files from the complete `fonts/complete/ttf` directories in these IBM releases.
Keep the [IBM copyright and SIL Open Font License 1.1](plex/LICENSE.txt)
beside the files. The four archives carry the same licence.

| Family | IBM release archive |
|---|---|
| IBM Plex Sans | [1.3.6](https://github.com/IBM/plex/releases/download/%40ibm/plex-sans%401.3.6/ibm-plex-sans.zip) |
| IBM Plex Sans Condensed | [2.3.1](https://github.com/IBM/plex/releases/download/%40ibm/plex-sans-condensed%402.3.1/ibm-plex-sans-condensed.zip) |
| IBM Plex Serif | [2.0.0](https://github.com/IBM/plex/releases/download/%40ibm/plex-serif%402.0.0/ibm-plex-serif.zip) |
| IBM Plex Mono | [2.5.0](https://github.com/IBM/plex/releases/download/%40ibm/plex-mono%402.5.0/ibm-plex-mono.zip) |

Both launchers set the same private Fontconfig map for shaping, measurement
and native export. The application works offline and leaves the operating
system's font installation alone. Run `crexx-diagram fonts` to check a host
family before selecting it. Apple and Microsoft fonts stay on the host.

For an installed RXPA library client using Pango with Fontconfig, configure
the process before its first text measurement. Set `prefix` to the install root.

```sh
export FONTCONFIG_FILE="$prefix/share/crexx/diagram/fonts.conf"
export PANGOCAIRO_BACKEND=fontconfig
```

Use the same environment when converting the SVG with librsvg. A separate
SVG or Canvas viewer needs its own copy of the selected fonts. The SVG
contains positioned text and family names.
