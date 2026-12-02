#include "core/password.h"

#include <gtest/gtest.h>

using namespace erp::core;

TEST(Password, HashVerifiesOnlyTheOriginalPassword) {
    const auto hash = hashPassword("correct horse battery staple");
    EXPECT_EQ(hash.rfind("$argon2id$", 0), 0u);
    EXPECT_TRUE(verifyPassword("correct horse battery staple", hash));
    EXPECT_FALSE(verifyPassword("correct horse battery stapl", hash));
}

TEST(Password, SamePasswordGetsDifferentSalts) {
    EXPECT_NE(hashPassword("same password twice"), hashPassword("same password twice"));
}

TEST(Password, RejectsMalformedHashes) {
    EXPECT_FALSE(verifyPassword("anything", ""));
    EXPECT_FALSE(verifyPassword("anything", "plaintext"));
    EXPECT_FALSE(verifyPassword("anything", "$argon2i$v=19$m=16,t=2,p=1$c2FsdA$aGFzaA"));
}

TEST(Password, PolicyRequiresTwelveCharacters) {
    EXPECT_EQ(checkPasswordPolicy("short"), "password_too_short");
    EXPECT_EQ(checkPasswordPolicy(std::string(257, 'x')), "password_too_long");
    EXPECT_FALSE(checkPasswordPolicy("twelve chars").has_value());
}
