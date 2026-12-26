# Waterline display and font notices

Keep the following notices with the firmware. They apply to both the main
application and the board diagnostic where the components are included.

| Component | Use and applicable notices |
| --- | --- |
| [LovyanGFX 1.3.1](https://github.com/lovyan03/LovyanGFX/tree/1.3.1) | Display, touch and text rendering. [LovyanGFX.txt](LovyanGFX.txt) includes the upstream BSD and MIT notices for lovyan03, Bodmer, Adafruit GFX and Adafruit ILI9341. |
| Font0 and Font2 | The default GLCD font comes from Adafruit GFX. The 16-pixel proportional font comes from [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI/blob/master/Fonts/Font16.c). The applicable Adafruit and Bodmer notices are in [LovyanGFX.txt](LovyanGFX.txt). |
| DejaVu12 and DejaVu18 | LovyanGFX bitmap conversions of DejaVu Sans. See [DejaVu.txt](DejaVu.txt) and the [upstream terms](https://dejavu-fonts.github.io/License.html). |
| Waterline Bold | Custom monochrome glyphs derived from [Liberation Sans Bold 2.1.5](https://github.com/liberationfonts/liberation-fonts/releases/tag/2.1.5). The glyphs remain under the [SIL Open Font License 1.1](Waterline-Bold-OFL.txt). |
| [QRCode](https://github.com/ricmoo/QRCode) | Richard Moore's QR encoder, modified by lovyan03 in 2020. Used for Wi-Fi setup. See [QRCode.txt](QRCode.txt). |

The training video QR pattern was generated using [node-qrcode 1.5.4](https://github.com/soldair/node-qrcode/tree/v1.5.4), [MIT](node-qrcode.txt), copyright © 2012 Ryan Day. Only the fixed pattern is included.

## Waterline Bold

Digitized data copyright (c) 2010 Google Corporation. Copyright (c) 2012 Red Hat, Inc.
The original reserved font names and full license are in [Waterline-Bold-OFL.txt](Waterline-Bold-OFL.txt).
The two text sizes contain printable ASCII. The numeric subset contains digits,
space, percent, hyphen and lowercase x. Waterline Bold is a renamed, resized
bitmap adaptation. You may extract, modify and redistribute the font under
the OFL. The project's MIT license covers the generator, and the OFL covers
the generated font. See the [OFL FAQ, section 1.21 on firmware](https://openfontlicense.org/ofl-faq/).

The checked-in header is sufficient to build the firmware. To reproduce it,
download the [upstream TTF archive](https://github.com/liberationfonts/liberation-fonts/files/7261482/liberation-fonts-ttf-2.1.5.tar.gz).
The Python generator checks SHA-256 for the archive and the extracted font.
The reference conversion used Python 3.12 and the Windows x64 wheel of
freetype-py 2.5.1 with FreeType 2.13.2. These tools run only at generation time.

From the repository root in an isolated Python environment, run

~~~sh
python -m pip install freetype-py==2.5.1
python firmware/tools/make_display_fonts.py /path/to/liberation-fonts-ttf-2.1.5.tar.gz --check
~~~

Omit `--check` to regenerate `firmware/include/waterline_bold.h`.
