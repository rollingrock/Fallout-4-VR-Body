#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "TextsChecks.h"

// FRIK's texts files, data/strings/: each translation against the English, and the keys the code and the config spec
// show against the English.

TEST_CASE("Texts: each translation has the English's keys, values and tags")
{
    REQUIRE_FALSE(f4cf::test::translationFiles(FRIK_STRINGS_EN).empty());
    for (const auto& problem : f4cf::test::translationProblems(FRIK_STRINGS_EN)) {
        FAIL_CHECK(problem);
    }
}

TEST_CASE("Texts: the keys the code and the config spec show and the English's are the same")
{
    auto files = f4cf::test::filesUnder(FRIK_SOURCE_DIR, { ".cpp", ".h" });
    files.append_range(f4cf::test::filesUnder(FRIK_SPEC_DIR, { "spec.json" }));
    for (const auto& problem : f4cf::test::codeKeyProblems(FRIK_STRINGS_EN, files)) {
        FAIL_CHECK(problem);
    }
}
