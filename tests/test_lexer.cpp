#include <gtest/gtest.h>

#include "dbc/lexer.h"

TEST(Lexer, SkipsCommentAndTracksLine) {
  Lexer lx("BO_ 100 Msg: 8 ECU // trailing\nSG_ Sig : 0|8@1+ (1,0) [0|0] \"\" ECU");
  auto t = lx.next();
  EXPECT_EQ(t.kind, TokKind::Identifier);
  EXPECT_EQ(t.text, "BO_");
  EXPECT_EQ(t.line, 1);
}

TEST(Lexer, HandlesNegativeAndExponentNumbers) {
  Lexer lx("-1.5e-3 2E4 0");
  EXPECT_EQ(lx.next().text, "-1.5e-3");
  EXPECT_EQ(lx.next().text, "2E4");
}

TEST(Lexer, QuotedStringKeepsContent) {
  Lexer lx("\"km/h \"");
  auto t = lx.next();
  EXPECT_EQ(t.kind, TokKind::String);
  EXPECT_EQ(t.text, "km/h ");
}

// The comment ends the line, so the next token belongs to line 2 even though the comment
// itself holds no token.
TEST(Lexer, TokenAfterCommentReportsNextLine) {
  Lexer lx("BO_ 100 Msg: 8 ECU // no newline in the comment itself\nSG_ Sig : 0|8@1+");
  EXPECT_EQ(lx.next().text, "BO_");
  auto t = lx.next();
  EXPECT_EQ(t.text, "100");
  EXPECT_EQ(t.line, 1);
  Lexer rest("// nothing but a comment\nSG_");
  auto sg = rest.next();
  EXPECT_EQ(sg.text, "SG_");
  EXPECT_EQ(sg.line, 2);
}

TEST(Lexer, EndRepeatsAtEof) {
  Lexer lx("BO_");
  EXPECT_EQ(lx.next().kind, TokKind::Identifier);
  EXPECT_EQ(lx.next().kind, TokKind::End);
  EXPECT_EQ(lx.next().kind, TokKind::End);
}
