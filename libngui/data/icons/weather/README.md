# Weather icons as SVG

The icons of Weather, the weather application of HaikuArchives
(<https://github.com/HaikuArchives/Weather>, directory `Artwork/`, commit
`449fcf8` "Release 1.2"), converted from Icon-O-Matic's native files to SVG.
The files there are named `*.hvif`, but they are Icon-O-Matic documents
(`IMSG`), not HVIF.

## Contents

- `svg/` – 38 SVGs on a 64-unit canvas, named as in Weather without `.hvif`:
  - 35 symbols: the weather conditions (`weather_clear`, `weather_raining`,
    `storm`, …), the application icon (`Weather_program_3D_icon`) and the
    alert symbol (`weather_alert`);
  - `Day`, `Evening`, `Night`: no symbols, but the gradient backgrounds of
    Weather's window for the time of day.
  - `Weather_program_3D_icon` and `weather_partly_cloudy` are the same picture
    (byte-identical sources); both are kept, as in Weather.
- `SHA256SUMS` – the checksum of each SVG (`sha256sum -c SHA256SUMS` in this
  directory).

NewGUI does not embed or use these icons itself; they are artwork for
applications, drawn like Haiku's with `BIconUtils::GetVectorIcon()`.

## Conversion

With Haiku's icon converter in this repository,
`data/icons/haiku/tools/iom2svg.py`, and its hash-pinned dependencies
(`data/icons/haiku/tools/requirements.txt`: numpy 2.5.5, Pillow 13.0.0,
shapely 2.2.0, Python 3.12). The converter takes the files without their
`.hvif` extension:

```sh
mkdir in && for f in Weather/Artwork/*.hvif; do cp "$f" "in/$(basename "$f" .hvif)"; done
python3 data/icons/haiku/tools/iom2svg.py in data/icons/weather/svg
```

The semantics are those of `data/icons/haiku/README.md` (section
Conversion): levels of detail as CSS media queries, linear-light blending in
NewGUI's renderer. Every icon was drawn by NewGUI's renderer at 16, 32 and 64
pixels and shows something at each size.

## Authors

From the history of Weather's `Artwork/`: Humdinger (most icons, 2017),
John, Janus, Przemysław Buczkowski, Naseef (smoky, tornado, windy), Bach
Nguyen and Davide Alfano.

The weather data Weather shows (Open-Meteo, CC BY-NC 4.0) is not part of this
artwork.

## License

MIT, as Weather itself (`LICENSE` there):

```
The MIT License (MIT)

Copyright (c) 2014-2018 HaikuArchives Team

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```
