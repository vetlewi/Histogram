# Histogram [![codecov](https://codecov.io/gh/vetlewi/Histogram/branch/main/graph/badge.svg?token=Bx4FLtjgAE)](https://codecov.io/gh/vetlewi/Histogram) [![MacOS](https://github.com/vetlewi/Histogram/actions/workflows/macos.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/macos.yml) [![Ubuntu](https://github.com/vetlewi/Histogram/actions/workflows/Ubuntu.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/Ubuntu.yml) [![Install](https://github.com/vetlewi/Histogram/actions/workflows/install.yml/badge.svg)](https://github.com/vetlewi/Histogram/actions/workflows/install.yml)
This package contains a simple library to provide a simple histogram data type.

### Usage:
If you use CPM the library are easily imported by
````cmake
CPMAddPackage("gh:vetlewi/Histogram@4.0.0")
````

### Writing ROOT files
`RootWriter` writes all histograms to a `.root` file without needing ROOT,
using [NoROOTo](https://github.com/vetlewi/NoROOTo). Histograms are stored as
`TH1D`, `TH2D` and `TH3D`, in directories given by each histogram's path.

````cpp
RootWriter::Write(histograms, "spectra.root");                        // zlib level 1, as ROOT's TFile
RootWriter::Write(histograms, "spectra.root", "title", "RECREATE", 505); // zstd: much smaller files
````

To put histograms in a file that holds other objects too (trees, metadata),
write them into a directory of an open NoROOTo file; closing it is up to you:

````cpp
norooto::File file("output.root");
// ... write trees or other objects ...
RootWriter::Write(histograms, file.Root());
file.Close();
````

The compression is given as in ROOT (100 × algorithm + level): 0 is none,
101 zlib (default), 505 zstd (needs zstd when building; ROOT reads it since 6.20).
Building needs zlib; zstd is used if found.

When developing against a local NoROOTo checkout, configure with
`-DCPM_NoROOTo_SOURCE=/path/to/NoROOTo`.

### TODO:
There is the need to easily make construct an array of histograms.
A simpler way of doing this should be considered.
