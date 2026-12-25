#include <doctest/doctest.h>
#include <histogram/Histograms.h>
#include <histogram/Histogram1D.h>
#include <histogram/Histogram2D.h>
#include <histogram/Histogram3D.h>
#include <histogram/RootWriter.h>

#include <norooto/NoROOTo.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef HISTOGRAM_TEST_HAVE_ZLIB
#include <zlib.h>
#endif

namespace {

namespace fs = std::filesystem;

struct TempFile {
    fs::path path;
    TempFile()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / ("histogram-rootwriter-" + std::to_string(rd()) + ".root");
    }
    ~TempFile()
    {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

// The file's bytes, followed by the contents of every zlib block in it.
std::vector<std::uint8_t> ReadFile(const fs::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in), {}};
#ifdef HISTOGRAM_TEST_HAVE_ZLIB
    const std::size_t size = data.size();
    for (std::size_t p = 0; p + 9 < size; ++p) {
        if (data[p] != 'Z' || data[p + 1] != 'L' || data[p + 2] != 8)
            continue;
        const std::size_t c = data[p + 3] | (data[p + 4] << 8) | (data[p + 5] << 16);
        const std::size_t u = data[p + 6] | (data[p + 7] << 8) | (data[p + 8] << 16);
        if (p + 9 + c > size)
            continue;
        std::vector<std::uint8_t> out(u);
        uLongf n = static_cast<uLongf>(u);
        if (uncompress(out.data(), &n, data.data() + p + 9, static_cast<uLong>(c)) == Z_OK && n == u) {
            data.insert(data.end(), out.begin(), out.end());
            p += 8 + c;
        }
    }
#endif
    return data;
}

// The bins of a TH*D as they appear in the file: number of cells, then big-endian doubles.
std::vector<std::uint8_t> EncodeBins(const std::vector<double> &bins)
{
    std::vector<std::uint8_t> out;
    const auto n = static_cast<std::uint32_t>(bins.size());
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(n >> shift));
    for (double v : bins) {
        std::uint64_t bits;
        std::memcpy(&bits, &v, sizeof(bits));
        for (int shift = 56; shift >= 0; shift -= 8)
            out.push_back(static_cast<std::uint8_t>(bits >> shift));
    }
    return out;
}

// fCompress in the header of a file below 2 GB.
int CompressionOf(const std::vector<std::uint8_t> &data)
{
    return (data.at(33) << 24) | (data.at(34) << 16) | (data.at(35) << 8) | data.at(36);
}

bool Contains(const std::vector<std::uint8_t> &data, const std::vector<std::uint8_t> &needle)
{
    return std::search(data.begin(), data.end(), needle.begin(), needle.end()) != data.end();
}

bool Contains(const std::vector<std::uint8_t> &data, const std::string &text)
{
    return Contains(data, std::vector<std::uint8_t>(text.begin(), text.end()));
}

} // namespace

TEST_CASE("RootWriter writes histograms without ROOT")
{
    TempFile tmp;
    Histograms histograms;

    auto h1 = histograms.Create1D("energy", "Energy", 4, 0, 4, "E [keV]");
    h1->Fill(-1, 3);  // underflow
    h1->Fill(1.5, 2);
    h1->Fill(9, 1);   // overflow

    auto h2 = histograms.Create2D("matrix", "Matrix", 2, 0, 2, "x", 3, 0, 3, "y", "detectors/ge");
    h2->Fill(1.5, 0.5, 4);
    h2->Fill(0.5, 2.5, 5);

    auto h3 = histograms.Create3D("cube", "Cube", 2, 0, 2, "x", 2, 0, 2, "y", 2, 0, 2, "z", "detectors");
    h3->Fill(1.5, 0.5, 1.5, 6);

    // Uncompressed, and zlib (which the test can decompress)
    for (const int compression : {0, RootWriter::kDefaultCompression}) {
        CAPTURE(compression);
        RootWriter::Write(histograms, tmp.path.string().c_str(), "test", "RECREATE", compression);

        const auto data = ReadFile(tmp.path);
        CHECK(CompressionOf(data) == compression);
        REQUIRE(data.size() > 100);
        CHECK(std::string(data.begin(), data.begin() + 4) == "root");
        for (const std::string text : {"TH1D", "TH2D", "TH3D", "energy", "matrix", "cube", "detectors", "ge", "E [keV]"})
            CHECK_MESSAGE(Contains(data, text), text);

        std::vector<double> bins1;
        for (Axis::index_t i = 0; i < 6; ++i)
            bins1.push_back(static_cast<double>(h1->GetBinContent(i)));
        CHECK(bins1 == std::vector<double>{3, 0, 2, 0, 0, 1});
        CHECK(Contains(data, EncodeBins(bins1)));

        std::vector<double> bins2;
        for (Axis::index_t y = 0; y < 5; ++y)
            for (Axis::index_t x = 0; x < 4; ++x)
                bins2.push_back(static_cast<double>(h2->GetBinContent(x, y)));
        CHECK(bins2[2 + 4 * 1] == 4);
        CHECK(Contains(data, EncodeBins(bins2)));

        std::vector<double> bins3;
        for (Axis::index_t z = 0; z < 4; ++z)
            for (Axis::index_t y = 0; y < 4; ++y)
                for (Axis::index_t x = 0; x < 4; ++x)
                    bins3.push_back(static_cast<double>(h3->GetBinContent(x, y, z)));
        CHECK(bins3[2 + 4 * (1 + 4 * 2)] == 6);
        CHECK(Contains(data, EncodeBins(bins3)));
    }
}

TEST_CASE("RootWriter copies every bin of histograms with different bin counts per axis")
{
    TempFile tmp;
    Histograms histograms;

    // A different number of bins on each axis, and a different value in every bin,
    // under- and overflow included, so any mix-up of the axes shows.
    auto h2 = histograms.Create2D("matrix", "Matrix", 3, 0, 3, "x", 5, 0, 5, "y");
    for (int y = -1; y <= 5; ++y)
        for (int x = -1; x <= 3; ++x)
            h2->Fill(x + 0.5, y + 0.5, 1 + (x + 1) + 10 * (y + 1));

    auto h3 = histograms.Create3D("cube", "Cube", 2, 0, 2, "x", 3, 0, 3, "y", 4, 0, 4, "z");
    for (int z = -1; z <= 4; ++z)
        for (int y = -1; y <= 3; ++y)
            for (int x = -1; x <= 2; ++x)
                h3->Fill(x + 0.5, y + 0.5, z + 0.5, 1 + (x + 1) + 10 * (y + 1) + 100 * (z + 1));

    RootWriter::Write(histograms, tmp.path.string().c_str(), "test", "RECREATE", 0);
    const auto data = ReadFile(tmp.path);

    std::vector<double> bins2;
    for (Axis::index_t y = 0; y < 7; ++y)
        for (Axis::index_t x = 0; x < 5; ++x)
            bins2.push_back(static_cast<double>(1 + x + 10 * y));
    CHECK(Contains(data, EncodeBins(bins2)));

    std::vector<double> bins3;
    for (Axis::index_t z = 0; z < 6; ++z)
        for (Axis::index_t y = 0; y < 5; ++y)
            for (Axis::index_t x = 0; x < 4; ++x)
                bins3.push_back(static_cast<double>(1 + x + 10 * y + 100 * z));
    CHECK(Contains(data, EncodeBins(bins3)));
}

TEST_CASE("GetRow gives the bins of one row along x")
{
    Histograms histograms;
    auto h2 = histograms.Create2D("m", "", 3, 0, 3, "x", 2, 0, 2, "y");
    h2->Fill(2.5, 1.5, 7);
    const auto *row2 = h2->GetRow(2);
    CHECK(row2[3] == 7);
    CHECK(row2[3] == h2->GetBinContent(3, 2));
    CHECK_THROWS_AS(h2->GetRow(4), std::out_of_range);

    auto h3 = histograms.Create3D("c", "", 3, 0, 3, "x", 2, 0, 2, "y", 4, 0, 4, "z");
    h3->Fill(0.5, 1.5, 3.5, 9);
    const auto *row3 = h3->GetRow(2, 4);
    CHECK(row3[1] == 9);
    CHECK(row3[1] == h3->GetBinContent(1, 2, 4));
    CHECK_THROWS_AS(h3->GetRow(4, 0), std::out_of_range);
    CHECK_THROWS_AS(h3->GetRow(0, 6), std::out_of_range);
}

TEST_CASE("RootWriter compression settings")
{
    TempFile tmp;
    Histograms histograms;
    auto h = histograms.Create2D("m", "m", 500, 0, 500, "x", 500, 0, 500, "y");
    for (int i = 0; i < 500; ++i)
        h->Fill(i, i, i);
    const auto path = tmp.path.string();

    RootWriter::Write(histograms, path.c_str());
    const auto zlib = ReadFile(tmp.path);
    CHECK(CompressionOf(zlib) == 101);

    RootWriter::Write(histograms, path.c_str(), "", "RECREATE", 0);
    CHECK(fs::file_size(tmp.path) > 8 * 502 * 502);

    // zstd, if NoROOTo was built with it
    bool have_zstd = true;
    try {
        RootWriter::Write(histograms, path.c_str(), "", "RECREATE", 505);
    } catch (const std::invalid_argument &) {
        have_zstd = false;
    }
    if (have_zstd) {
        std::ifstream in(tmp.path, std::ios::binary);
        std::vector<std::uint8_t> zstd{std::istreambuf_iterator<char>(in), {}};
        CHECK(CompressionOf(zstd) == 505);
        CHECK(Contains(zstd, std::string("ZS")));
    }

    CHECK_THROWS_AS(RootWriter::Write(histograms, path.c_str(), "", "RECREATE", 404), std::invalid_argument); // LZ4
    CHECK_THROWS_AS(RootWriter::Write(histograms, path.c_str(), "", "RECREATE", 110), std::invalid_argument); // zlib 10
}

TEST_CASE("RootWriter options")
{
    TempFile tmp;
    Histograms histograms;
    histograms.Create1D("h", "h", 1, 0, 1, "x");

    CHECK_NOTHROW(RootWriter::Write(histograms, tmp.path.string().c_str(), "", "NEW"));
    CHECK_THROWS_AS(RootWriter::Write(histograms, tmp.path.string().c_str(), "", "NEW"), std::runtime_error);
    CHECK_NOTHROW(RootWriter::Write(histograms, tmp.path.string().c_str(), "", "recreate"));
    CHECK_THROWS_AS(RootWriter::Write(histograms, tmp.path.string().c_str(), "", "UPDATE"), std::invalid_argument);
}

TEST_CASE("RootWriter writes into a directory of an open file")
{
    TempFile tmp;
    Histograms histograms;
    auto h1 = histograms.Create1D("energy", "Energy", 4, 0, 4, "E [keV]");
    h1->Fill(1.5, 7);
    auto h2 = histograms.Create2D("matrix", "Matrix", 2, 0, 2, "x", 3, 0, 3, "y", "detectors/ge");
    h2->Fill(1.5, 0.5, 4);

    {
        norooto::FileOptions options;
        options.compression = norooto::Compression::None();
        norooto::File file(tmp.path.string(), options);
        file.Write(norooto::TH1D("other", "Written before", {1, 0., 1.}));
        RootWriter::Write(histograms, file.Mkdir("hists"));
        CHECK(file.IsOpen()); // left to the caller to close
    }

    const auto data = ReadFile(tmp.path);
    for (const std::string text : {"other", "hists", "energy", "matrix", "detectors", "ge"})
        CHECK_MESSAGE(Contains(data, text), text);
    std::vector<double> bins1;
    for (Axis::index_t i = 0; i < 6; ++i)
        bins1.push_back(static_cast<double>(h1->GetBinContent(i)));
    CHECK(Contains(data, EncodeBins(bins1)));
}

TEST_CASE("RootWriter writes an axis without bins as one empty bin, as ROOT did")
{
    TempFile tmp;
    Histograms histograms;
    // As for a detector type with no detectors in the setup.
    auto h2 = histograms.Create2D("none", "No detectors", 3, 0, 3, "x", 0, 0, 0, "detector");
    h2->Fill(1.5, -1, 2); // y underflow
    h2->Fill(1.5, 5, 3);  // y overflow
    auto h1 = histograms.Create1D("empty", "Empty", 0, 0, 0, "x");
    h1->Fill(-1, 4);

    norooto::FileOptions options;
    options.compression = norooto::Compression::None();
    REQUIRE_NOTHROW(RootWriter::Write(histograms, tmp.path.string().c_str(), "", "RECREATE", 0));

    const auto data = ReadFile(tmp.path);
    // ROOT's layout: 5 x-bins by 3 y-bins (underflow, the empty bin, overflow).
    std::vector<double> bins2(5 * 3, 0.);
    bins2[2 + 5 * 0] = 2;
    bins2[2 + 5 * 2] = 3;
    CHECK(Contains(data, EncodeBins(bins2)));
    CHECK(Contains(data, EncodeBins({4, 0, 0})));
}
