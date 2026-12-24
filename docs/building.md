# Build from source

[Back to the README](../README.md)

You need Git, Bash and Docker. The script downloads the ESP-IDF v5.5.4 image
(several gigabytes) and builds everything in it:

```sh
scripts/build.sh
```

The results are `dist/firmware.bin` for address `0x0` and `dist/app.bin` for
address `0x20000`. Set `BUILD_HOST` to an SSH host name to build on another
computer. The script then copies the source to `~/workspace/ws185b-firmware` there
(`BUILD_DIR` changes the folder) and deletes everything else in it. With ESP-IDF v5.5.4
installed, `idf.py set-target esp32s3` and `idf.py build` work too.

The version that Settings shows is in `version.txt`.

## Tests without a board

`scripts/test_host.sh` runs the tests that need no board. It needs a C compiler
and, in `CJSON_DIR`, the folder with `cJSON.c`, for example
`$IDF_PATH/components/json/cJSON`.

## Translations and fonts

English and Polish are in `components/app_support/ui_text.def`, the other
languages in `ui_text_de.def`, `ui_text_es.def`, `ui_text_fr.def` and
`ui_text_pt.def` next to it. To correct a translation, edit the text in its file
and run `scripts/test_host.sh`. It reports missing texts, letters that the fonts
lack, and texts too long for the program's buffers. It does not measure the width
on the screen, so check that there.

The built-in LVGL fonts have no accented letters, so
`components/app_support/fonts/` holds small fonts that add them and fall back to
the built-in fonts for everything else. They are
generated from Montserrat with `scripts/gen_fonts.sh`, which is run by hand and
is not part of the build. Montserrat is licensed under the SIL Open Font License
1.1; see `components/app_support/fonts/OFL-Montserrat.txt`.
