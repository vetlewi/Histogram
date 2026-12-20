# Histogram [![codecov](https://codecov.io/gh/vetlewi/Histogram/branch/main/graph/badge.svg?token=Bx4FLtjgAE)](https://codecov.io/gh/vetlewi/Histogram) [![MacOS](https://github.com/vetlewi/Histogram/actions/workflows/macos.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/macos.yml) [![Ubuntu](https://github.com/vetlewi/Histogram/actions/workflows/Ubuntu.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/Ubuntu.yml) [![Install](https://github.com/vetlewi/Histogram/actions/workflows/install.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/install.yml)
This package contains a simple library to provide a simple histogram data type.

### Usage:
If you use CPM the library are easily imported by
````cmake
CPMAddPackage("gh:vetlewi/Histogram@1.1.1")
````

### Writing ROOT files
`RootWriter` writes all histograms to a `.root` file without needing ROOT,
using [NoROOTio](https://github.com/vetlewi/NoROOTio). Histograms are stored as
`TH1D`, `TH2D` and `TH3D` (uncompressed), in directories given by each histogram's path.

When developing against a local NoROOTio checkout, configure with
`-DCPM_NoROOTio_SOURCE=/path/to/NoROOTio`.

### TODO:
There is the need to easily make construct an array of histograms.
A simpler way of doing this should be considered.