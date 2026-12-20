/*!
 * \file RootWriter.cpp
 * \brief Implementation of RootWriter, using NoROOTo.
 * \author Vetle W. Ingeberg
 * \copyright MIT License, see LICENSE
 */

#include "RootWriter.h"

#include <noroot/NoROOTo.h>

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

noroot::Axis MakeAxis(const Axis &axis)
{
    return {static_cast<int>(RootBins(axis)), axis.GetLeft(), axis.GetRight(), axis.GetTitle()};
}

void StyleAxis(noroot::Axis &axis, float title_size, float label_size)
{
    axis.style.title_size = title_size;
    axis.style.label_size = label_size;
}

noroot::Directory &Navigate(const Named &named, noroot::Directory &directory)
{
    const std::string path = named.GetPath();
    if ( path.empty() )
        return directory;
    // The last level gets the last path component as title, as before.
    return directory.Mkdir(path, path.substr(path.find_last_of('/') + 1));
}

template<typename T>
noroot::TH1D CreateTH1(T h)
{
    const Axis& xax = h->GetAxisX();
    const auto channels = RootBins(xax);
    noroot::TH1D r(h->GetName(), h->GetTitle(), MakeAxis(xax));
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

template<typename T>
noroot::TH2D CreateTH2(T h)
{
    const Axis& xax = h->GetAxisX();
    const Axis& yax = h->GetAxisY();
    const auto xchannels = RootBins(xax);
    const auto ychannels = RootBins(yax);
    noroot::TH2D mat(h->GetName(), h->GetTitle(), MakeAxis(xax), MakeAxis(yax));
    mat.option = "colz";
    mat.contour.assign(64, 0.);

    StyleAxis(mat.XAxis(), kTitleSize, kLabelSize);
    StyleAxis(mat.YAxis(), kTitleSize, kLabelSize);
    mat.YAxis().style.title_offset = 1.3f;
    mat.ZAxis().style.label_size = 0.025f;

    auto& contents = mat.Contents();
    for(Axis::index_t iy=0; iy<ychannels+2; ++iy){
        const auto sy = SourceBin(yax, iy);
        for(Axis::index_t ix=0; ix<xchannels+2; ++ix){
            const auto sx = SourceBin(xax, ix);
            if ( sx >= 0 && sy >= 0 )
                contents[ix + (xchannels+2)*iy] = static_cast<double>(h->GetBinContent(sx, sy));
        }
    }
    mat.entries = h->GetEntries();
    return mat;
}

template<typename T>
noroot::TH3D CreateTH3(T h)
{
    const Axis& xax = h->GetAxisX();
    const Axis& yax = h->GetAxisY();
    const Axis& zax = h->GetAxisZ();
    const auto xchannels = RootBins(xax);
    const auto ychannels = RootBins(yax);
    const auto zchannels = RootBins(zax);
    noroot::TH3D cube(h->GetName(), h->GetTitle(), MakeAxis(xax), MakeAxis(yax), MakeAxis(zax));
    cube.option = "colz";
    cube.contour.assign(64, 0.);

    StyleAxis(cube.XAxis(), kTitleSize, kLabelSize);
    StyleAxis(cube.YAxis(), kTitleSize, kLabelSize);
    cube.YAxis().style.title_offset = 1.3f;
    cube.ZAxis().style.label_size = 0.025f;

    auto& contents = cube.Contents();
    for(Axis::index_t iz=0; iz<zchannels+2; ++iz){
        const auto sz = SourceBin(zax, iz);
        for(Axis::index_t iy=0; iy<ychannels+2; ++iy){
            const auto sy = SourceBin(yax, iy);
            for(Axis::index_t ix=0; ix<xchannels+2; ++ix){
                const auto sx = SourceBin(xax, ix);
                if ( sx >= 0 && sy >= 0 && sz >= 0 )
                    contents[ix + (xchannels+2)*(iy + (ychannels+2)*iz)] =
                        static_cast<double>(h->GetBinContent(sx, sy, sz));
            }
        }
    }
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
void WriteInto(List& histograms, noroot::Directory &directory)
{
    for(auto & it : histograms.GetAll1D())
        Navigate(*it, directory).Write(CreateTH1(it));

    for(auto & it : histograms.GetAll2D())
        Navigate(*it, directory).Write(CreateTH2(it));

    for(auto & it : histograms.GetAll3D())
        Navigate(*it, directory).Write(CreateTH3(it));
}

template<typename List>
void WriteAll(List& histograms, const char *filename, const char *title, const char *options, int compression)
{
    CheckOptions(filename, options);
    noroot::FileOptions file_options;
    file_options.title = title ? title : "";
    file_options.compression = noroot::Compression::FromSettings(compression);
    noroot::File outfile(filename, file_options);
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

void RootWriter::Write(Histograms& histograms, noroot::Directory& directory)
{
    WriteInto(histograms, directory);
}

// ########################################################################

void RootWriter::Write(SharedHistograms& histograms, noroot::Directory& directory)
{
    WriteInto(histograms, directory);
}
