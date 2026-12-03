#include "canquerylexer.h"

// Qt headers
#include <QChar>

// C++ standard-library headers
#include <cctype>

namespace CanQuery {

Lexer::Lexer(const QString &input)
    : input_(input)
{
}

void Lexer::skipWhitespace() noexcept
{
    while (cursor_ < input_.length()) {
        const QChar ch = input_.at(cursor_);
        if (ch == ' ' || ch == '\t' || ch == '\v' || ch == '\f') {
            ++cursor_;
        } else {
            break;
        }
    }
}

Token Lexer::nextToken()
{
    skipWhitespace();

    if (cursor_ >= input_.length()) {
        Token tok;
        tok.type = TokenType::EndOfInput;
        tok.position = cursor_;
        return tok;
    }

    const QChar ch = input_.at(cursor_);

    if (ch == '\r' || ch == '\n') {
        const int startPos = cursor_;
        ++cursor_;
        if (ch == '\r' && cursor_ < input_.length() && input_.at(cursor_) == '\n') {
            ++cursor_;
        }
        Token tok;
        tok.type = TokenType::Newline;
        tok.position = startPos;
        tok.text = input_.mid(startPos, cursor_ - startPos);
        return tok;
    }

    if (ch.isDigit()) {
        return lexNumberOrHex();
    }

    if (ch.isLetter() || ch == '_') {
        return lexIdentifier();
    }

    if (ch == '"' || ch == '\'') {
        return lexStringLiteral();
    }

    return lexOperatorOrSymbol();
}

QVector<Token> Lexer::tokenizeAll()
{
    QVector<Token> tokens;
    while (true) {
        Token tok = nextToken();
        tokens.append(tok);
        if (tok.type == TokenType::EndOfInput || tok.type == TokenType::Unknown) {
            break;
        }
    }
    return tokens;
}

Token Lexer::lexNumberOrHex()
{
    const int startPos = cursor_;
    Token tok;
    tok.position = startPos;

    if (cursor_ + 1 < input_.length() && input_.at(cursor_) == '0' &&
        (input_.at(cursor_ + 1) == 'x' || input_.at(cursor_ + 1) == 'X')) {
        cursor_ += 2;
        const int hexStart = cursor_;
        while (cursor_ < input_.length() &&
               std::isxdigit(static_cast<unsigned char>(input_.at(cursor_).toLatin1()))) {
            ++cursor_;
        }
        const bool hasTrailingIdent =
            cursor_ < input_.length() &&
            (input_.at(cursor_).isLetterOrNumber() || input_.at(cursor_) == '_');
        if (cursor_ == hexStart || hasTrailingIdent) {
            while (cursor_ < input_.length() &&
                   (input_.at(cursor_).isLetterOrNumber() || input_.at(cursor_) == '_')) {
                ++cursor_;
            }
            tok.text = input_.mid(startPos, cursor_ - startPos);
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Malformed hex number '%1' at position %2")
                                .arg(tok.text)
                                .arg(startPos);
            tok.type = TokenType::Unknown;
            return tok;
        }
        tok.text = input_.mid(startPos, cursor_ - startPos);
        bool ok = false;
        tok.numericValue = input_.mid(hexStart, cursor_ - hexStart).toULongLong(&ok, 16);
        tok.type = ok ? TokenType::Number : TokenType::Unknown;
        if (!ok) {
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Hex number overflow at position %1").arg(startPos);
        }
        return tok;
    }

    while (cursor_ < input_.length() && input_.at(cursor_).isDigit()) {
        ++cursor_;
    }
    if (cursor_ < input_.length() &&
        (input_.at(cursor_).isLetter() || input_.at(cursor_) == '_')) {
        while (cursor_ < input_.length() &&
               (input_.at(cursor_).isLetterOrNumber() || input_.at(cursor_) == '_')) {
            ++cursor_;
        }
        tok.text = input_.mid(startPos, cursor_ - startPos);
        tok.type = TokenType::Identifier;
        return tok;
    }
    tok.text = input_.mid(startPos, cursor_ - startPos);
    bool ok = false;
    tok.numericValue = tok.text.toULongLong(&ok, 10);
    tok.type = ok ? TokenType::Number : TokenType::Unknown;
    if (!ok) {
        hasError_ = true;
        errorPosition_ = startPos;
        errorMessage_ = QStringLiteral("Number overflow at position %1").arg(startPos);
    }
    return tok;
}

Token Lexer::lexIdentifier()
{
    const int startPos = cursor_;
    while (cursor_ < input_.length() &&
           (input_.at(cursor_).isLetterOrNumber() || input_.at(cursor_) == '_')) {
        ++cursor_;
    }

    Token tok;
    tok.position = startPos;
    tok.text = input_.mid(startPos, cursor_ - startPos);
    tok.type = TokenType::Identifier;
    return tok;
}

Token Lexer::lexStringLiteral()
{
    const int startPos = cursor_;
    const QChar quoteChar = input_.at(cursor_++);
    const int contentStart = cursor_;

    while (cursor_ < input_.length() && input_.at(cursor_) != quoteChar) {
        ++cursor_;
    }

    Token tok;
    tok.position = startPos;

    if (cursor_ >= input_.length()) {
        hasError_ = true;
        errorPosition_ = startPos;
        errorMessage_ = QStringLiteral("Unterminated string literal at position %1").arg(startPos);
        tok.type = TokenType::Unknown;
        return tok;
    }

    tok.text = input_.mid(contentStart, cursor_ - contentStart);
    tok.type = TokenType::StringLiteral;
    ++cursor_; // consume trailing quote
    return tok;
}

Token Lexer::lexOperatorOrSymbol()
{
    const int startPos = cursor_;
    const QChar ch = input_.at(cursor_++);

    Token tok;
    tok.position = startPos;

    switch (ch.unicode()) {
    case ':':
        tok.type = TokenType::Colon;
        tok.text = QStringLiteral(":");
        break;
    case '[':
        tok.type = TokenType::LeftBracket;
        tok.text = QStringLiteral("[");
        break;
    case ']':
        tok.type = TokenType::RightBracket;
        tok.text = QStringLiteral("]");
        break;
    case '(':
        tok.type = TokenType::LeftParen;
        tok.text = QStringLiteral("(");
        break;
    case ')':
        tok.type = TokenType::RightParen;
        tok.text = QStringLiteral(")");
        break;
    case ',':
        tok.type = TokenType::Comma;
        tok.text = QStringLiteral(",");
        break;
    case ';':
        tok.type = TokenType::Semicolon;
        tok.text = QStringLiteral(";");
        break;
    case '.':
        if (cursor_ < input_.length() && input_.at(cursor_) == '.') {
            ++cursor_;
            tok.type = TokenType::DotDot;
            tok.text = QStringLiteral("..");
        } else {
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Unexpected character '.' at position %1").arg(startPos);
            tok.type = TokenType::Unknown;
        }
        break;
    case '=':
        if (cursor_ < input_.length() && input_.at(cursor_) == '=') {
            ++cursor_;
            tok.type = TokenType::EqualsEquals;
            tok.text = QStringLiteral("==");
        } else {
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Unexpected single '=' at position %1").arg(startPos);
            tok.type = TokenType::Unknown;
        }
        break;
    case '!':
        if (cursor_ < input_.length() && input_.at(cursor_) == '=') {
            ++cursor_;
            tok.type = TokenType::NotEquals;
            tok.text = QStringLiteral("!=");
        } else {
            tok.type = TokenType::Bang;
            tok.text = QStringLiteral("!");
        }
        break;
    case '-':
        if (cursor_ < input_.length() && input_.at(cursor_) == '>') {
            ++cursor_;
            tok.type = TokenType::Arrow;
            tok.text = QStringLiteral("->");
        } else {
            tok.type = TokenType::Minus;
            tok.text = QStringLiteral("-");
        }
        break;
    case '*': {
        while (cursor_ < input_.length() && input_.at(cursor_) == '*') {
            ++cursor_;
        }
        tok.text = input_.mid(startPos, cursor_ - startPos);
        if (tok.text.length() == 1) {
            tok.type = TokenType::Star;
        } else if (tok.text.length() == 2) {
            tok.type = TokenType::StarStar;
        } else {
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Invalid wildcard '%1' at position %2")
                                .arg(tok.text)
                                .arg(startPos);
            tok.type = TokenType::Unknown;
        }
        break;
    }
    case '?': {
        while (cursor_ < input_.length() && input_.at(cursor_) == '?') {
            ++cursor_;
        }
        tok.text = input_.mid(startPos, cursor_ - startPos);
        if (tok.text.length() == 1) {
            tok.type = TokenType::Question;
        } else if (tok.text.length() == 2) {
            tok.type = TokenType::QuestionQuestion;
        } else {
            hasError_ = true;
            errorPosition_ = startPos;
            errorMessage_ = QStringLiteral("Invalid wildcard '%1' at position %2")
                                .arg(tok.text)
                                .arg(startPos);
            tok.type = TokenType::Unknown;
        }
        break;
    }
    case '<':
        if (cursor_ < input_.length() && input_.at(cursor_) == '=') {
            ++cursor_;
            tok.type = TokenType::LessEquals;
            tok.text = QStringLiteral("<=");
        } else {
            tok.type = TokenType::LessThan;
            tok.text = QStringLiteral("<");
        }
        break;
    case '>':
        if (cursor_ < input_.length() && input_.at(cursor_) == '=') {
            ++cursor_;
            tok.type = TokenType::GreaterEquals;
            tok.text = QStringLiteral(">=");
        } else {
            tok.type = TokenType::GreaterThan;
            tok.text = QStringLiteral(">");
        }
        break;
    default:
        hasError_ = true;
        errorPosition_ = startPos;
        errorMessage_ = QStringLiteral("Unexpected character '%1' at position %2").arg(ch).arg(startPos);
        tok.type = TokenType::Unknown;
        break;
    }

    return tok;
}

} // namespace CanQuery
