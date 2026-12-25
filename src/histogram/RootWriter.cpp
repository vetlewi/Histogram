/*!
 * \file RootWriter.cpp
 * \brief Implementation of RootWriter, using NoROOTo.
 * \author Vetle W. Ingeberg
 * \copyright MIT License, see LICENSE
 */

#include "RootWriter.h"

#include <norooto/NoROOTo.h>

#include "Histogram1D.h"
#include "Histogram2D.h"
#include "Histogram3D.h"
#include "Histograms.h"
#include "SharedHistograms.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr float kTitleSize = 0.03f;
constexpr float kLabelSize = 0.03f;

// ROOT's histogram constructors turn an axis without bins into one empty bin, and
// RootWriter wrote such histograms through ROOT before. Keep doing that.
Axis::index_t RootBins(const Axis &axis)
{
    return std::max<Axis::index_t>(1, axis.GetBinCount());
}

// The bin of the histogram for ROOT's bin i (counting under- and overflow), or -1
// for the empty bin added to an axis without bins.
long long SourceBin(const Axis &axis, Axis::index_t i)
{
    if ( axis.GetBinCount() > 0 )
        return static_cast<long long>(i);
    return ( i == 0 ) ? 0 : ( i == 1 ) ? -1 : 1;
}

bool HasBins(const Axis &axis)
{
    return axis.GetBinCount() > 0;
}

norooto::Axis MakeAxis(const Axis &axis)
{
    return {static_cast<int>(RootBins(axis)), axis.GetLeft(), axis.GetRight(), axis.GetTitle()};
}

void StyleAxis(norooto::Axis &axis, float title_size, float label_size)
{
    axis.style.title_size = title_size;
    axis.style.label_size = label_size;
}

norooto::Directory &Navigate(const Named &named, norooto::Directory &directory)
{
    const std::string path = named.GetPath();
    if ( path.empty() )
        return directory;
    // The last level gets the last path component as title, as before.
    return directory.Mkdir(path, path.substr(path.find_last_of('/') + 1));
}

template<typename T>
norooto::TH1D CreateTH1(T h)
{
    const Axis& xax = h->GetAxisX();
    const auto channels = RootBins(xax);
    norooto::TH1D r(h->GetName(), h->GetTitle(), MakeAxis(xax));
    StyleAxis(r.XAxis(), kTitleSize, kLabelSize);

    char buf[8];
    std::snprintf(buf, sizeof(buf), "%.2f", xax.GetBinWidth());
    r.YAxis().title = "Counts/" + std::string(buf);
    StyleAxis(r.YAxis(), kTitleSize, kLabelSize);

    for(Axis::index_t i=0; i<channels+2; ++i){
        const auto sx = SourceBin(xax, i);
        if ( sx >= 0 )
            r.Contents()[i] = static_cast<double>(h->GetBinContent(sx));
    }
    r.entries = h->GetEntries();
    return r;
}

// The bins of a 2D histogram in ROOT's order, written into `bins` (whose memory is reused).
template<typename T>
void FillBins2D(T h, std::vector<double> &bins)
{
    const Axis& xax = h->GetAxisX();
    const Axis& yax = h->GetAxisY();
    const auto xchannels = RootBins(xax);
    const auto ychannels = RootBins(yax);
    if ( HasBins(xax) && HasBins(yax) ){
        // Same layout as ROOT (x fastest, with under- and overflow): copy row by row.
        const auto nx = xax.GetBinCountAll();
        bins.resize(nx*yax.GetBinCountAll());
        for(Axis::index_t iy=0; iy<yax.GetBinCountAll(); ++iy){
            const auto *row = h->GetRow(iy);
            std::copy(row, row + nx, bins.begin() + nx*iy);
        }
        return;
    }
    bins.assign((xchannels+2)*(ychannels+2), 0.);
    for(Axis::index_t iy=0; iy<ychannels+2; ++iy){
        const auto sy = SourceBin(yax, iy);
        for(Axis::index_t ix=0; ix<xchannels+2; ++ix){
            const auto sx = SourceBin(xax, ix);
            if ( sx >= 0 && sy >= 0 )
                bins[ix + (xchannels+2)*iy] = static_cast<double>(h->GetBinContent(sx, sy));
        }
    }
}

// The bins of a 3D histogram in ROOT's order, written into `bins` (whose memory is reused).
template<typename T>
void FillBins3D(T h, std::vector<double> &bins)
{
    const Axis& xax = h->GetAxisX();
    const Axis& yax = h->GetAxisY();
    const Axis& zax = h->GetAxisZ();
    const auto xchannels = RootBins(xax);
    const auto ychannels = RootBins(yax);
    const auto zchannels = RootBins(zax);
    if ( HasBins(xax) && HasBins(yax) && HasBins(zax) ){
        // Same layout as ROOT (x fastest, with under- and overflow): copy row by row.
        const auto nx = xax.GetBinCountAll();
        const auto ny = yax.GetBinCountAll();
        bins.resize(nx*ny*zax.GetBinCountAll());
        for(Axis::index_t iz=0; iz<zax.GetBinCountAll(); ++iz){
            for(Axis::index_t iy=0; iy<ny; ++iy){
                const auto *row = h->GetRow(iy, iz);
                std::copy(row, row + nx, bins.begin() + nx*(iy + ny*iz));
            }
        }
        return;
    }
    bins.assign((xchannels+2)*(ychannels+2)*(zchannels+2), 0.);
    for(Axis::index_t iz=0; iz<zchannels+2; ++iz){
        const auto sz = SourceBin(zax, iz);
        for(Axis::index_t iy=0; iy<ychannels+2; ++iy){
            const auto sy = SourceBin(yax, iy);
            for(Axis::index_t ix=0; ix<xchannels+2; ++ix){
                const auto sx = SourceBin(xax, ix);
                if ( sx >= 0 && sy >= 0 && sz >= 0 )
                    bins[ix + (xchannels+2)*(iy + (ychannels+2)*iz)] =
                        static_cast<double>(h->GetBinContent(sx, sy, sz));
            }
        }
    }
}

// The histogram takes over `bins`; WriteInto() takes the memory back after writing.
template<typename T>
norooto::TH2D CreateTH2(T h, std::vector<double> &bins)
{
    FillBins2D(h, bins);
    norooto::TH2D mat(h->GetName(), h->GetTitle(), MakeAxis(h->GetAxisX()), MakeAxis(h->GetAxisY()), std::move(bins));
    mat.option = "colz";
    mat.contour.assign(64, 0.);

    StyleAxis(mat.XAxis(), kTitleSize, kLabelSize);
    StyleAxis(mat.YAxis(), kTitleSize, kLabelSize);
    mat.YAxis().style.title_offset = 1.3f;
    mat.ZAxis().style.label_size = 0.025f;
    mat.entries = h->GetEntries();
    return mat;
}

template<typename T>
norooto::TH3D CreateTH3(T h, std::vector<double> &bins)
{
    FillBins3D(h, bins);
    norooto::TH3D cube(h->GetName(), h->GetTitle(), MakeAxis(h->GetAxisX()), MakeAxis(h->GetAxisY()),
                      MakeAxis(h->GetAxisZ()), std::move(bins));
    cube.option = "colz";
    cube.contour.assign(64, 0.);

    StyleAxis(cube.XAxis(), kTitleSize, kLabelSize);
    StyleAxis(cube.YAxis(), kTitleSize, kLabelSize);
    cube.YAxis().style.title_offset = 1.3f;
    cube.ZAxis().style.label_size = 0.025f;
    cube.entries = h->GetEntries();
    return cube;
}

void CheckOptions(const char *filename, const char *options)
{
    std::string opt = options ? options : "";
    std::transform(opt.begin(), opt.end(), opt.begin(), [](unsigned char c){ return std::toupper(c); });
    if ( opt.empty() || opt == "RECREATE" )
        return;
    if ( opt == "NEW" || opt == "CREATE" ){
        if ( std::filesystem::exists(filename) )
            throw std::runtime_error("RootWriter: '" + std::string(filename) + "' already exists.");
        return;
    }
    throw std::invalid_argument("RootWriter: unsupported option '" + std::string(options) +
                                "', use RECREATE, NEW or CREATE.");
}

template<typename List>
void WriteInto(List& histograms, norooto::Directory &directory)
{
    for(auto & it : histograms.GetAll1D())
        Navigate(*it, directory).Write(CreateTH1(it));

    // One buffer for the bins of every matrix and cube: each histogram borrows it, and it is
    // taken back after writing, so large histograms do not each allocate (and page in) their own.
    std::vector<double> bins;

    for(auto & it : histograms.GetAll2D()){
        auto mat = CreateTH2(it, bins);
        Navigate(*it, directory).Write(mat);
        bins = std::move(mat.Contents());
    }

    for(auto & it : histograms.GetAll3D()){
        auto cube = CreateTH3(it, bins);
        Navigate(*it, directory).Write(cube);
        bins = std::move(cube.Contents());
    }
}

template<typename List>
void WriteAll(List& histograms, const char *filename, const char *title, const char *options, int compression)
{
    CheckOptions(filename, options);
    norooto::FileOptions file_options;
    file_options.title = title ? title : "";
    file_options.compression = norooto::Compression::FromSettings(compression);
    norooto::File outfile(filename, file_options);
    WriteInto(histograms, outfile.Root());
    outfile.Close();
}

} // namespace

// ########################################################################

void RootWriter::Write(Histograms& histograms, const char *filename,
                       const char *title, const char *options, int compression)
{
    WriteAll(histograms, filename, title, options, compression);
}

// ########################################################################

void RootWriter::Write(SharedHistograms& histograms, const char *filename,
                       const char *title, const char *options, int compression)
{
    WriteAll(histograms, filename, title, options, compression);
}

// ########################################################################

void RootWriter::Write(Histograms& histograms, norooto::Directory& directory)
{
    WriteInto(histograms, directory);
}

// ########################################################################

void RootWriter::Write(SharedHistograms& histograms, norooto::Directory& directory)
{
    WriteInto(histograms, directory);
}
