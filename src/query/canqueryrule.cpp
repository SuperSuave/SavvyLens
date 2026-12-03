#include "canqueryrule.h"

// SavvyLens headers
#include "canquerylexer.h"

// C++ standard-library headers
#include <algorithm>
#include <cctype>

namespace CanQuery {

namespace {

constexpr uint32_t kMaxCanId = 0x1FFFFFFFu; // 29-bit extended CAN ID maximum

int tokenEnd(const Token &tok) noexcept
{
    return tok.position + tok.text.length();
}

bool isAdjacent(const Token &first, const Token &second) noexcept
{
    return second.position == tokenEnd(first);
}

bool isAllHexDigits(const QString &s) noexcept
{
    if (s.isEmpty()) {
        return false;
    }
    for (const QChar ch : s) {
        if (ch.unicode() > 127 ||
            !std::isxdigit(static_cast<unsigned char>(ch.toLatin1()))) {
            return false;
        }
    }
    return true;
}

bool hasHexPrefix(const QString &s) noexcept
{
    return s.length() >= 2 && s.at(0) == '0' &&
           (s.at(1) == 'x' || s.at(1) == 'X');
}

QString stripHexPrefix(const QString &s)
{
    return hasHexPrefix(s) ? s.mid(2) : s;
}

bool isPlainWildcardToken(const Token &tok) noexcept
{
    if (tok.type == TokenType::Star || tok.type == TokenType::StarStar ||
        tok.type == TokenType::Question || tok.type == TokenType::QuestionQuestion) {
        return true;
    }
    if (tok.type == TokenType::Identifier) {
        return tok.text == QLatin1String("X") || tok.text == QLatin1String("XX") ||
               tok.text == QLatin1String("x") || tok.text == QLatin1String("xx");
    }
    return false;
}

bool isSingleLetterD(const Token &tok) noexcept
{
    return tok.type == TokenType::Identifier && tok.text.length() == 1 &&
           (tok.text.at(0) == 'D' || tok.text.at(0) == 'd');
}

bool parseCanIdToken(const Token &tok, uint32_t &outId, ParseError &err)
{
    if (tok.type != TokenType::Number && tok.type != TokenType::Identifier) {
        err = {QStringLiteral("Invalid CAN ID '%1' at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    const QString hex = stripHexPrefix(tok.text);
    if (!isAllHexDigits(hex)) {
        err = {QStringLiteral("Invalid hex CAN ID '%1' at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    bool ok = false;
    const quint64 value = hex.toULongLong(&ok, 16);
    if (!ok || value > kMaxCanId) {
        err = {QStringLiteral("CAN ID '%1' exceeds 29-bit CAN maximum (0x1FFFFFFF) at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    outId = static_cast<uint32_t>(value);
    return true;
}

bool parseHexByteToken(const Token &tok, int &outByte, ParseError &err)
{
    if (tok.type != TokenType::Number && tok.type != TokenType::Identifier) {
        err = {QStringLiteral("Expected hex byte (00..FF), got '%1' at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    const QString hex = stripHexPrefix(tok.text);
    if (!isAllHexDigits(hex)) {
        err = {QStringLiteral("Invalid hex byte '%1' at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }
    if (hex.length() > 2) {
        err = {QStringLiteral("Byte value '%1' out of range (00..FF) at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    bool ok = false;
    const int value = hex.toInt(&ok, 16);
    if (!ok || value < 0 || value > 255) {
        err = {QStringLiteral("Byte value '%1' out of range (00..FF) at position %2")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    outByte = value;
    return true;
}

bool parseTransitionEndpoint(const Token &tok, int &outValue, ParseError &err)
{
    if (tok.type == TokenType::Star) {
        outValue = -1;
        return true;
    }
    return parseHexByteToken(tok, outValue, err);
}

bool parsePayloadSubsequence(const QVector<Token> &tokens,
                             int start,
                             int end,
                             QVector<int> &outPattern,
                             ParseError &err)
{
    for (int k = start; k < end; ++k) {
        const Token &tok = tokens[k];
        if (k > start && isAdjacent(tokens[k - 1], tok)) {
            err = {QStringLiteral("Unexpected adjacent token '%1' after '%2' at position %3")
                       .arg(tok.text, tokens[k - 1].text)
                       .arg(tokens[k - 1].position),
                   tokens[k - 1].position};
            return false;
        }

        if (isPlainWildcardToken(tok)) {
            outPattern.append(-1);
            continue;
        }

        if (tok.type != TokenType::Number && tok.type != TokenType::Identifier) {
            err = {QStringLiteral("Unexpected token '%1' in payload pattern at position %2")
                       .arg(tok.text)
                       .arg(tok.position),
                   tok.position};
            return false;
        }

        const QString hex = stripHexPrefix(tok.text);
        if (!isAllHexDigits(hex)) {
            err = {QStringLiteral("Invalid hex byte '%1' at position %2")
                       .arg(tok.text)
                       .arg(tok.position),
                   tok.position};
            return false;
        }

        if (hex.length() <= 2) {
            bool ok = false;
            const int byteVal = hex.toInt(&ok, 16);
            if (!ok || byteVal < 0 || byteVal > 255) {
                err = {QStringLiteral("Byte value '%1' out of range at position %2")
                           .arg(tok.text)
                           .arg(tok.position),
                       tok.position};
                return false;
            }
            outPattern.append(byteVal);
        } else if (hex.length() % 2 == 0) {
            for (int pos = 0; pos < hex.length(); pos += 2) {
                bool ok = false;
                const int byteVal = hex.mid(pos, 2).toInt(&ok, 16);
                if (!ok || byteVal < 0 || byteVal > 255) {
                    err = {QStringLiteral("Invalid hex byte in '%1' at position %2")
                               .arg(tok.text)
                               .arg(tok.position),
                           tok.position};
                    return false;
                }
                outPattern.append(byteVal);
            }
        } else {
            err = {QStringLiteral("Odd-length hex token '%1' at position %2 "
                                  "(use '0x%1' for a CAN ID or even-length hex bytes for payload)")
                       .arg(tok.text)
                       .arg(tok.position),
                   tok.position};
            return false;
        }
    }

    return true;
}

bool parseByteIndexSpecifier(const Token &tok, int &outIndex, ParseError &err)
{
    if (tok.type == TokenType::Identifier &&
        tok.text.compare(QLatin1String("id"), Qt::CaseInsensitive) == 0) {
        err = {QStringLiteral("Unexpected 'id:' after start of rule at position %1")
                   .arg(tok.position),
               tok.position};
        return false;
    }

    if (tok.type != TokenType::Identifier || tok.text.length() < 2 ||
        (tok.text.at(0) != 'D' && tok.text.at(0) != 'd')) {
        err = {QStringLiteral("Invalid specifier '%1:' at position %2 (expected D1..D64 or D*)")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    const QString suffix = tok.text.mid(1);
    for (const QChar ch : suffix) {
        if (!ch.isDigit()) {
            err = {QStringLiteral("Invalid byte specifier '%1' at position %2 (expected D1..D64 or D*)")
                       .arg(tok.text)
                       .arg(tok.position),
                   tok.position};
            return false;
        }
    }

    bool ok = false;
    const int dNum = suffix.toInt(&ok, 10);
    if (!ok || dNum < 1 || dNum > 64) {
        err = {QStringLiteral("Byte index '%1' out of range at position %2 "
                              "(SavvyLens uses 1-indexed D1..D64)")
                   .arg(tok.text)
                   .arg(tok.position),
               tok.position};
        return false;
    }

    outIndex = dNum - 1;
    return true;
}

bool parseClauses(const QVector<Token> &tokens,
                  int start,
                  int end,
                  QVector<ByteClause> &outClauses,
                  ParseError &err)
{
    int i = start;
    int prevClauseEndPos = -1;

    while (i < end) {
        if (!outClauses.isEmpty() && tokens[i].position <= prevClauseEndPos) {
            err = {QStringLiteral("Expected whitespace before clause '%1' at position %2")
                       .arg(tokens[i].text)
                       .arg(tokens[i].position),
                   tokens[i].position};
            return false;
        }

        bool hasByteTarget = false;
        int byteIndex = -1;

        // Check D*: or invalid D**:
        if (isSingleLetterD(tokens[i]) && i + 2 < end &&
            isAdjacent(tokens[i], tokens[i + 1]) &&
            tokens[i + 2].type == TokenType::Colon) {
            if (tokens[i + 1].type == TokenType::Star) {
                hasByteTarget = true;
                byteIndex = -1;
                i += 3;
            } else if (tokens[i + 1].type == TokenType::StarStar) {
                err = {QStringLiteral("Invalid byte specifier 'D**' at position %1 (use 'D*')")
                           .arg(tokens[i].position),
                       tokens[i].position};
                return false;
            }
        } else if (i + 1 < end && tokens[i + 1].type == TokenType::Colon) {
            if (!parseByteIndexSpecifier(tokens[i], byteIndex, err)) {
                return false;
            }
            hasByteTarget = true;
            i += 2;
        }

        if (i >= end) {
            const int pos = (i > start) ? tokens[i - 1].position : tokens[start].position;
            err = {QStringLiteral("Expected byte value or transition after ':' at position %1")
                       .arg(pos),
                   pos};
            return false;
        }

        // Check for transition: <from> -> <to>
        if (i + 1 < end && tokens[i + 1].type == TokenType::Arrow) {
            int fromVal = -1;
            if (!parseTransitionEndpoint(tokens[i], fromVal, err)) {
                return false;
            }
            const int arrowPos = tokens[i + 1].position;
            i += 2;

            if (i >= end) {
                err = {QStringLiteral("Expected target byte or '*' after '->' at position %1")
                           .arg(arrowPos),
                       arrowPos};
                return false;
            }

            int toVal = -1;
            if (!parseTransitionEndpoint(tokens[i], toVal, err)) {
                return false;
            }
            prevClauseEndPos = tokenEnd(tokens[i]);
            ++i;

            if (i < end && tokens[i].type == TokenType::Arrow) {
                err = {QStringLiteral("Unexpected chained '->' at position %1")
                           .arg(tokens[i].position),
                       tokens[i].position};
                return false;
            }

            ByteClause clause;
            clause.kind = ClauseKind::ByteTransition;
            clause.byteIndex = byteIndex;
            clause.fromValue = fromVal;
            clause.toValue = toVal;
            outClauses.append(clause);
            continue;
        }

        // Otherwise static byte match: requires Dn: or D*:
        if (!hasByteTarget) {
            if (tokens[i].type == TokenType::Arrow) {
                err = {QStringLiteral("Expected source byte or '*' before '->' at position %1")
                           .arg(tokens[i].position),
                       tokens[i].position};
            } else if (tokens[i].type == TokenType::Colon) {
                err = {QStringLiteral("Expected byte specifier before ':' at position %1")
                           .arg(tokens[i].position),
                       tokens[i].position};
            } else {
                err = {QStringLiteral("Expected byte clause (Dn:<hex> or <from>-><to>) at position %1, got '%2'")
                           .arg(tokens[i].position)
                           .arg(tokens[i].text),
                       tokens[i].position};
            }
            return false;
        }

        if (tokens[i].type == TokenType::Star) {
            err = {QStringLiteral("Wildcard '*' requires a transition ('->') at position %1")
                       .arg(tokens[i].position),
                   tokens[i].position};
            return false;
        }

        int byteVal = -1;
        if (!parseHexByteToken(tokens[i], byteVal, err)) {
            return false;
        }
        prevClauseEndPos = tokenEnd(tokens[i]);
        ++i;

        ByteClause clause;
        clause.kind = ClauseKind::StaticByte;
        clause.byteIndex = byteIndex;
        clause.value = byteVal;
        outClauses.append(clause);
    }

    return true;
}

bool rangeHasClauseMarker(const QVector<Token> &tokens, int start, int end) noexcept
{
    for (int k = start; k < end; ++k) {
        if (tokens[k].type == TokenType::Colon || tokens[k].type == TokenType::Arrow) {
            return true;
        }
    }
    return false;
}

bool parseSingleRule(const QVector<Token> &tokens,
                     int rStart,
                     int rEnd,
                     Rule &outRule,
                     ParseError &err)
{
    int i = rStart;

    // Reject any stray parentheses inside a rule
    for (int k = rStart; k < rEnd; ++k) {
        if (tokens[k].type == TokenType::LeftParen ||
            tokens[k].type == TokenType::RightParen) {
            err = {QStringLiteral("Unexpected '%1' at position %2")
                       .arg(tokens[k].text)
                       .arg(tokens[k].position),
                   tokens[k].position};
            return false;
        }
    }

    // Optional leading '!' or '-' negation on individual rule
    if (tokens[i].type == TokenType::Bang || tokens[i].type == TokenType::Minus) {
        const Token &negTok = tokens[i];
        outRule.negated = true;
        ++i;
        if (i >= rEnd) {
            err = {QStringLiteral("Expected rule after '%1' at position %2")
                       .arg(negTok.text)
                       .arg(negTok.position),
                   negTok.position};
            return false;
        }
        if (tokens[i].type == TokenType::Bang || tokens[i].type == TokenType::Minus) {
            err = {QStringLiteral("Duplicate negation operator '%1' at position %2")
                       .arg(tokens[i].text)
                       .arg(tokens[i].position),
                   tokens[i].position};
            return false;
        }
    }

    // Explicit id:<hex> at start of rule
    if (tokens[i].type == TokenType::Identifier &&
        tokens[i].text.compare(QLatin1String("id"), Qt::CaseInsensitive) == 0) {
        if (i + 1 >= rEnd || tokens[i + 1].type != TokenType::Colon) {
            err = {QStringLiteral("Expected ':' after 'id' at position %1")
                       .arg(tokens[i].position),
                   tokens[i].position};
            return false;
        }
        if (i + 2 >= rEnd) {
            err = {QStringLiteral("Expected CAN ID after 'id:' at position %1")
                       .arg(tokens[i + 1].position),
                   tokens[i + 1].position};
            return false;
        }
        uint32_t parsedId = 0;
        if (!parseCanIdToken(tokens[i + 2], parsedId, err)) {
            return false;
        }
        outRule.canId = parsedId;
        const int idEnd = tokenEnd(tokens[i + 2]);
        i += 3;

        if (i >= rEnd) {
            return true;
        }
        if (tokens[i].position <= idEnd) {
            err = {QStringLiteral("Expected whitespace after CAN ID before '%1' at position %2")
                       .arg(tokens[i].text)
                       .arg(tokens[i].position),
                   tokens[i].position};
            return false;
        }

        if (rangeHasClauseMarker(tokens, i, rEnd)) {
            return parseClauses(tokens, i, rEnd, outRule.clauses, err);
        }
        return parsePayloadSubsequence(tokens, i, rEnd, outRule.payloadPattern, err);
    }

    // Structured rule (contains ':' or '->')
    if (rangeHasClauseMarker(tokens, i, rEnd)) {
        const bool isDStarColon =
            isSingleLetterD(tokens[i]) && i + 2 < rEnd &&
            isAdjacent(tokens[i], tokens[i + 1]) &&
            (tokens[i + 1].type == TokenType::Star ||
             tokens[i + 1].type == TokenType::StarStar) &&
            tokens[i + 2].type == TokenType::Colon;

        const bool startsClauseDirectly =
            tokens[i].type == TokenType::Colon ||
            tokens[i].type == TokenType::Arrow ||
            (i + 1 < rEnd && (tokens[i + 1].type == TokenType::Colon ||
                              tokens[i + 1].type == TokenType::Arrow)) ||
            isDStarColon;

        if (!startsClauseDirectly && i + 1 < rEnd) {
            if (isAdjacent(tokens[i], tokens[i + 1])) {
                err = {QStringLiteral("Malformed token '%1%2' at position %3")
                           .arg(tokens[i].text, tokens[i + 1].text)
                           .arg(tokens[i].position),
                       tokens[i].position};
                return false;
            }
            uint32_t parsedId = 0;
            if (!parseCanIdToken(tokens[i], parsedId, err)) {
                return false;
            }
            outRule.canId = parsedId;
            ++i;
        }

        return parseClauses(tokens, i, rEnd, outRule.clauses, err);
    }

    // No ':' and no '->': either standalone 0x... CAN ID, 0x<3+-odd-hex> CAN ID + payload, or plain payload subsequence
    if (rEnd - i == 1 && tokens[i].type == TokenType::Number && hasHexPrefix(tokens[i].text)) {
        uint32_t parsedId = 0;
        if (!parseCanIdToken(tokens[i], parsedId, err)) {
            return false;
        }
        outRule.canId = parsedId;
        return true;
    }

    if (rEnd - i > 1 && tokens[i].type == TokenType::Number && hasHexPrefix(tokens[i].text)) {
        const QString hex = stripHexPrefix(tokens[i].text);
        if (hex.length() >= 3 && (hex.length() % 2 == 1)) {
            if (isAdjacent(tokens[i], tokens[i + 1])) {
                err = {QStringLiteral("Expected whitespace after CAN ID '%1' at position %2")
                           .arg(tokens[i].text)
                           .arg(tokens[i].position),
                       tokens[i].position};
                return false;
            }
            uint32_t parsedId = 0;
            if (!parseCanIdToken(tokens[i], parsedId, err)) {
                return false;
            }
            outRule.canId = parsedId;
            ++i;
        }
    }

    return parsePayloadSubsequence(tokens, i, rEnd, outRule.payloadPattern, err);
}

} // namespace

bool ByteClause::matches(const QByteArray &payload,
                         const QByteArray *previousPayload) const noexcept
{
    if (kind == ClauseKind::StaticByte) {
        if (byteIndex >= 0) {
            return byteIndex < payload.size() &&
                   static_cast<unsigned char>(payload.at(byteIndex)) == value;
        }
        for (int k = 0; k < payload.size(); ++k) {
            if (static_cast<unsigned char>(payload.at(k)) == value) {
                return true;
            }
        }
        return false;
    }

    // ByteTransition
    if (previousPayload == nullptr) {
        return false;
    }

    const auto matchAt = [this, &payload, previousPayload](int k) noexcept -> bool {
        if (k < 0 || k >= previousPayload->size() || k >= payload.size()) {
            return false;
        }
        const int prev = static_cast<unsigned char>(previousPayload->at(k));
        const int curr = static_cast<unsigned char>(payload.at(k));
        const bool prevOk = (fromValue < 0) || (prev == fromValue);
        const bool currOk = (toValue < 0) || (curr == toValue);
        const bool changedOk = (fromValue >= 0 && toValue >= 0) || (prev != curr);
        return prevOk && currOk && changedOk;
    };

    if (byteIndex >= 0) {
        return matchAt(byteIndex);
    }

    const int limit = std::min(previousPayload->size(), payload.size());
    for (int k = 0; k < limit; ++k) {
        if (matchAt(k)) {
            return true;
        }
    }
    return false;
}

bool Rule::matchesFrame(uint32_t frameId,
                        const QByteArray &payload,
                        const QByteArray *previousPayload) const noexcept
{
    if (canId.has_value() && frameId != *canId) {
        return false;
    }

    if (!payloadPattern.isEmpty()) {
        const int patLen = payloadPattern.size();
        const int payloadLen = payload.size();
        if (patLen > payloadLen) {
            return false;
        }

        bool found = false;
        for (int offset = 0; offset <= payloadLen - patLen; ++offset) {
            bool allMatch = true;
            for (int i = 0; i < patLen; ++i) {
                const int expected = payloadPattern.at(i);
                if (expected >= 0 &&
                    static_cast<unsigned char>(payload.at(offset + i)) != expected) {
                    allMatch = false;
                    break;
                }
            }
            if (allMatch) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }

    for (const ByteClause &clause : clauses) {
        if (!clause.matches(payload, previousPayload)) {
            return false;
        }
    }

    return true;
}

bool RuleSet::matches(uint32_t frameId,
                      const QByteArray &payload,
                      const QByteArray *previousPayload) const noexcept
{
    if (rules.isEmpty()) {
        return !queryNegated;
    }

    bool hasInclude = false;
    bool matchedInclude = false;
    bool matchedExclude = false;

    for (const Rule &rule : rules) {
        if (rule.negated) {
            if (!matchedExclude && rule.matchesFrame(frameId, payload, previousPayload)) {
                matchedExclude = true;
            }
        } else {
            hasInclude = true;
            if (!matchedInclude && rule.matchesFrame(frameId, payload, previousPayload)) {
                matchedInclude = true;
            }
        }
    }

    const bool matched = hasInclude ? (matchedInclude && !matchedExclude) : !matchedExclude;
    return queryNegated ? !matched : matched;
}

ParseResult parseRules(const QString &input)
{
    ParseResult result;
    Lexer lexer(input);
    QVector<Token> tokens = lexer.tokenizeAll();

    if (lexer.hasError()) {
        result.error = {lexer.errorMessage(), lexer.errorPosition()};
        return result;
    }

    if (!tokens.isEmpty() && tokens.last().type == TokenType::EndOfInput) {
        tokens.removeLast();
    }

    int start = 0;
    int end = tokens.size();
    while (start < end && tokens[start].type == TokenType::Newline) {
        ++start;
    }
    while (end > start && tokens[end - 1].type == TokenType::Newline) {
        --end;
    }

    if (start >= end) {
        result.ok = true;
        return result;
    }

    // Optional whole-query negation wrapper: !(...) or -(...)
    if (end - start >= 2 &&
        (tokens[start].type == TokenType::Bang || tokens[start].type == TokenType::Minus) &&
        tokens[start + 1].type == TokenType::LeftParen) {
        if (tokens[end - 1].type != TokenType::RightParen) {
            result.error = {QStringLiteral("Unterminated '(' at position %1")
                                .arg(tokens[start + 1].position),
                            tokens[start + 1].position};
            return result;
        }
        int depth = 0;
        for (int k = start + 1; k < end; ++k) {
            if (tokens[k].type == TokenType::LeftParen) {
                ++depth;
            } else if (tokens[k].type == TokenType::RightParen) {
                --depth;
                if (depth == 0 && k != end - 1) {
                    result.error = {QStringLiteral("Unexpected token after ')' at position %1")
                                        .arg(tokens[k + 1].position),
                                    tokens[k + 1].position};
                    return result;
                }
            }
        }
        if (depth != 0) {
            result.error = {QStringLiteral("Unbalanced parentheses at position %1")
                                .arg(tokens[start + 1].position),
                            tokens[start + 1].position};
            return result;
        }

        result.ruleSet.queryNegated = true;
        start += 2;
        --end;

        while (start < end && tokens[start].type == TokenType::Newline) {
            ++start;
        }
        while (end > start && tokens[end - 1].type == TokenType::Newline) {
            --end;
        }
        if (start >= end) {
            result.error = {QStringLiteral("Empty negated query at position %1")
                                .arg(tokens[start - 1].position),
                            tokens[start - 1].position};
            return result;
        }
    }

    // Split into rules separated by Comma, Semicolon, or Newline
    int i = start;
    while (i < end) {
        while (i < end && tokens[i].type == TokenType::Newline) {
            ++i;
        }
        if (i >= end) {
            break;
        }

        if (tokens[i].type == TokenType::Comma || tokens[i].type == TokenType::Semicolon) {
            result.error = {QStringLiteral("Empty rule before '%1' at position %2")
                                .arg(tokens[i].text)
                                .arg(tokens[i].position),
                            tokens[i].position};
            return result;
        }

        const int rStart = i;
        while (i < end &&
               tokens[i].type != TokenType::Comma &&
               tokens[i].type != TokenType::Semicolon &&
               tokens[i].type != TokenType::Newline) {
            ++i;
        }
        const int rEnd = i;

        Rule rule;
        if (!parseSingleRule(tokens, rStart, rEnd, rule, result.error)) {
            return result;
        }
        result.ruleSet.rules.append(rule);

        if (i < end &&
            (tokens[i].type == TokenType::Comma || tokens[i].type == TokenType::Semicolon)) {
            const Token &sepTok = tokens[i];
            ++i;
            while (i < end && tokens[i].type == TokenType::Newline) {
                ++i;
            }
            if (i >= end) {
                result.error = {QStringLiteral("Empty rule after '%1' at position %2")
                                    .arg(sepTok.text)
                                    .arg(sepTok.position),
                                sepTok.position};
                return result;
            }
        }
    }

    result.ok = true;
    return result;
}

} // namespace CanQuery
