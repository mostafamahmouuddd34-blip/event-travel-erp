#include "core/tokens.h"

#include <gtest/gtest.h>

#include <set>

using namespace erp::core;

TEST(Tokens, SessionTokensAreUrlSafeAndUnique) {
    std::set<std::string> seen;
    for (int i = 0; i < 200; ++i) {
        const auto token = generateSessionToken();
        EXPECT_EQ(token.size(), 43u);
        EXPECT_EQ(token.find_first_not_of(
                      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"),
                  std::string::npos);
        EXPECT_TRUE(seen.insert(token).second);
    }
}

TEST(Tokens, Sha256MatchesKnownVector) {
    EXPECT_EQ(sha256Hex("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(sha256Hex(""),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}
