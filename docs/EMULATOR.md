# Emulator workflow

Use the project helper to avoid stale emulator app records and to make install, launch, control, and capture repeatable.

Start from a deterministic, platform-local clean state:

```sh
npm run emulator -- start
```

This builds the app, stops QEMU, clears only Gabbro's SDK 4.17 persistence, installs Caltrain, explicitly launches it, and writes `screenshots/emulator-gabbro.png`. The platform reset prevents an old BlobDB record or binary from surviving under Caltrain's UUID.

Control and capture the running app:

```sh
npm run emulator -- button down
npm run emulator -- button select
npm run emulator -- shot screenshots/detail.png
npm run emulator -- button back
```

Use `--platform emery` before the subcommand when working on Time 2:

```sh
npm run emulator -- --platform emery start screenshots/emulator-emery.png
```

The helper uses Pebble's standard `screenshot` and `emu-button` commands once the emulator is in a known-good state.
