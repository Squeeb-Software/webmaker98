// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Spell checking for the text boxes.
//
// Uses whichever checker the computer has, in this order: enchant-2, hunspell or aspell (all speak
// the old ispell "pipe" language), and falls back to the plain word list in /usr/share/dict.
// Words the person adds go in ~/.config/webmaker98/words.txt.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace wm::spell {

using Answer = std::optional<std::vector<std::string>>;  // nullopt: spelled fine

class Backend {
public:
    virtual ~Backend() = default;
    // {word: nullopt if fine, else suggestions}; throws std::runtime_error if the checker stops
    virtual std::map<std::string, Answer> ask(const std::vector<std::string>& words) = 0;
    virtual void close() {}
};

class Speller {
public:
    explicit Speller(const std::string& configDir, const std::string& lang = "");
    ~Speller();
    bool available() const { return backend_ != nullptr; }
    const std::string& name() const { return name_; }
    const std::string& lang() const { return lang_; }
    std::set<std::string> misspelled(const std::vector<std::string>& words);
    std::vector<std::string> suggest(const std::string& word);
    void add(const std::string& word);
    void ignore(const std::string& word) { ignored_.insert(word); }

private:
    std::string lang_, ownPath_, name_ = "none";
    std::set<std::string> own_, ignored_;
    std::map<std::string, Answer> cache_;
    std::unique_ptr<Backend> backend_;
    void start();
    bool known(const std::string& w) const;
};

struct Word {
    std::string word;
    long start, end;  // in characters (code points) from the start of the text
};
std::vector<Word> wordsIn(const std::string& text);

// difflib.get_close_matches, for the word-list checker (exposed for tests)
std::vector<std::string> closeMatches(const std::string& word, const std::vector<std::string>& possibilities, int n,
                                      double cutoff);
std::string localeLang();

}  // namespace wm::spell
