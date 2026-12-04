// Menu languages. English is what the trainer is written in; every other language is a text file
// shvi\lang\<code>.txt, one "English<TAB>translation" a line (UTF-8, # starts a comment). A line whose English
// holds %s or %d is a pattern: "Got the %s" <TAB> "Tu as reçu : %s" also turns "Got the Duke 1922" into
// "Tu as reçu : Duke 1922". Arabic lines are shaped and put in visual order for the overlay (arabic_shape.hpp).
#pragma once
#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "arabic_shape.hpp"

namespace trainer::lang {

struct Language {
    const char* code;
    const char* name;  // in its own language
};
inline const std::vector<Language>& Languages() {
    static const std::vector<Language> k = {
        {"en", "English"},
        {"fr", "Fran\xC3\xA7" "ais"},
        {"es", "Espa\xC3\xB1ol"},
        {"pt", "Portugu\xC3\xAAs"},
        {"zh", "\xE4\xB8\xAD\xE6\x96\x87"},
        {"ar", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9"},
    };
    return k;
}

class Table {
public:
    // Loads a file; false (and an empty table) when it cannot be read.
    bool Load(const std::string& path) {
        exact_.clear();
        patterns_.clear();
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        std::string all;
        char buf[4096];
        for (std::size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) all.append(buf, n);
        std::fclose(f);
        Parse(all);
        return true;
    }
    void Parse(const std::string& text) {
        std::size_t at = 0;
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) at = 3;  // BOM
        while (at < text.size()) {
            std::size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const std::size_t tab = line.find('\t');
            if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
            Add(Unescape(line.substr(0, tab)), Unescape(line.substr(tab + 1)));
        }
    }
    void Add(const std::string& en, const std::string& tr) {
        if (en.find("%s") != std::string::npos || en.find("%d") != std::string::npos)
            patterns_.push_back({en, tr});
        else
            exact_[en] = tr;
    }
    std::size_t Size() const { return exact_.size() + patterns_.size(); }

    // The translation, or the text itself when the table does not know it.
    // The parts a pattern takes are translated too ("%s: on" with "Invincible: on"), two levels deep.
    std::string Translate(const std::string& s, int depth = 0) const {
        auto it = exact_.find(s);
        if (it != exact_.end()) return it->second;
        if (depth < 2)
            for (const auto& p : patterns_) {
                std::vector<std::string> parts;
                if (Match(p.first, s, parts)) {
                    for (std::string& part : parts) part = Translate(part, depth + 1);
                    return Fill(p.second, parts);
                }
            }
        return s;
    }

private:
    static std::string Unescape(const std::string& s) {
        std::string out;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                const char c = s[++i];
                out.push_back(c == 'n' ? '\n' : c == 't' ? '\t' : c);
            } else {
                out.push_back(s[i]);
            }
        }
        return out;
    }
    // pattern "Got the %s" against "Got the Duke 1922": parts = {"Duke 1922"}
    static bool Match(const std::string& pat, const std::string& s, std::vector<std::string>& parts) {
        return MatchAt(pat, 0, s, 0, parts);
    }
    static bool MatchAt(const std::string& pat, std::size_t pi, const std::string& s, std::size_t si, std::vector<std::string>& parts) {
        while (pi < pat.size()) {
            if (pat[pi] == '%' && pi + 1 < pat.size() && (pat[pi + 1] == 's' || pat[pi + 1] == 'd')) {
                const bool digits = pat[pi + 1] == 'd';
                // shortest first, so a later literal decides where it ends
                for (std::size_t len = 1; si + len <= s.size(); ++len) {
                    const char c = s[si + len - 1];
                    if (digits && !((c >= '0' && c <= '9') || (len == 1 && c == '-'))) break;
                    parts.push_back(s.substr(si, len));
                    if (MatchAt(pat, pi + 2, s, si + len, parts)) return true;
                    parts.pop_back();
                }
                return false;
            }
            if (si >= s.size() || pat[pi] != s[si]) return false;
            ++pi;
            ++si;
        }
        return si == s.size();
    }
    static std::string Fill(const std::string& tr, const std::vector<std::string>& parts) {
        std::string out;
        std::size_t k = 0;
        for (std::size_t i = 0; i < tr.size(); ++i) {
            if (tr[i] == '%' && i + 1 < tr.size() && (tr[i + 1] == 's' || tr[i + 1] == 'd')) {
                if (k < parts.size()) out += parts[k++];
                ++i;
            } else {
                out.push_back(tr[i]);
            }
        }
        return out;
    }

    std::unordered_map<std::string, std::string> exact_;
    std::vector<std::pair<std::string, std::string>> patterns_;
};

// The menu's translator for a language: table lookup, then Arabic shaping. Memoised: the menu asks for the
// same texts every rebuild.
inline std::function<std::string(const std::string&)> MakeTranslator(Table table, bool rtl) {
    auto cache = std::make_shared<std::unordered_map<std::string, std::string>>();
    auto t = std::make_shared<Table>(std::move(table));
    return [t, cache, rtl](const std::string& s) -> std::string {
        auto it = cache->find(s);
        if (it != cache->end()) return it->second;
        std::string out = t->Translate(s);
        if (rtl) out = arabic::Shape(out);
        if (cache->size() < 20000) cache->emplace(s, out);
        return out;
    };
}

// Records every text the menu asks for (to list what a translation file has to cover).
inline std::function<std::string(const std::string&)> MakeRecorder(std::shared_ptr<std::set<std::string>> seen) {
    return [seen](const std::string& s) {
        seen->insert(s);
        return s;
    };
}

}  // namespace trainer::lang
