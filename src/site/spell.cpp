// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/spell.h"

#include <gio/gio.h>
#include <glib.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "site/model.h"

namespace wm::spell {

namespace {

std::u32string toU32(const std::string& s) {
    std::u32string out;
    for (const char* p = s.c_str(); *p; p = g_utf8_next_char(p)) out += (char32_t)g_utf8_get_char(p);
    return out;
}

std::string toUtf8(const std::u32string& s, size_t a = 0, size_t b = std::u32string::npos) {
    std::string out;
    char buf[8];
    b = std::min(b, s.size());
    for (size_t i = a; i < b; i++) out.append(buf, g_unichar_to_utf8((gunichar)s[i], buf));
    return out;
}

long charLen(const std::string& s) { return g_utf8_strlen(s.c_str(), (gssize)s.size()); }

bool pyIsSpace(gunichar c) {
    return g_unichar_isspace(c) || c == 0x1c || c == 0x1d || c == 0x1e || c == 0x1f || c == 0x85;
}
bool isWordChar(gunichar c) { return g_unichar_isalnum(c) || c == '_'; }                        // \w
bool isLetter(gunichar c) { return g_unichar_isalnum(c) && g_unichar_type(c) != G_UNICODE_DECIMAL_NUMBER; }  // [^\W\d_]
bool isDigitChar(gunichar c) {                                                                   // str.isdigit()
    return g_unichar_isdigit(c) || (g_unichar_type(c) == G_UNICODE_OTHER_NUMBER && g_unichar_digit_value(c) >= 0);
}

// ---------------------------------------------------------------- the ispell "pipe" checkers
class Pipe : public Backend {
public:
    explicit Pipe(const std::vector<std::string>& cmd) {
        std::vector<const char*> argv;
        for (auto& a : cmd) argv.push_back(a.c_str());
        argv.push_back(nullptr);
        GError* err = nullptr;
        proc_ = g_subprocess_newv(argv.data(),
                                  (GSubprocessFlags)(G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                                     G_SUBPROCESS_FLAGS_STDERR_SILENCE),
                                  &err);
        if (!proc_) {
            std::string m = err ? err->message : "can't start";
            if (err) g_error_free(err);
            throw std::runtime_error(m);
        }
        in_ = g_subprocess_get_stdin_pipe(proc_);
        out_ = g_data_input_stream_new(g_subprocess_get_stdout_pipe(proc_));
        g_data_input_stream_set_newline_type(out_, G_DATA_STREAM_NEWLINE_TYPE_LF);
        std::string banner;
        if (!readLine(banner) || banner.rfind("@(#)", 0) != 0) {
            close();
            std::string joined;
            for (auto& a : cmd) joined += (joined.empty() ? "" : " ") + a;
            throw std::runtime_error("not an ispell-style checker: " + joined);
        }
    }
    ~Pipe() override {
        close();
        if (out_) g_object_unref(out_);
        if (proc_) g_object_unref(proc_);
    }

    std::map<std::string, Answer> ask(const std::vector<std::string>& words) override {
        std::map<std::string, Answer> out;
        for (size_t i = 0; i < words.size(); i += 100) {
            size_t end = std::min(words.size(), i + 100);
            // one word per line; "^" stops a word being read as a command
            std::string chunk;
            for (size_t k = i; k < end; k++) chunk += "^" + words[k] + "\n";
            GError* err = nullptr;
            if (!g_output_stream_write_all(in_, chunk.data(), chunk.size(), nullptr, nullptr, &err) ||
                !g_output_stream_flush(in_, nullptr, &err)) {
                if (err) g_error_free(err);
                throw std::runtime_error("spell checker stopped");
            }
            for (size_t k = i; k < end; k++) {
                Answer bad;
                while (true) {
                    std::string line;
                    if (!readLine(line)) throw std::runtime_error("spell checker stopped");
                    if (line.empty()) break;
                    if (line[0] == '&') {
                        std::vector<std::string> sugg;
                        size_t colon = line.find(':');
                        if (colon != std::string::npos) {
                            std::string rest = line.substr(colon + 1);
                            size_t a = 0;
                            while (true) {
                                size_t b = rest.find(',', a);
                                sugg.push_back(model::pyStrip(rest.substr(a, b == std::string::npos ? std::string::npos : b - a)));
                                if (b == std::string::npos) break;
                                a = b + 1;
                            }
                        }
                        bad = sugg;
                    } else if (line[0] == '#') {
                        bad = std::vector<std::string>();
                    }
                }
                out[words[k]] = bad;
            }
        }
        return out;
    }

    void close() override {
        if (proc_ && !closed_) g_subprocess_force_exit(proc_);
        closed_ = true;
    }

private:
    GSubprocess* proc_ = nullptr;
    GOutputStream* in_ = nullptr;
    GDataInputStream* out_ = nullptr;
    bool closed_ = false;

    bool readLine(std::string& line) {
        if (closed_) return false;
        gsize n = 0;
        GError* err = nullptr;
        char* s = g_data_input_stream_read_line(out_, &n, nullptr, &err);
        if (err) g_error_free(err);
        if (!s) return false;  // end of output: the checker stopped
        line.assign(s, n);
        g_free(s);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    }
};

// ---------------------------------------------------------------- the plain word list
class WordList : public Backend {
public:
    explicit WordList(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("can't read " + path);
        std::string line;
        while (std::getline(f, line)) {
            // errors="ignore": drop bytes that aren't UTF-8
            if (!g_utf8_validate(line.c_str(), (gssize)line.size(), nullptr)) {
                std::string ok;
                const char* p = line.c_str();
                const char* end = p + line.size();
                while (p < end) {
                    const char* bad;
                    if (g_utf8_validate(p, end - p, &bad)) {
                        ok.append(p, end - p);
                        break;
                    }
                    ok.append(p, bad - p);
                    p = bad + 1;
                }
                line = ok;
            }
            std::string w = model::pyStrip(line);
            if (w.empty()) continue;
            words_.insert(model::pyLower(w));
        }
        for (auto& w : words_) byFirst_[std::string(w.c_str(), g_utf8_next_char(w.c_str()) - w.c_str())].push_back(w);
    }

    std::map<std::string, Answer> ask(const std::vector<std::string>& words) override {
        std::map<std::string, Answer> out;
        for (auto& w : words) {
            std::string lw = model::pyLower(w);
            for (size_t p; (p = lw.find("\xe2\x80\x99")) != std::string::npos;) lw.replace(p, 3, "'");
            bool ok = words_.count(lw) ||
                      (lw.size() >= 2 && lw.compare(lw.size() - 2, 2, "'s") == 0 && words_.count(lw.substr(0, lw.size() - 2)));
            if (ok) {
                out[w] = std::nullopt;
            } else {
                std::string first = lw.empty() ? "" : std::string(lw.c_str(), g_utf8_next_char(lw.c_str()) - lw.c_str());
                auto it = byFirst_.find(first);
                out[w] = it == byFirst_.end() ? std::vector<std::string>() : closeMatches(lw, it->second, 6, 0.7);
            }
        }
        return out;
    }

private:
    std::unordered_set<std::string> words_;
    std::unordered_map<std::string, std::vector<std::string>> byFirst_;
};

// ---------------------------------------------------------------- difflib.SequenceMatcher (no junk)
struct Matcher {
    std::u32string a, b;
    std::unordered_map<char32_t, std::vector<int>> b2j;

    void setB(const std::u32string& s) {
        b = s;
        b2j.clear();
        for (int j = 0; j < (int)b.size(); j++) b2j[b[j]].push_back(j);
        // autojunk only applies to sequences of 200+ items; words are never that long
    }

    void longest(int alo, int ahi, int blo, int bhi, int& besti, int& bestj, int& bestsize) const {
        besti = alo;
        bestj = blo;
        bestsize = 0;
        std::unordered_map<int, int> j2len, newj2len;
        for (int i = alo; i < ahi; i++) {
            newj2len.clear();
            auto it = b2j.find(a[i]);
            if (it != b2j.end()) {
                for (int j : it->second) {
                    if (j < blo) continue;
                    if (j >= bhi) break;
                    auto prev = j2len.find(j - 1);
                    int k = (prev == j2len.end() ? 0 : prev->second) + 1;
                    newj2len[j] = k;
                    if (k > bestsize) {
                        besti = i - k + 1;
                        bestj = j - k + 1;
                        bestsize = k;
                    }
                }
            }
            std::swap(j2len, newj2len);
        }
        while (besti > alo && bestj > blo && a[besti - 1] == b[bestj - 1]) {
            besti--;
            bestj--;
            bestsize++;
        }
        while (besti + bestsize < ahi && bestj + bestsize < bhi && a[besti + bestsize] == b[bestj + bestsize]) bestsize++;
    }

    int matches(int alo, int ahi, int blo, int bhi) const {
        int i, j, k;
        longest(alo, ahi, blo, bhi, i, j, k);
        if (!k) return 0;
        int total = k;
        if (alo < i && blo < j) total += matches(alo, i, blo, j);
        if (i + k < ahi && j + k < bhi) total += matches(i + k, ahi, j + k, bhi);
        return total;
    }

    double ratio() const {
        size_t len = a.size() + b.size();
        return len ? 2.0 * matches(0, (int)a.size(), 0, (int)b.size()) / len : 1.0;
    }
    double quickRatio() const {
        std::unordered_map<char32_t, int> avail;
        for (auto c : b) avail[c]++;
        int m = 0;
        for (auto c : a)
            if (avail[c]-- > 0) m++;
        size_t len = a.size() + b.size();
        return len ? 2.0 * m / len : 1.0;
    }
    double realQuickRatio() const {
        size_t la = a.size(), lb = b.size();
        return la + lb ? 2.0 * std::min(la, lb) / (la + lb) : 1.0;
    }
};

}  // namespace

std::vector<std::string> closeMatches(const std::string& word, const std::vector<std::string>& possibilities, int n,
                                      double cutoff) {
    Matcher s;
    s.setB(toU32(word));
    std::vector<std::pair<double, std::u32string>> result;
    for (auto& x : possibilities) {
        s.a = toU32(x);
        if (s.realQuickRatio() >= cutoff && s.quickRatio() >= cutoff) {
            double r = s.ratio();
            if (r >= cutoff) result.push_back({r, s.a});
        }
    }
    // heapq.nlargest(n, (score, x)): best score first, then the larger string
    std::sort(result.begin(), result.end(), [](const auto& p, const auto& q) {
        if (p.first != q.first) return p.first > q.first;
        return p.second > q.second;
    });
    std::vector<std::string> out;
    for (int i = 0; i < n && i < (int)result.size(); i++) out.push_back(toUtf8(result[i].second));
    return out;
}

std::string localeLang() {
    for (const char* var : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* e = g_getenv(var);
        std::string v = e ? e : "";
        size_t k = 0;
        while (k < v.size() && k < 3 && v[k] >= 'a' && v[k] <= 'z') k++;
        if (k >= 2 && v != "C" && v != "POSIX") {
            std::string m = v.substr(0, k);
            if (k + 3 <= v.size() && v[k] == '_' && g_ascii_isupper(v[k + 1]) && g_ascii_isupper(v[k + 2]))
                m += v.substr(k, 3);
            return m;
        }
    }
    return "en_US";
}

Speller::Speller(const std::string& configDir, const std::string& lang)
    : lang_(lang.empty() ? localeLang() : lang), ownPath_(configDir + "/words.txt") {
    std::ifstream f(ownPath_, std::ios::binary);
    std::string line;
    while (f && std::getline(f, line)) {
        std::string w = model::pyStrip(line);
        if (!w.empty()) own_.insert(w);
    }
    start();
}

Speller::~Speller() {
    if (backend_) backend_->close();
}

void Speller::start() {
    std::vector<std::vector<std::string>> tries;
    for (const char* prog : {"enchant-2", "hunspell", "aspell"}) {
        gchar* found = g_find_program_in_path(prog);
        if (!found) continue;
        g_free(found);
        std::string flag = std::string(prog) == "aspell" ? "-l" : "-d";
        tries.push_back({prog, "-a", flag, lang_});
        tries.push_back({prog, "-a"});
    }
    for (auto& cmd : tries) {
        try {
            backend_ = std::make_unique<Pipe>(cmd);
            // make sure it can actually check (no dictionary => everything comes back wrong)
            auto r = backend_->ask({"the", "house"});
            if (r.size() == 2 && !r["the"] && !r["house"]) {
                name_ = cmd[0];
                return;
            }
            backend_->close();
        } catch (const std::exception&) {
        }
        backend_.reset();
    }
    for (const char* path : {"/usr/share/dict/words", "/usr/share/dict/american-english", "/usr/share/dict/british-english"}) {
        if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
            try {
                backend_ = std::make_unique<WordList>(path);
                name_ = "word list";
                return;
            } catch (const std::exception&) {
            }
        }
    }
}

bool Speller::known(const std::string& w) const {
    return own_.count(w) || own_.count(model::pyLower(w)) || ignored_.count(w) || charLen(w) < 2;
}

std::set<std::string> Speller::misspelled(const std::vector<std::string>& words) {
    std::set<std::string> out;
    if (!backend_) return out;
    std::set<std::string> todoSet;
    for (auto& w : words)
        if (!cache_.count(w) && !known(w)) todoSet.insert(w);
    if (!todoSet.empty()) {
        try {
            auto r = backend_->ask(std::vector<std::string>(todoSet.begin(), todoSet.end()));
            for (auto& kv : r) cache_[kv.first] = kv.second;
        } catch (const std::exception&) {
            backend_->close();
            backend_.reset();
            return out;
        }
    }
    for (auto& w : words) {
        if (known(w)) continue;
        auto it = cache_.find(w);
        if (it != cache_.end() && it->second) out.insert(w);
    }
    return out;
}

std::vector<std::string> Speller::suggest(const std::string& word) {
    misspelled({word});
    auto it = cache_.find(word);
    std::vector<std::string> out;
    if (it != cache_.end() && it->second) out = *it->second;
    if (out.size() > 8) out.resize(8);
    return out;
}

void Speller::add(const std::string& word) {
    own_.insert(word);
    gchar* dir = g_path_get_dirname(ownPath_.c_str());
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    std::string text;
    for (auto& w : own_) text += (text.empty() ? "" : "\n") + w;  // std::set of UTF-8 sorts like sorted()
    text += "\n";
    g_file_set_contents(ownPath_.c_str(), text.c_str(), (gssize)text.size(), nullptr);
}

// ---------------------------------------------------------------- finding the words in a text
static bool isAddress(const std::u32string& c) {
    auto lowerAscii = [](char32_t ch) { return ch < 128 ? (char32_t)g_ascii_tolower((char)ch) : ch; };
    std::u32string low;
    for (auto ch : c) low += lowerAscii(ch);
    if (low.find(U"://") != std::u32string::npos || low.compare(0, 4, U"www.") == 0 || low.find(U'@') != std::u32string::npos)
        return true;
    static const std::u32string tlds[] = {U"com", U"org", U"net", U"html", U"htm", U"edu", U"gov", U"io", U"uk"};
    for (size_t p = 0; p < low.size(); p++) {
        if (low[p] != U'.') continue;
        for (auto& t : tlds) {
            if (low.compare(p + 1, t.size(), t) != 0) continue;
            size_t after = p + 1 + t.size();
            if (after >= low.size() || !isWordChar((gunichar)c[after])) return true;
        }
    }
    return false;
}

std::vector<Word> wordsIn(const std::string& text) {
    std::vector<Word> out;
    std::u32string t = toU32(text);
    size_t i = 0;
    while (i < t.size()) {
        if (pyIsSpace((gunichar)t[i])) {
            i++;
            continue;
        }
        size_t cs = i;
        while (i < t.size() && !pyIsSpace((gunichar)t[i])) i++;
        std::u32string c = t.substr(cs, i - cs);
        if (isAddress(c)) continue;
        size_t k = 0;
        while (k < c.size()) {
            if (!isLetter((gunichar)c[k])) {
                k++;
                continue;
            }
            size_t ms = k;
            while (k < c.size() && isLetter((gunichar)c[k])) k++;
            while (k + 1 < c.size() && (c[k] == U'\'' || c[k] == U'’') && isLetter((gunichar)c[k + 1])) {
                k++;
                while (k < c.size() && isLetter((gunichar)c[k])) k++;
            }
            size_t me = k;
            if ((ms > 0 && isDigitChar((gunichar)c[ms - 1])) || (me < c.size() && isDigitChar((gunichar)c[me])))
                continue;  // 2nd, 90s, mp3
            out.push_back({toUtf8(c, ms, me), (long)(cs + ms), (long)(cs + me)});
        }
    }
    return out;
}

}  // namespace wm::spell
