RHESSys - The Regional Hydro-Ecologic Simulation System
=======================================================

RHESSys is a spatially distributed ecohydrological model that simulates hydrology, dynamic plant growth, carbon, and nutrient cycling and transport.
The project homepage is at https://rhessys.github.io/index.html.
Documentation, including model setup and the changes between versions, is on the
[wiki](https://github.com/RHESSys/RHESSys/wiki) (see [What's New](https://github.com/RHESSys/RHESSys/wiki/What's-New)).
Model inputs can be prepared and runs managed from R with [RHESSysIOinR](https://github.com/RHESSys/RHESSysIOinR)
and [RHESSysPreprocessing](https://github.com/RHESSys/RHESSysPreprocessing).

Branches
--------

- `trunk`: the default branch, updated with periodic releases. (`master` is kept for archival purposes only.)
- `develop`: day-to-day development. Open pull requests against `develop`.

New code may not be backward compatible with older input files; check [What's New](https://github.com/RHESSys/RHESSys/wiki/What's-New) when updating.

Building
--------

RHESSys builds on Linux, macOS and WSL. On Ubuntu, install the dependencies:

    sudo apt-get install bison flex libfl-dev clang lld libnetcdf-dev libglib2.0-dev libbsd-dev pkg-config

Then build in `rhessys/`:

    cd rhessys
    make            # builds rhessys7.5 in rhessys/
    make install    # copies it to /usr/local/bin

Build options are passed as `T`/`F` on the make command line:

| Option | Default | Effect |
|---|---|---|
| `netcdf` | `T` | NetCDF gridded climate input and output |
| `wmfire` | `F` | WMFire fire spread; needs `lib/libwmfire.so` (build it as in `FIRE/Dockerfile`) |
| `openmp` | `F` | OpenMP parallelism |
| `skiptests` | `F` | `skiptests=F` builds and runs the C unit tests |

For example, `make wmfire=T openmp=T`.

Docker
------

Images are built automatically and published on Docker Hub:

- `rhessys/rhessys:trunk`: from `trunk`
- `rhessys/rhessys:develop`: from `develop`
- `rhessys/rhessys:fire`: from `develop`, with WMFire (`FIRE/Dockerfile`)

Testing
-------

Continuous integration runs on GitHub Actions (`.github/workflows/tests.yml`) for pull requests and pushes to
`develop`: the C unit tests, a determinism and water-balance check on the W8 test watershed, and an
AddressSanitizer/UndefinedBehaviorSanitizer run.

Before merging a code change, run the regression comparison, which compares the model outputs with and without
your change:

    Testing/regression/regress.sh baseline w8_fast w8_fire_nc
    Testing/regression/regress.sh check w8_fast w8_fire_nc

See [docs/TESTING.md](docs/TESTING.md) for all the tests and how to read their results.

Repository layout
-----------------

| Path | Contents |
|---|---|
| `rhessys/` | Model source and makefile |
| `FIRE/` | WMFire fire spread library |
| `Testing/` | W8 test watershed inputs, example scripts, regression harness |
| `util/` | Output filter examples, NetCDF climate tools, GRASS and awk utilities |
| `docs/` | Testing guide and development log |
