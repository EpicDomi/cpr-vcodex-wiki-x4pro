#include <activities/wiki/WikiQuery.h>
#include <gtest/gtest.h>

using wiki::queryFromSelection;

TEST(WikiQuery, KeepsSeveralWordsOnOneLine) {
  EXPECT_EQ(queryFromSelection("Bene Gesserit"), "Bene Gesserit");
  EXPECT_EQ(queryFromSelection("Bene\nGesserit  school"), "Bene Gesserit school");
  EXPECT_EQ(queryFromSelection("Bene\xC2\xA0Gesserit"), "Bene Gesserit");
  EXPECT_EQ(queryFromSelection("Arra\xC2\xADkis"), "Arrakis");
}

TEST(WikiQuery, DropsAPossessiveEnding) {
  EXPECT_EQ(queryFromSelection("Paul's"), "Paul");
  EXPECT_EQ(queryFromSelection("Frank Herbert\xE2\x80\x99s"), "Frank Herbert");
  EXPECT_EQ(queryFromSelection("Hobson's choice"), "Hobson's choice");
  EXPECT_EQ(queryFromSelection("'s"), "'s");
}

TEST(WikiQuery, ShortensAtAWordAndNeverInsideACharacter) {
  const std::string longText(60, 'a');
  EXPECT_EQ(queryFromSelection(longText + " " + longText), longText);
  std::string accents;
  for (int i = 0; i < 60; ++i) accents += "\xC3\xA9";
  const std::string cut = queryFromSelection("x" + accents);
  EXPECT_LE(cut.size(), wiki::MAX_QUERY_BYTES);
  EXPECT_EQ(cut.size() % 2, 1u);
}

TEST(WikiQuery, EmptyStaysEmpty) {
  EXPECT_EQ(queryFromSelection(""), "");
  EXPECT_EQ(queryFromSelection(" \n "), "");
}
