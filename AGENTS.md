# Agent instructions for faust-vibebrass

The Faust port of [VibeBrass](https://github.com/pemaceelectro-cmd/vibebrass), at the commit of
`reference/UPSTREAM_COMMIT`. `README.md` describes it, `docs/port.md` says how it was checked and what differs.

- `dsp/vibebrass.lib` is the DSP, a documented library; `dsp/<instrument>.lib` holds the numbers of an instrument,
  `dsp/<instrument>.dsp` plays it alone, `dsp/<instrument>_host.dsp`, `dsp/seat.dsp` and `dsp/hall.dsp` are what the plugin
  and the page run.
- `plugin/BrassHost.h` is the host of both the plugin and the page (`web/page.cpp`): there is one, in C++.
- `make help` lists the commands. `instruments/`, `dsp/<instrument>.lib` and `dsp/halls.lib` are generated from the original
  (`make instruments`), `docs/vibebrass.md` and `tests/vibebrass_tests.dsp` from the library (`make lib-doc`),
  `web/wasm/` and `web/band.json` by `make web`: all are committed. `generated/` and `build/` never are.

## Rules

1. **The C++ of VibeBrass is the reference.** A change of `dsp/` runs `make check`, `make -j3 check-robust`, `make web` and
   `make -j4 parity`. Bounds are not loosened to pass; a deliberate departure goes into *What differs* of `docs/port.md`.
2. **The rate is 96 kHz**, that of the numbers. The hosts convert.
3. **Double precision** in the plugin and on the page. The programs must also hold in single (`faustcheck precision`).
4. **`tests/*-baseline.json`** accept a deviation of faustcheck only with its reason, written by hand.
5. **Speed is measured** (`build/port_load`), on an idle machine, against the version before, before anything is written
   differently for it.
6. **The Faust libraries first.** A block that exists in them is called, not written again. One written here has its
   reason next to it: a result the libraries do not give, or a cost, measured.
7. **An outer signal enters an `ondemand` block as an argument**: inside, a definition is computed again in the time of
   the block. The tubes enter that of `bells` a sample late, `int(x)'`, for faust-rs 0.11 (docs/port.md).
8. The sound comes 3 samples late, because the bells compute four samples at once: a control that acts after the bell is delayed
   as much (`late` in `dsp/host.lib`).
9. The version is that of `scripts/version.py`; `CHANGELOG.md` has a section for it. A tag `vX.Y.Z` makes GitHub build and
   publish the release (`.github/workflows/plugins.yml`).
