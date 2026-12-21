#ifndef KIKI_ACHIEVEMENT_JSON_H
#define KIKI_ACHIEVEMENT_JSON_H

#include <set>
#include <string>

// Strict syntax gate for the operator-authored library. Existing IC helpers
// extract raw values after this gate, preserving Unicode text and JSON escapes.
// Member names are plain ASCII (no escapes); duplicate members are rejected.
class AchievementJsonSyntax {
public:
    explicit AchievementJsonSyntax(const std::string &text) : text_(text) {}
    bool valid() { return value(0) && (ws(), pos_ == text_.size()); }
private:
    const std::string &text_;
    size_t pos_ = 0;
    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
    void ws() { while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') ++pos_; }
    bool take(char c) { if (peek() != c) return false; ++pos_; return true; }
    bool digit() const { return peek() >= '0' && peek() <= '9'; }
    bool string(bool key = false) {
        if (!take('"')) return false;
        while (pos_ < text_.size()) {
            unsigned char c = text_[pos_++];
            if (c == '"') return true;
            if (c < 32 || (key && c >= 128)) return false;
            if (c != '\\') continue;
            if (key || pos_ == text_.size()) return false;
            c = text_[pos_++];
            if (c == 'u') {
                for (int n = 0; n < 4; ++n) {
                    const char h = peek();
                    if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'))) return false;
                    ++pos_;
                }
            } else if (std::string("\"\\/bfnrt").find(c) == std::string::npos) return false;
        }
        return false;
    }
    bool value(unsigned depth) {
        if (depth > 32) return false;
        ws();
        if (peek() == '"') return string();
        if (take('{')) {
            std::set<std::string> keys;
            ws();
            if (take('}')) return true;
            do {
                ws();
                const size_t start = pos_;
                if (!string(true) || !keys.insert(text_.substr(start, pos_ - start)).second) return false;
                ws();
                if (!take(':') || !value(depth + 1)) return false;
                ws();
                if (take('}')) return true;
            } while (take(','));
            return false;
        }
        if (take('[')) {
            ws();
            if (take(']')) return true;
            do { if (!value(depth + 1)) return false; ws(); if (take(']')) return true; } while (take(','));
            return false;
        }
        for (const char *literal : {"true", "false", "null"}) {
            const std::string word(literal);
            if (text_.compare(pos_, word.size(), word) == 0) { pos_ += word.size(); return true; }
        }
        take('-');
        if (!take('0')) { if (!digit()) return false; while (digit()) ++pos_; }
        if (take('.')) { if (!digit()) return false; while (digit()) ++pos_; }
        if (take('e') || take('E')) { if (!take('+')) take('-'); if (!digit()) return false; while (digit()) ++pos_; }
        return true;
    }
};

#endif
