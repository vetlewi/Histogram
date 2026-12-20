//
// Created by Vetle Wegner Ingeberg on 19/02/2021.
//

#ifndef ROOTWRITER_H
#define ROOTWRITER_H

class Histograms;
class SharedHistograms;

//! Functions to write histograms into ROOT files.
//!
/*!
 * \class RootWriter
 * \brief Class to write histograms in ROOT files.
 * \details Writes every histogram of a list to a ROOT file, in the directory given by
 * its path. ROOT is not needed: files are written with NoROOTo. Histograms are
 * stored as TH1D, TH2D and TH3D.
 *
 * The compression is given as in ROOT, 100 * algorithm + level:
 * 0 for none, 101 for zlib at level 1 (the default, as in ROOT's TFile),
 * 505 for zstd at level 5 (smaller files; read by ROOT 6.20 and later).
 * \author Vetle W. Ingeberg
 * \copyright MIT License, see LICENSE
 */
class RootWriter {
public:
    //! ROOT's default compression for TFile: zlib at level 1.
    static constexpr int kDefaultCompression = 101;

    //! Write many histograms at once.
    /*! All of the histograms in the list will be written.
     *  \throws std::invalid_argument for an unsupported option or compression,
     *          std::runtime_error if the file cannot be written.
     */
    static void Write( Histograms& histograms,          /*!< The histogram list.      */
                       const char *filename,            /*!< The output filename.     */
                       const char *title = "",          /*!< Title of the ROOT file.  */
                       const char *options = "RECREATE", /*!< "RECREATE" overwrites an existing file; "NEW" or "CREATE" refuse to. */
                       int compression = kDefaultCompression /*!< Compression settings, e.g. 0, 101 or 505. */);

    //! Write many shared histograms at once.
    static void Write( SharedHistograms& histograms,    /*!< The histogram list.      */
                       const char *filename,            /*!< The output filename.     */
                       const char *title = "",          /*!< Title of the ROOT file.  */
                       const char *options = "RECREATE", /*!< "RECREATE" overwrites an existing file; "NEW" or "CREATE" refuse to. */
                       int compression = kDefaultCompression /*!< Compression settings, e.g. 0, 101 or 505. */);
};

#endif  // ROOTWRITER_H
