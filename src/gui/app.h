// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// WebMaker 98 - the drag-and-drop editor window (GTK 3).
#pragma once

#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <stdexcept>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "core/json.h"
#include "core/raster.h"
#include "site/model.h"
#include "site/spell.h"

// G_CALLBACK, but happy with lambdas that contain commas
#define WMCB(...) ((GCallback)(__VA_ARGS__))

namespace wm::gui {

extern const char* const APP;
extern const char* const EXT;
constexpr const char* GRAY = "#c0c0c0";
constexpr const char* DARK = "#808080";
constexpr const char* DARKER = "#404040";
constexpr const char* WHITE = "#ffffff";
constexpr const char* NAVY = "#000080";
constexpr int PAD = 40;  // gap around the page on the canvas
constexpr int GRID = 8;
constexpr int HANDLE = 7;
extern const std::vector<double> ZOOMS;
std::string configDir();
std::string cacheDir();

// ---- small helpers shared by the GUI files
inline std::string S(const Json& v) { return v.isString() ? v.asString() : v.toStr(); }  // str()
GdkPixbuf* toPixbuf(const Image& im);  // new reference
cairo_surface_t* toSurface(const Image& im);  // new reference (premultiplied ARGB32)
GtkWidget* titleBar(const std::string& text);
GtkWidget* bevelButton(const std::string& text, std::function<void()> cb, const std::string& tip = "");
void connectClick(GtkWidget* button, std::function<void()> cb);
void setRgb(cairo_t* cr, const std::string& color, double alpha = 1);
std::string shade(const std::string& color, double k);
bool isImagePath(const std::string& path);
std::string baseName(const std::string& path);
std::string pyRoundStr(double v);  // str(round(v)) for display
int pyRound(double v);
std::vector<std::string> askOpenMany(GtkWindow* parent, const std::string& title, const std::string& label,
                                     const std::vector<std::string>& patterns, const std::string& dir);
std::string askOpen(GtkWindow* parent, const std::string& title, const std::string& label,
                    const std::vector<std::string>& patterns, const std::string& dir);
std::string askSave(GtkWindow* parent, const std::string& title, const std::string& defaultName,
                    const std::string& ext, const std::string& dir);
std::string askDir(GtkWindow* parent, const std::string& title, const std::string& dir);
void showInfo(GtkWindow* parent, const std::string& text);
void showError(GtkWindow* parent, const std::string& text);
bool askYesNo(GtkWindow* parent, const std::string& text);
int askYesNoCancel(GtkWindow* parent, const std::string& text);  // 1 yes, 0 no, -1 cancel
std::optional<std::string> askString(GtkWindow* parent, const std::string& prompt, const std::string& initial);
void popupMenu(GtkWidget* menu, GdkEvent* event);
GtkWidget* menuItem(GtkWidget* menu, const std::string& label, std::function<void()> cb, bool enabled = true,
                    const std::string& accel = "");
GtkWidget* checkItem(GtkWidget* menu, const std::string& label, bool active, std::function<void(bool)> cb,
                     const std::string& accel = "");
void menuSeparator(GtkWidget* menu);
GtkWidget* subMenu(GtkWidget* menu, const std::string& label);

class RichBox;
class SpellCheck;
class WebGallery;
class App;
void openCropDialog(App* app, Json el);
void openWebGallery(App* app, const std::string& tab);

// One drawing to cache: frames as cairo surfaces plus the frame time.
struct Pics {
    std::vector<cairo_surface_t*> frames;
    int duration = 100;
    int w = 0, h = 0;
    ~Pics();
};
using PicsPtr = std::shared_ptr<Pics>;

// What a toolbox tile drops
struct Payload {
    std::string kind, name;  // element/clipart/badge/bg/file/filebg/webimg/webbg
};

class App {
public:
    explicit App(const std::string& path = "");
    ~App();
    GtkWindow* window() const { return GTK_WINDOW(win_); }

    // ---- state
    Json project;
    int pageIdx = 0;
    std::string path;
    bool dirty = false;
    std::string recentDir;
    Json library = Json::array();  // [{"path", "kind"}]
    bool snap = true, showGrid = false, spellOn = true;
    double zoom = 1.0;
    bool loading = false;
    std::optional<Json> clipboard;

    Json page() const;
    std::string selected() const { return sel_; }
    void select(const std::string& id) {
        sel_ = id;
        extra_.clear();
    }
    std::vector<Json> selEls() const;
    Json selEl() const;
    void setSelection(std::vector<std::string> ids);
    void toggleSel(const Json& el);
    void selectAll();
    void selectNone();

    // ---- used by the other windows and boxes
    void hint(const std::string& text);
    void markDirty(bool d = true);
    void pushUndo(const std::string& key = "");
    void redraw();
    void redrawElement(const Json& el);
    void drawSelection();
    void showProps();
    void refreshAll();
    void updateLayerName(const Json& el);
    void richChanged(const Json& target, RichBox* source);
    spell::Speller* speller();
    void toggleSpell();
    void recheckSpelling();
    std::optional<std::string> askLink(const std::string& current, GtkWindow* parent);
    void drop(const Payload& p, double px, double py);
    void dropCenter(const Payload& p);
    void refreshLibraryTabs(bool quiet = false);
    void saveSettings();
    void grow(const Json& el);
    void keepShape(Json el, const std::string& keep = "w");
    void fitGallery(Json el);
    std::set<SpellCheck*> spellBoxes;
    std::set<RichBox*> richBoxes;
    std::map<std::string, std::pair<GtkWidget*, RichBox*>> popouts;  // element id -> pop-out window
    GtkWidget* textWidget = nullptr;  // the main text box of the shown properties, for double-click

    // drawing helpers used by the crop dialog and gallery window too
    PicsPtr photo(const std::string& key, const std::function<PicsPtr()>& make);
    PicsPtr framesPhotos(const std::string& key, const std::vector<Image>& frames, int w, int h, bool smooth,
                         int duration = 100);

private:
    std::string sel_;
    std::vector<std::string> extra_;
    struct Snap {
        std::string proj;
        int page;
        std::string sel;
    };
    std::deque<Snap> undo_, redo_;
    std::string undoKey_;
    double undoTime_ = 0;
    Snap snapshot() const;
    void restore(const Snap& s);
    std::unique_ptr<spell::Speller> speller_;
    std::map<std::string, PicsPtr> photos_;
    double t0_ = 0;
    guint animTimer_ = 0;
    WebGallery* gallery_ = nullptr;

    // ---- widgets
    GtkWidget *win_ = nullptr, *status_ = nullptr, *coords_ = nullptr, *zoomLabel_ = nullptr, *themeCombo_ = nullptr;
    GtkWidget *canvas_ = nullptr, *scroller_ = nullptr, *pageList_ = nullptr, *props_ = nullptr, *propsBox_ = nullptr;
    GtkWidget *propsTitle_ = nullptr, *galleryList_ = nullptr;
    std::map<std::string, GtkWidget*> geom_;
    GtkWidget *layersBox_ = nullptr, *layersScroll_ = nullptr, *notebook_ = nullptr;
    GtkWidget *clipTab_ = nullptr, *bgTab_ = nullptr, *libraryMenu_ = nullptr;
    GtkWidget *snapCheck_ = nullptr, *gridCheck_ = nullptr, *snapItem_ = nullptr, *gridItem_ = nullptr,
              *gridItem2_ = nullptr, *spellItem_ = nullptr;
    bool syncingChecks_ = false, refreshingPages_ = false, settingTheme_ = false;
    GtkAccelGroup* accel_ = nullptr;

    // ---- setup (app.cpp)
    void loadSettings();
    void buildCss();
    void buildMenu(GtkWidget* box);
    void buildToolbar(GtkWidget* box);
    void buildBody(GtkWidget* box);
    void buildStatus(GtkWidget* box);
    void syncChecks();
    void setSnap(bool on);
    void setShowGrid(bool on);
    void fillLibraryMenu();
    bool onKey(GdkEventKey* e);
    bool typingFocus() const;

    // ---- toolbox (toolbox.cpp)
    GtkWidget* tile(GtkWidget* grid, int row, int col, const Image& img, const std::string& text, const Payload& p,
                    const std::string& tip, GtkWidget** imageOut = nullptr);
    GtkWidget* scrollPane(GtkWidget** inner);
    void buildToolboxElements();
    void buildToolboxClipart();
    void buildToolboxBackgrounds();
    void fillClipartTab();
    void fillBackgroundsTab();
    int librarySections(GtkWidget* grid, int row, const std::string& kind);
    void addLibraryFolder(const std::string& kind);
    void removeLibraryFolder(const std::string& path);
    std::vector<std::tuple<std::string, std::string, bool>> libraryFolders(const std::string& kind);
    void openGallery(const std::string& tab);
    friend struct ToolboxDrag;
    void dropWeb(const std::string& kind, const std::string& url, double px, double py);
    void dropFile(const std::string& kind, const std::string& path, double px, double py);
    // thumbnail workers
    struct ThumbJob {
        GtkWidget* image;  // referenced while queued
        std::string path;
        int w, h;
        bool tile;
    };
    std::deque<ThumbJob> thumbJobs_;
    std::mutex thumbMutex_;
    std::condition_variable* thumbCv_ = nullptr;
    std::vector<std::thread> thumbThreads_;
    bool quitting_ = false;
    void thumbWorker();
    void queueThumb(GtkWidget* image, const std::string& path, int w, int h, bool tile);

    // ---- layers (layers.cpp)
    struct LayerRow {
        std::string id;
        GtkWidget *row, *name;
    };
    std::vector<LayerRow> layerRows_;
    struct LayerDrag {
        std::string id;
        double y;
        bool moved = false;
        int target = -1;
    };
    std::optional<LayerDrag> layerDrag_;
    GtkWidget* dropLine_ = nullptr;
    void buildLayers(GtkWidget* parent);
    std::string layerName(const Json& el);
    void refreshLayers();
    void highlightLayers();
    void toggleLayer(const std::string& key, Json el = Json());
    void renameLayer(Json el = Json());
    int layerTarget(double yRoot);
    void layerPress(GdkEventButton* e, const std::string& id);
    void layerMotion(GdkEventMotion* e);
    void layerRelease();

    // ---- canvas (canvas.cpp)
    struct Act {
        std::string mode;  // length / band / move / resize
        std::string handle;
        Json el;
        double px = 0, py = 0;
        std::vector<Json> group;
        std::map<std::string, std::pair<long long, long long>> origs;
        long long ox = 0, oy = 0, ow = 0, oh = 0;
        Snap before;
        bool changed = false;
        int start = 0, newLen = 0;
        std::vector<std::string> base;
        bool hasBox = false;
        double box[4] = {0, 0, 0, 0};
    };
    std::optional<Act> act_;
    std::string dropHint_;
    void canvasDraw(cairo_t* cr);
    void drawPageBackground(cairo_t* cr, const Json& page, double ox, double oy);
    void drawLayout(cairo_t* cr, const Json& page, double ox, double oy);
    void drawElement(cairo_t* cr, const Json& el, double t);
    void drawSelectionMarks(cairo_t* cr);
    double drawRich(cairo_t* cr, const Json& el, double x0, double y0, double width, const Json& fargs,
                    const std::string& color, const std::string& align, bool measure = false);
    void drawWindow(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1,
                    double z, const Json& fargs);
    void drawTable(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z);
    void drawList(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z,
                  const Json& fargs, double t);
    void drawBloglist(cairo_t* cr, const Json& el, Json real, double x0, double y0, double x1, double y1, double z,
                      const Json& fargs, double t);
    void drawCountdown(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1,
                       double z, const Json& fargs);
    void drawGallery(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1,
                     double z);
    void linkWidget(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& text,
                    const std::string& style, const Json& fargs, const std::string& color);
    bool animates(const Json& el) const;
    bool tick();
    std::pair<double, double> pageOrigin() const;
    std::pair<double, double> toCanvas(double x, double y) const;
    std::pair<double, double> toPage(double ex, double ey) const;  // widget coords
    void updateScrollRegion(int forHeight = 0);
    Json hit(double px, double py);
    std::string hitHandle(double cx, double cy);
    bool pageGripHit(double cx, double cy);
    std::map<std::string, std::pair<double, double>> handles(const Json& el) const;
    bool onPress(GdkEventButton* e);
    bool onMotion(GdkEventMotion* e);
    bool onRelease(GdkEventButton* e);
    void onDouble(double px, double py);
    void onContext(GdkEventButton* e);
    bool onScroll(GdkEventScroll* e);
    void setCursor(const char* name);
    long long snapv(double v) const;
    long long contentBottom();
    void setPageHeight(long long h, const std::string& msg = "");
    void pageLonger();
    void pageFit();
    void growPage(Json el);
    void syncGeometry(const Json& el);
    std::string lastCursor_;
    bool bloglistGrowQueued_ = false;
    std::vector<Json> bloglistGrow_;

  public:
    void setZoom(double z, double ex = -1, double ey = -1);
    void zoomStep(int d, double ex = -1, double ey = -1);
    void zoomFit();
    // fonts for the canvas
    struct FontArgs {
        std::string fam;
        double px;
        bool bold, italic, underline;
    };
    std::string fontFamily(const std::string& fam) const;
    double measure(cairo_t* cr, const std::string& text, const FontArgs& f);
    double linespace(cairo_t* cr, const FontArgs& f);
    void text(cairo_t* cr, double x, double y, const std::string& text, const FontArgs& f, const std::string& color,
              const std::string& anchor = "nw", double width = 0, const std::string& justify = "left");
    void centerText(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& text,
                    const FontArgs& f, const std::string& fill, const std::string& align = "center",
                    const std::string& shadow = "");
    std::vector<std::string> wrapLines(cairo_t* cr, const std::string& text, const FontArgs& f, double width);
    void bevel(cairo_t* cr, double x0, double y0, double x1, double y1, bool raised = true, int width = 2,
               const char* fill = GRAY, const std::string& light = WHITE, const std::string& dark = DARKER);
    void paintPics(cairo_t* cr, const PicsPtr& p, double x, double y, double t, double w = -1, double h = -1);

  private:
    // ---- editing (edit.cpp)
    void bindKeys();
    void nudge(int dx, int dy);
    void deleteSelected();
    void copy();
    void cut();
    void paste(std::optional<std::pair<double, double>> at = std::nullopt);
    void duplicate();
    void copyToPage(int idx);
    void restack(const std::string& where);
    void align(const std::string& kind);
    GtkWidget* arrangeMenu();
    GtkWidget* alignButtons(const std::vector<std::string>& kinds, int cols = 6);
    void centerSelected();
    void naturalSize();

    // ---- pages (pages.cpp)
    void refreshPages();
    void onPagePick(int idx);
    void addPage();
    void addMenu(GtkWidget* anchor);
    Json newPageLike(const Json& cur, const std::string& title);
    void addBlog();
    void addPost();
    Json makePost(const Json& blog, const std::string& title, const std::string& text);
    void postDateChanged(Json page, std::optional<model::Date> old);
    void duplicatePage();
    void renamePage();
    void retitle(Json page, const std::string& title);
    void deletePage();
    void movePage(int d);
    void setTheme(const std::string& name);
    void setLayout(const std::string& kind);
    void navbarToSidebar();
    void goToMenuPage();
    void setFrames(const std::string& mode);
    void themeAllPages();

    // ---- properties (props.cpp)
    friend class PropsBuilder;
    void multiProps(GtkWidget* inner, const std::vector<Json>& group);
    void setProp(Json target, const std::string& key, const Json& value, bool rebuild = false);
    void chooseFile(Json target, const std::string& key, const std::string& kind);
    void addGalleryPictures(Json el, std::vector<std::string> paths = {});
    void rotatePicture(Json el, int deg);
    void flipPicture(Json el, const std::string& key);
    void resetPicture(Json el);
    void cropPicture(Json el);
    void pickFx(Json el, const std::string& key, const std::string& value);
    void fitTextBox(Json el, bool growOnly = false);
    void popOutText(Json target);
    void rebindPopouts();
    std::string linkToDisplay(const std::string& v);
    std::string linkFromDisplay(const std::string& v);
    std::vector<std::string> linkChoices();
    void tableChange(Json el, int drows, int dcols);
    void pickArt(Json target, const std::string& key, const std::string& kind, const std::string& value);
    void selectGalleryRow(int i);
    std::string propsKey_;
    std::vector<RichBox*> propRich_;
    friend class CropDialog;
    friend class RichBox;
    friend class WebGallery;

    // ---- files (files.cpp)
    bool confirmDiscard();
    void newSite(bool sample = false);
    void openSite();
    void openPath(const std::string& p);
    bool save();
    bool saveAs();
    void preview();
    void openBrowser(const std::string& file);
    void exportSite();
    void quitApp();
    void showHelp();
    void showAbout();
    friend int runApp(int, char**);

  public:
    // toolbox tiles and gallery results that drag onto the page (toolbox.cpp)
    void attachDrag(GtkWidget* w, const Payload& p, GtkWidget* image, const std::string& text, bool clickAdds);
    Payload dragPayload_;
    std::pair<double, double> dropAt_{0, 0};
    void undo();
    void redo();

  private:
    void setupCanvasDrop();
};

}  // namespace wm::gui
