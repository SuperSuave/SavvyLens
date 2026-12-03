#ifndef CANQUERYRULE_H
#define CANQUERYRULE_H

// Qt headers
#include <QByteArray>
#include <QString>
#include <QVector>

// C++ standard-library headers
#include <cstdint>
#include <optional>

namespace CanQuery {

enum class ClauseKind {
    StaticByte,     // Dn:<hex> or D*:<hex>
    ByteTransition  // [Dn:]<from>-><to> (0..255 or -1 for '*')
};

struct ByteClause {
    ClauseKind kind = ClauseKind::StaticByte;
    int byteIndex = -1; // 0..63 for 1-indexed D1..D64; -1 for D* or omitted Dn: (any byte)
    int value = -1;     // StaticByte: 0..255
    int fromValue = -1; // ByteTransition: 0..255, or -1 for '*'
    int toValue = -1;   // ByteTransition: 0..255, or -1 for '*'

    bool matches(const QByteArray &payload,
                 const QByteArray *previousPayload = nullptr) const noexcept;
};

struct Rule {
    bool negated = false;
    std::optional<uint32_t> canId; // std::nullopt = all IDs; 0x000 is valid (0u)
    QVector<int> payloadPattern;   // Plain subsequence bytes (0..255, or -1 for wildcard)
    QVector<ByteClause> clauses;   // Space-separated AND clauses on the same frame

    bool hasCanId() const noexcept { return canId.has_value(); }
    bool isPayloadSubsequence() const noexcept { return !payloadPattern.isEmpty(); }
    bool hasClauses() const noexcept { return !clauses.isEmpty(); }

    // Evaluates positive match conditions (ignoring `negated`) against a frame.
    bool matchesFrame(uint32_t frameId,
                      const QByteArray &payload,
                      const QByteArray *previousPayload = nullptr) const noexcept;
};

struct ParseError {
    QString message;
    int position = -1;
};

struct RuleSet {
    bool queryNegated = false;
    QVector<Rule> rules;

    bool isEmpty() const noexcept { return rules.isEmpty(); }

    bool matches(uint32_t frameId,
                 const QByteArray &payload,
                 const QByteArray *previousPayload = nullptr) const noexcept;
};

struct ParseResult {
    bool ok = false;
    RuleSet ruleSet;
    ParseError error;

    explicit constexpr operator bool() const noexcept { return ok; }
};

ParseResult parseRules(const QString &input);

} // namespace CanQuery

#endif // CANQUERYRULE_H
