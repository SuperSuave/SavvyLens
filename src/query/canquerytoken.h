#ifndef CANQUERYTOKEN_H
#define CANQUERYTOKEN_H

// Qt headers
#include <QString>

// C++ standard-library headers
#include <cstdint>

namespace CanQuery {

enum class TokenType {
    Identifier,       // e.g. "id", "bus", "byte", "D4", "FF", "0A"
    Number,           // e.g. "123", "0x123"
    Colon,            // :
    DotDot,           // ..
    LeftBracket,      // [
    RightBracket,     // ]
    LeftParen,        // (
    RightParen,       // )
    Comma,            // ,
    Semicolon,        // ;
    Newline,          // \n, \r\n, \r
    Bang,             // !
    Minus,            // -
    Arrow,            // ->
    Star,             // *
    StarStar,         // **
    Question,         // ?
    QuestionQuestion, // ??
    EqualsEquals,     // ==
    NotEquals,        // !=
    LessThan,         // <
    LessEquals,       // <=
    GreaterThan,      // >
    GreaterEquals,    // >=
    StringLiteral,    // e.g. "unlock"
    EndOfInput,       // End of input stream
    Unknown           // Syntax/lexical error
};

struct Token {
    TokenType type = TokenType::Unknown;
    QString text;
    quint64 numericValue = 0;
    int position = 0;

    constexpr bool isValid() const noexcept
    {
        return type != TokenType::Unknown;
    }
};

} // namespace CanQuery

#endif // CANQUERYTOKEN_H
