# nReader

Creates a detailed report of your Wii and sends it to local drives as well as our online database at https://nreader.eu.

Online reports are public and include non-sensitive yet personal data. To keep yours private, disconnect your Wii from the Internet first.

Not compatible with the Wii U's vWii (yet) or Dolphin Emulator.

## Usage

Get the latest version from the [releases page](https://github.com/hediibl/nReader/releases). To launch the app, either:

- **Run an exploit** (recommended, because nondestructive) with `boot.elf` copied to the root of your SD card or USB drive;
- **Use the Homebrew Channel** (more convenient) with `nReader_wii.zip` extracted to the root of your preferred drive.


## Build

Requires [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `wii-dev` package group, and Python 3.

```bash
make
```

This creates `boot.dol`, `boot.elf` and `schema.json`, which describes the format of the reports.

## License

[MIT](LICENSE)
