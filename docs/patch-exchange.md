# Move an edited ChipCore patch between MPC and desktop

`tools/patch_exchange.py` transfers the actual knob, switch and step values,
including edits made after choosing a factory patch. It runs offline with Python
3.9+ from the ChipCore source folder. The converter needs `core/patch.h` from
the matching build, but neither a DAW nor a connected MPC.

1. Save your edited ChipCore preset in the **source** host.
2. Save a separate ChipCore preset in the **destination** host. Give it the
   name you want to see there. Its settings do not matter: this is the template.
   For an MPC destination, save it on that specific MPC with the plugin on
   the drive you intend to use. For desktop, use the host's VST3 preset export
   (`.vstpreset`), not a DAW-specific project, rack, track preset or bank.
3. Copy the two files to your computer. Run the command for the direction you
   need, choosing a new output filename:

```shell
# MPC -> desktop
python tools/patch_exchange.py "MPC Edit.xpl" --template "Desktop Template.vstpreset" --out "My Patch.vstpreset"

# Desktop -> MPC
python tools/patch_exchange.py "Desktop Edit.vstpreset" --template "MPC Template.xpl" --out "My Patch.xpl"
```

4. On desktop, use the host's **Load VST3 Preset** command. On MPC, copy the new
   `.xpl` alongside the template in the user `Plugin Presets` subfolder for
   `GreasyCratez - VST - ChipCore` and load it from ChipCore's preset selector.
   The plugin install folder is not the user preset folder.

All musical controls transfer. The template retains its own names, device
path, desktop factory-program index and other metadata. Hearing the source
sound with the template's factory label is expected; don't re-select that
factory program after import, since that recalls its factory values. The
converter does not copy transport, notes, pitch wheel, pedal, DAW automation,
project data or noncanonical normalized knob positions for stepped controls.
It never overwrites an input, template or existing output file.

## What is checked
- MPC: the SDK's documented UTF-8 `pluginstate` XML, version 1, exact
  manufacturer/name/format and decimal VST2 UID `1199071846` (`Gxbf`), with
  a device path to a ChipCore ARM binary. Only `state64` content is replaced;
  everything else in the template is retained byte-for-byte. The SDK's
  `framework/mpc_plugin.h` (`internalSaveState` / `internalLoadState`) defines
  the little-endian `MPCP` records. Version 1 stores plain float32; version 2
  also stores normalized float32. Values are matched by stable ID, not by XML
  order. Nonempty extra state, unknown IDs, inconsistent plain/normalized
  values and incomplete patches are rejected rather than approximated.
- Desktop: VST3 preset container v1, a bounded, nonoverlapping chunk list,
  the exact **component** class in `desktop/abi.hpp`, and `Comp` containing the
  `CCP1` state from `desktop/patch_state.hpp`. ChipCore uses the Travesty ABI
  headers pinned in `desktop/dependency.py`; it does **not** use a generic DPF
  parameter-state encoding. Only the plain float32 array in `Comp` changes.
  An `Info` chunk and an empty `Cont` chunk are supported; unknown chunks or
  nonempty controller state are rejected.
- Both: maximum input size 1 MiB, exact lengths/counts, complete current
  schema, finite in-range values and legal discrete steps. There is no
  automatic migration between different parameter sets. A desktop float32
  may not exist on the MPC's normalized float32 grid. The default is to stop
  with the affected ID and both values. If that difference is acceptable,
  rerun with `--allow-rounding`; it reports **every** rounded control. This
  option does not bypass identity, bounds or state validation.

## Reproduce the checks

```shell
python -m unittest discover -s tests -p test_patch_exchange.py -v
```

Malformed-file and template-preservation tests need only Python. To exercise
live plugin state as well, build the native MPC wrapper and desktop VST3,
install `pedalboard==0.9.26` in your test Python environment, and run the
same command. Nonstandard paths can be supplied through `CHIPCORE_MPC_NATIVE`
(native **MPC wrapper** library, not an ARM `.so`) and `CHIPCORE_VST3`
(desktop bundle). Check that neither binary test was skipped.

The binary tests edit controls through the native MPC ABI and use actual
`effGetChunk` / `effSetChunk` data. They use Pedalboard as an independent
desktop host to save and restore complete `.vstpreset` bytes. Both directions
were exercised on Windows x64, including a render after loading the converted
desktop preset, a fresh desktop parameter edit, and restoration of all 24
plain control values in the native MPC wrapper. The XPL outer
XML in tests follows `docs/presets.md` in the MPC SDK; it is **not** a
hardware capture. Real MPC browser/drive-path discovery, other DAWs' preset
menus and macOS-specific host behavior require tests on those systems.
