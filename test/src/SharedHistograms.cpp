#include <doctest/doctest.h>

#include <stdexcept>

#include <histogram/SharedHistograms.h>
#include <histogram/internal/SharedMemoryBackend.h>

#include <string>

#if defined(__linux__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#endif

TEST_SUITE_BEGIN("SharedHistograms");

namespace {

std::string MakeSharedName(const std::string &suffix)
{
#if defined(__linux__) || defined(__APPLE__)
    return "/histogram_test_" + suffix;
#else
    return "histogram_test_" + suffix;
#endif
}

} // namespace

TEST_CASE("Creator and consumer can share 1D/2D/3D histograms")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("basic");
    ::shm_unlink(shared_name.c_str());

    auto creator = SharedHistograms::Create(shared_name, 4 * 1024 * 1024, 16, true);
    auto h1 = creator.Create1D("h1", "title1", 16, 0, 16, "x");
    auto h2 = creator.Create2D("h2", "title2", 8, 0, 8, "x", 10, -5, 5, "y");
    auto h3 = creator.Create3D("h3", "title3", 4, 0, 4, "x", 5, 0, 5, "y", 6, 0, 6, "z");

    h1->Fill(4.2, 3);
    h2->Fill(1.1, 2.2, 5);
    h3->Fill(1.1, 2.2, 3.3, 7);

    auto consumer = SharedHistograms::Attach(shared_name);
    auto c1 = consumer.Find1D("h1");
    auto c2 = consumer.Find2D("h2");
    auto c3 = consumer.Find3D("h3");
    auto c4 = consumer.Find3D("h4");

    REQUIRE(c1.get() != nullptr);
    REQUIRE(c2.get() != nullptr);
    REQUIRE(c3.get() != nullptr);
    REQUIRE(c4.get() == nullptr);

    CHECK(c1->GetEntries() == 1);
    CHECK(c2->GetEntries() == 1);
    CHECK(c3->GetEntries() == 1);

    CHECK(c1->GetBinContent(c1->GetAxisX().FindBin(4.2)) == 3);
    CHECK(c2->GetBinContent(c2->GetAxisX().FindBin(1.1), c2->GetAxisY().FindBin(2.2)) == 5);
    CHECK(c3->GetBinContent(c3->GetAxisX().FindBin(1.1), c3->GetAxisY().FindBin(2.2), c3->GetAxisZ().FindBin(3.3)) == 7);

    // Whole rows along x, as RootWriter reads them.
    const auto x2 = c2->GetAxisX().FindBin(1.1), y2 = c2->GetAxisY().FindBin(2.2);
    CHECK(c2->GetRow(y2)[x2] == 5);
    CHECK_THROWS_AS(c2->GetRow(c2->GetAxisY().GetBinCountAll()), std::out_of_range);
    const auto x3 = c3->GetAxisX().FindBin(1.1), y3 = c3->GetAxisY().FindBin(2.2), z3 = c3->GetAxisZ().FindBin(3.3);
    CHECK(c3->GetRow(y3, z3)[x3] == 7);
    CHECK_THROWS_AS(c3->GetRow(0, c3->GetAxisZ().GetBinCountAll()), std::out_of_range);
#else
    CHECK_THROWS(SharedHistograms::Create("unsupported", 1024, 2, true));
#endif
}

TEST_CASE("Consumer cannot create histograms")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("readonly");
    ::shm_unlink(shared_name.c_str());

    auto creator = SharedHistograms::Create(shared_name, 2 * 1024 * 1024, 8, true);
    creator.Create1D("h1", "title1", 16, 0, 16, "x");

    auto consumer = SharedHistograms::Attach(shared_name);
    CHECK_THROWS(consumer.Create1D("h2", "title2", 16, 0, 16, "x"));
#else
    CHECK(true);
#endif
}

TEST_CASE("Shared attach fails on missing segment")
{
    CHECK_THROWS(SharedHistograms::Attach("/histogram_non_existing_segment_123456"));
}

TEST_CASE("GetAll1D/2D/3D returns correct histograms")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("getall");
    ::shm_unlink(shared_name.c_str());

    auto creator = SharedHistograms::Create(shared_name, 2 * 1024 * 1024, 16, true);

    auto h1 = creator.Create1D("h1", "t1", 10, 0, 10, "x");
    auto h2 = creator.Create1D("h2", "t2", 10, 0, 10, "x");
    auto h3 = creator.Create2D("h3", "t3", 5, 0, 5, "x", 6, 0, 6, "y");
    auto h4 = creator.Create3D("h4", "t4", 3, 0, 3, "x", 4, 0, 4, "y", 5, 0, 5, "z");

    auto consumer = SharedHistograms::Attach(shared_name);

    auto list1 = consumer.GetAll1D();
    auto list2 = consumer.GetAll2D();
    auto list3 = consumer.GetAll3D();

    CHECK(list1.size() == 2);
    CHECK(list2.size() == 1);
    CHECK(list3.size() == 1);

    // Verify names (order not guaranteed, so just check presence)
    bool found_h1 = false, found_h2 = false;
    for (const auto &h : list1) {
        if (h->GetName() == "h1") found_h1 = true;
        if (h->GetName() == "h2") found_h2 = true;
    }

    CHECK(found_h1);
    CHECK(found_h2);
#else
    CHECK(true);
#endif
}

TEST_CASE("ResetAll clears all histograms")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("resetall");
    ::shm_unlink(shared_name.c_str());

    auto creator = SharedHistograms::Create(shared_name, 2 * 1024 * 1024, 8, true);

    auto h1 = creator.Create1D("h1", "t1", 10, 0, 10, "x");
    auto h2 = creator.Create2D("h2", "t2", 5, 0, 5, "x", 5, 0, 5, "y");

    h1->Fill(2.0, 5);
    h2->Fill(1.0, 1.0, 7);

    creator.ResetAll();

    CHECK(h1->GetEntries() == 0);
    CHECK(h2->GetEntries() == 0);

    CHECK(h1->GetBinContent(h1->GetAxisX().FindBin(2.0)) == 0);
    CHECK(h2->GetBinContent(
        h2->GetAxisX().FindBin(1.0),
        h2->GetAxisY().FindBin(1.0)
    ) == 0);
#else
    CHECK(true);
#endif
}

TEST_CASE("ResetAll throws on read-only mapping")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("reset_ro");
    ::shm_unlink(shared_name.c_str());

    auto creator = SharedHistograms::Create(shared_name, 2 * 1024 * 1024, 8, true);
    creator.Create1D("h1", "t1", 10, 0, 10, "x");

    auto consumer = SharedHistograms::Attach(shared_name, true); // read-only

    CHECK_THROWS(consumer.ResetAll());
#else
    CHECK(true);
#endif
}

TEST_CASE("Stress: many histograms across all dimensions")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("stress_many");
    ::shm_unlink(shared_name.c_str());

    constexpr std::size_t N1 = 40;
    constexpr std::size_t N2 = 30;
    constexpr std::size_t N3 = 20;


    auto creator = SharedHistograms::Create(shared_name, 16 * 1024 * 1024, 128, true);

    // Create lots of histograms
    for (std::size_t i = 0; i < N1; ++i) {
        creator.Create1D("h1_" + std::to_string(i), "t", 16, 0, 16, "x");
    }
    for (std::size_t i = 0; i < N2; ++i) {
        creator.Create2D("h2_" + std::to_string(i), "t", 8, 0, 8, "x", 8, 0, 8, "y");
    }
    for (std::size_t i = 0; i < N3; ++i) {
        creator.Create3D("h3_" + std::to_string(i), "t", 4, 0, 4, "x", 4, 0, 4, "y", 4, 0, 4, "z");
    }

    auto consumer = SharedHistograms::Attach(shared_name);

    auto list1 = consumer.GetAll1D();
    auto list2 = consumer.GetAll2D();
    auto list3 = consumer.GetAll3D();

    CHECK(list1.size() == N1);
    CHECK(list2.size() == N2);
    CHECK(list3.size() == N3);

    // Spot-check a few
    CHECK(consumer.Find1D("h1_0").get() != nullptr);
    CHECK(consumer.Find2D("h2_10").get() != nullptr);
    CHECK(consumer.Find3D("h3_5").get() != nullptr);
#else
    CHECK(true);
#endif
}

TEST_CASE("Stress: heavy fill and global reset")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string shared_name = MakeSharedName("stress2");
    ::shm_unlink(shared_name.c_str());

    constexpr std::size_t N = 20;

    auto creator = SharedHistograms::Create(shared_name, 16 * 1024 * 1024, 64, true);

    std::vector<SharedHistogram1Dp> hists;

    for (std::size_t i = 0; i < N; ++i) {
        auto h = creator.Create1D("h_" + std::to_string(i), "t", 32, 0, 32, "x");
        hists.push_back(h);
    }

    // Fill heavily with different patterns
    for (std::size_t i = 0; i < N; ++i) {
        for (int j = 0; j < 1000; ++j) {
            double value = (j % 32) + 0.5;
            hists[i]->Fill(value, static_cast<int>(i + 1));
        }
    }

    // Verify accumulation
    for (std::size_t i = 0; i < N; ++i) {
        CHECK(hists[i]->GetEntries() == 1000);

        auto bin = hists[i]->GetAxisX().FindBin(5.5);
        CHECK(hists[i]->GetBinContent(bin) > 0); // not exact, just sanity
    }

    // Reset everything
    creator.ResetAll();

    // Verify everything is zeroed
    for (std::size_t i = 0; i < N; ++i) {
        CHECK(hists[i]->GetEntries() == 0);

        for (Axis::index_t b = 0; b < hists[i]->GetAxisX().GetBinCountAll(); ++b) {
            CHECK(hists[i]->GetBinContent(b) == 0);
        }
    }
#else
    CHECK(true);
#endif
}

TEST_CASE("NormalizeSharedMemoryName keeps short names and shortens long names")
{
    // Short names are preserved verbatim with a leading '/'.
    CHECK(HistogramInternal::NormalizeSharedMemoryName("test", 31) == "/test");
    CHECK(HistogramInternal::NormalizeSharedMemoryName("/test", 31) == "/test");

    // Exact boundary lengths remain unchanged.
    const std::string exact_macos = "/" + std::string(30, 'a');
    CHECK(exact_macos.size() == 31);
    CHECK(HistogramInternal::NormalizeSharedMemoryName(exact_macos, 31) == exact_macos);

    const std::string exact_linux = "/" + std::string(254, 'b');
    CHECK(exact_linux.size() == 255);
    CHECK(HistogramInternal::NormalizeSharedMemoryName(exact_linux, 255) == exact_linux);

    // Names exceeding macOS (31) or Linux (255) limits are deterministically shortened.
    const std::string over_macos = "histogram_experiment_with_a_very_long_human_readable_name";
    const std::string macos_a = HistogramInternal::NormalizeSharedMemoryName(over_macos, 31);
    const std::string macos_b = HistogramInternal::NormalizeSharedMemoryName("/" + over_macos, 31);
    CHECK(macos_a == macos_b);
    CHECK(macos_a.size() <= 31);
    CHECK(macos_a[0] == '/');
    CHECK(macos_a.find('/', 1) == std::string::npos);

    const std::string over_linux = "experiment_" + std::string(300, 'x');
    const std::string linux_a = HistogramInternal::NormalizeSharedMemoryName(over_linux, 255);
    const std::string linux_b = HistogramInternal::NormalizeSharedMemoryName("/" + over_linux, 255);
    CHECK(linux_a == linux_b);
    CHECK(linux_a.size() <= 255);
    CHECK(linux_a[0] == '/');
    CHECK(linux_a.find('/', 1) == std::string::npos);

    // Distinct long names sharing the same prefix do not collide.
    const std::string suffix_1 = over_linux + "_1";
    const std::string suffix_2 = over_linux + "_2";
    CHECK(HistogramInternal::NormalizeSharedMemoryName(suffix_1, 31) !=
          HistogramInternal::NormalizeSharedMemoryName(suffix_2, 31));
    CHECK(HistogramInternal::NormalizeSharedMemoryName(suffix_1, 255) !=
          HistogramInternal::NormalizeSharedMemoryName(suffix_2, 255));

    // Embedded slashes inside a shortened prefix are sanitized for POSIX portability.
    const std::string nested_long = "/run/2026/detector_array/gamma_gamma_coincidence_matrix";
    const std::string nested_short = HistogramInternal::NormalizeSharedMemoryName(nested_long, 31);
    CHECK(nested_short.size() <= 31);
    CHECK(nested_short[0] == '/');
    CHECK(nested_short.find('/', 1) == std::string::npos);

    // Very small max_length values still honor the limit.
    const std::string tiny = HistogramInternal::NormalizeSharedMemoryName(over_macos, 10);
    CHECK(tiny.size() == 10);
    CHECK(tiny[0] == '/');

    // Invalid inputs throw.
    CHECK_THROWS(HistogramInternal::NormalizeSharedMemoryName("", 31));
    CHECK_THROWS(HistogramInternal::NormalizeSharedMemoryName("/", 31));
    CHECK_THROWS(HistogramInternal::NormalizeSharedMemoryName("valid", 1));
}

TEST_CASE("Creator and consumer work with shared memory names exceeding platform limits")
{
#if defined(__linux__) || defined(__APPLE__)
    const std::string long_name_a =
        "histogram_test_very_long_shared_memory_name_" + std::string(260, 'a') + "_first";
    const std::string long_name_b =
        "histogram_test_very_long_shared_memory_name_" + std::string(260, 'a') + "_second";

    const std::string resolved_a = HistogramInternal::NormalizeSharedMemoryName(long_name_a);
    const std::string resolved_b = HistogramInternal::NormalizeSharedMemoryName(long_name_b);
    ::shm_unlink(resolved_a.c_str());
    ::shm_unlink(resolved_b.c_str());

    auto creator_a = SharedHistograms::Create(long_name_a, 2 * 1024 * 1024, 8, true);
    auto creator_b = SharedHistograms::Create("/" + long_name_b, 2 * 1024 * 1024, 8, true);

    auto ha = creator_a.Create1D("ha", "title_a", 16, 0, 16, "x");
    auto hb = creator_b.Create1D("hb", "title_b", 16, 0, 16, "x");
    ha->Fill(3.5, 11);
    hb->Fill(7.5, 29);

    // Attach works regardless of whether the caller includes a leading '/'.
    auto consumer_a = SharedHistograms::Attach("/" + long_name_a);
    auto consumer_b = SharedHistograms::Attach(long_name_b);

    auto ca = consumer_a.Find1D("ha");
    auto cb = consumer_b.Find1D("hb");
    REQUIRE(ca.get() != nullptr);
    REQUIRE(cb.get() != nullptr);
    CHECK(consumer_a.Find1D("hb").get() == nullptr);
    CHECK(consumer_b.Find1D("ha").get() == nullptr);
    CHECK(ca->GetBinContent(ca->GetAxisX().FindBin(3.5)) == 11);
    CHECK(cb->GetBinContent(cb->GetAxisX().FindBin(7.5)) == 29);

    // Attempting to re-create an active segment must fail without unlinking it.
    CHECK_THROWS(SharedHistograms::Create(long_name_a, 2 * 1024 * 1024, 8, true));
    auto consumer_a_again = SharedHistograms::Attach(long_name_a);
    REQUIRE(consumer_a_again.Find1D("ha").get() != nullptr);
#else
    CHECK(true);
#endif
}

TEST_SUITE_END();
