// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Text boxes for the editor: red-underline spell checking and the B / I / U / Link formatted-text box.
#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <vector>

#include "core/json.h"

namespace wm::gui {

class App;

// Typing undo for a GtkTextView (GTK 3 has none): snapshots of the text and its formatting.
class TextUndo {
public:
    struct State {
        std::string text;
        std::string runs;  // serialised formatting
        int cursor;
    };
    void reset(const State& s);
    void changed(const State& s, bool typing);  // after an edit
    bool undo(State& out);
    bool redo(State& out);

private:
    std::vector<State> done_, undone_;
    State cur_;
    double last_ = 0;
    bool have_ = false;
};

// Underlines misspelt words in a text view in red; right-click one for suggestions.
class SpellCheck {
public:
    SpellCheck(App* app, GtkWidget* textView, std::function<void()> onChange = nullptr);
    ~SpellCheck();
    void schedule(int delay = 400);
    void check();
    bool alive() const { return view_ != nullptr; }
    GtkWidget* view() const { return view_; }

private:
    App* app_;
    GtkWidget* view_;
    std::function<void()> onChange_;
    guint job_ = 0;
    bool menu(GdkEventButton* e);
    void replace(int a, int b, const std::string& word);
};

class RichBox {
public:
    RichBox(App* app, GtkWidget* parentBox, Json target, bool big = false);
    ~RichBox();
    bool alive() const { return view_ != nullptr; }
    void load();
    void commit();
    Json target;
    bool big;
    GtkWidget* view() const { return view_; }
    GtkTextBuffer* buffer() const { return buf_; }
    std::function<void()> onEdit;
    std::string plainText() const;

private:
    App* app_;
    GtkWidget* view_ = nullptr;
    GtkTextBuffer* buf_ = nullptr;
    SpellCheck* spell_ = nullptr;
    TextUndo undo_;
    bool quiet_ = false;
    GtkTextTag* linkTag(const std::string& url);
    Json runs() const;
    void refresh();
    void changed(bool typing = false);
    bool selection(GtkTextIter& s, GtkTextIter& e);
    void toggle(const char* tag);
    void link();
    void plain();
    void undoRedo(bool redo);
    TextUndo::State state() const;
    void apply(const TextUndo::State& s);
    bool onKey(GdkEventKey* e);
};

}  // namespace wm::gui
