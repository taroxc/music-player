// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "dialogs.h"
#include "mainwindow.h"
#include "widgets.h"

#include "application.h"
#include "savedplaylists.h"
#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/locale.h"
#include "base/paths.h"
#include "base/strings.h"
#include "ui/about_dialog.h"
#include "ui/button.h"
#include "ui/clipboard.h"
#include "ui/color_provider.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/keys.h"
#include "ui/text_field.h"
#include "ui/cell_layout.h"
#include "ui/scroll_view.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_header.h"
#include "urls.h"

#include <algorithm>
#include <cmath>

using namespace cutefish;
using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trNoop;

namespace
{

// The dialogs' metrics: the inset rows keep from the card's edge, the gaps
// between a dialog's parts, the window chrome inside the height cap, and
// the cards' row heights.
constexpr double kInset = 16;
constexpr double kGap = 12;
constexpr double kPartGap = 8;
constexpr double kDialogChrome = 44;
constexpr double kDialogMaxHeight = 600;
constexpr double kInfoRowHeight = 44;
constexpr double kPrefRowHeight = 52;

// The separator under every visible row of a card but its last.
Color separatorColor()
{
    return color(ColorId::Separator);
}

// A rounded card with rows of a fixed height (kInfoRowHeight for
// information, kPrefRowHeight for preferences).
class Card : public View
{
public:
    explicit Card(double rowHeight)
        : m_rowHeight(rowHeight)
    {
    }

    double heightForWidth(double) const override
    {
        double height = 0;
        for (const auto& child : children()) {
            if (child->isVisible())
                height += m_rowHeight;
        }
        return height;
    }
    SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

protected:
    void layout() override
    {
        double y = 0;
        for (const auto& child : children()) {
            if (!child->isVisible())
                continue;
            child->setGeometry({0, y, geometry().width, m_rowHeight});
            y += m_rowHeight;
        }
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const Corners corners = theme.continuousCorners ? Corners::Continuous : Corners::Circular;
        painter.drawRoundedRect(localRect(), {theme.bigRadius, 0, corners}, theme.secondBackground);
        const View* last = nullptr;
        for (const auto& child : children()) {
            if (child->isVisible())
                last = child.get();
        }
        for (const auto& child : children()) {
            if (!child->isVisible() || child.get() == last)
                continue;
            const RectF row = child->geometry();
            views::paintSeparator(painter, kInset, row.y + row.height - 1 / painter.scale(),
                                  row.width - 2 * kInset, separatorColor());
        }
    }

private:
    double m_rowHeight;
};

// The label, then the value or controls.
class Row : public View
{
public:
    Row(std::string text, std::string value = {})
        : m_label(views::addLabel(this, std::move(text)))
        , m_value(views::addLabel(this, std::move(value), 0, ColorId::DisabledText))
    {
        m_label->setElide(Label::Elide::Right);
        m_value->setElide(Label::Elide::Right);
        m_value->setTextAlignment(Label::TextAlignment::Right);
        m_value->setVisible(!m_value->text().empty());
    }

    // Controls laid out after the label, right to left, with a fixed width
    // (0 for their own).
    template<typename T, typename... Args>
    T* addControl(double width, Args&&... args)
    {
        T* view = addChild<T>(std::forward<Args>(args)...);
        m_controls.push_back({view, width});
        return view;
    }
    Label* value() const { return m_value; }
    void setValueMaximumWidth(double width) { m_valueMaximum = width; }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        double right = width - kInset;
        for (auto it = m_controls.rbegin(); it != m_controls.rend(); ++it) {
            const SizeF size = it->view->sizeHint();
            const double w = it->width > 0 ? it->width : std::ceil(size.width);
            it->view->setGeometry({right - w, views::layoutCenter(height, size.height), w,
                                   size.height});
            right -= w + kGap;
        }
        if (m_value->isVisible()) {
            const SizeF value = m_value->sizeHint();
            // Long values would otherwise squeeze the label out.
            const double maximum = m_valueMaximum > 0 ? m_valueMaximum : std::round(width * 0.65);
            const double w = std::min(std::ceil(value.width), maximum);
            m_value->setGeometry({right - w, views::layoutCenter(height, value.height), w,
                                  value.height});
            right -= w + kGap;
        }
        const SizeF label = m_label->sizeHint();
        m_label->setGeometry({kInset, views::layoutCenter(height, label.height),
                              std::max(0.0, right - kInset), label.height});
    }

private:
    struct Control
    {
        View* view;
        double width;
    };

    Label* m_label;
    Label* m_value;
    std::vector<Control> m_controls;
    double m_valueMaximum = 0;
};

// The dialogs' column: margins 16 at the sides, 4 above, blocks 16 apart and
// a section label 8 from the card it titles.
class Column : public View
{
public:
    explicit Column(double top = 4, double spacing = 16)
        : m_top(top)
        , m_spacing(spacing)
    {
    }

    // Room at the sides and below, for a column that scrolls past a dialog's padding.
    void setInsets(double side, double bottom)
    {
        m_side = side;
        m_bottom = bottom;
        requestLayout();
    }

    Label* addSectionLabel(const std::string& text)
    {
        Label* label = views::addLabel(this, text, 0, ColorId::DisabledText);
        label->setElide(Label::Elide::Right);
        label->setName("sectionLabel");
        return label;
    }

    double heightForWidth(double width) const override
    {
        width = std::max(0.0, width - 2 * m_side);
        double height = m_top;
        const View* previous = nullptr;
        for (const auto& child : children()) {
            if (!child->isVisible())
                continue;
            if (previous)
                height += gapAfter(previous);
            previous = child.get();
            height += std::ceil(childHeight(child.get(), width));
        }
        return height + m_bottom;
    }
    SizeF sizeHint() const override { return {0, heightForWidth(geometry().width)}; }

protected:
    void layout() override
    {
        const double width = std::max(0.0, geometry().width - 2 * m_side);
        double y = m_top;
        const View* previous = nullptr;
        for (const auto& child : children()) {
            if (!child->isVisible())
                continue;
            if (previous)
                y += gapAfter(previous);
            previous = child.get();
            const double height = childHeight(child.get(), width);
            if (child->name() == "sectionLabel")
                child->setGeometry({m_side + kInset, y, std::max(0.0, width - 2 * kInset), height});
            else
                child->setGeometry({m_side, y, width, height});
            y += std::ceil(height);
        }
    }

private:
    double gapAfter(const View* child) const
    {
        return child->name() == "sectionLabel" ? kPartGap : m_spacing;
    }

    static double childHeight(const View* child, double width)
    {
        // A section label sits inset like a card's text; measure it there,
        // so a wrapped one (the media info title) gets its real height.
        if (child->name() == "sectionLabel")
            return child->heightForWidth(std::max(0.0, width - 2 * kInset));
        return child->heightForWidth(width);
    }

    double m_top;
    double m_spacing;
    double m_side = 0;
    double m_bottom = 0;
};

std::string number(const MpvNode& value)
{
    if (value.isInt())
        return std::to_string(value.toInt());
    if (value.isDouble())
        return base::strings::number(value.toDouble());
    return value.toString();
}

void closeOnEscape(DialogWindow* dialog)
{
    dialog->window()->addShortcut(NoModifier, key::Escape, [dialog] { dialog->close(); });
}

// Content that scrolls inside a fixed-height dialog, its bar against the
// dialog's edge.
class Scroller : public View
{
public:
    Scroller()
        : scroll(addChild<ScrollView>())
    {
        scroll->setScrollDirections(false, true);
        scroll->setBottomCornerRadius(Theme::current().windowRadius);
    }

    // As tall as the content needs, up to the dialog's cap; the bar shows
    // only past that.
    double heightForWidth(double width) const override
    {
        const View* content = scroll->contentView();
        const double contentHeight = content ? content->heightForWidth(width) : 0;
        return std::min(kDialogMaxHeight - kDialogChrome, std::ceil(contentHeight));
    }

    ScrollView* scroll;

protected:
    void layout() override
    {
        scroll->setGeometry(localRect());
    }
};

// The playlist name dialog's content: the field, then Cancel and the
// action at the right.
class NameContent : public View
{
public:
    explicit NameContent(std::string action)
    {
        m_field = addChild<TextField>();
        m_cancel = addChild<DialogButton>(tr("Cancel"));
        m_accept = addChild<DialogButton>(std::move(action), true);
    }

    TextField* field() const { return m_field; }
    DialogButton* cancel() const { return m_cancel; }
    DialogButton* accept() const { return m_accept; }

    double heightForWidth(double) const override
    {
        // The dialog pads the sides and the bottom; the top takes kInset more.
        return kInset + m_field->sizeHint().height + kGap + m_accept->sizeHint().height;
    }
    SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double fieldHeight = m_field->sizeHint().height;
        m_field->setGeometry({0, kInset, width, fieldHeight});
        const double buttonHeight = m_accept->sizeHint().height;
        const double y = kInset + fieldHeight + kGap;
        const double acceptWidth = std::ceil(m_accept->sizeHint().width);
        const double cancelWidth = std::ceil(m_cancel->sizeHint().width);
        m_accept->setGeometry({width - acceptWidth, y, acceptWidth, buttonHeight});
        m_cancel->setGeometry({width - acceptWidth - kPartGap - cancelWidth, y, cancelWidth, buttonHeight});
    }

private:
    TextField* m_field;
    DialogButton* m_cancel;
    DialogButton* m_accept;
};

} // namespace

// A web address or stream, filled in from the clipboard when it holds one.
class Dialogs::OpenUrl
{
public:
    explicit OpenUrl(MainWindow& owner)
        : m_owner(owner)
    {
    }

    void open()
    {
        if (m_window) {
            m_window->activate();
            return;
        }
        build();
        Clipboard::requestText([weak = std::weak_ptr<bool>(m_alive), this, built = m_built](const std::string& text) {
            if (weak.expired() || !m_root || built != m_built)
                return;
            m_root->field->setText(::Application::clipboardUrl(text));
            m_root->field->selectAll();
            m_root->update();
        });
    }

    // Made again around the address typed so far.
    void retranslate()
    {
        if (!m_window || m_window->isHidden())
            return;
        const std::string text = m_root->field->text();
        m_root = nullptr;
        m_window.reset();
        build();
        m_root->field->setText(text);
        m_root->update();
    }

    void close()
    {
        if (!m_window)
            return;
        // Not from inside the window's own event.
        base::EventLoop::current()->post([this, weak = std::weak_ptr<bool>(m_alive)] {
            if (weak.expired())
                return;
            m_root = nullptr;
            m_window.reset();
        });
        m_window->hide();
    }

private:
    class Root;

    void build()
    {
        ++m_built;
        m_window = std::make_unique<Window>();
        m_window->setTitle(tr("Open URL"));
        m_window->setTransientParent(&m_owner.window(), true);
        m_window->setBackgroundColor(ColorId::SecondBackground);
        auto root = std::make_unique<Root>(*this);
        m_root = root.get();
        m_window->setContentView(std::move(root));
        m_window->resize({420, m_root->heightForWidth(420)});
        m_window->setMinimumSize({420, m_root->heightForWidth(420)});
        m_window->setMaximumSize({420, m_root->heightForWidth(420)});
        m_window->onCloseRequested = [this] { close(); };
        m_window->addShortcut(NoModifier, key::Escape, [this] { close(); });
        m_window->show();
        m_root->field->setFocus();
    }

    class Root : public View
    {
    public:
        explicit Root(OpenUrl& dialog)
            : header(addChild<WindowHeader>(44))
            , title(views::addLabel(this, tr("Open URL"), 0, std::nullopt, 600))
            , field(addChild<TextField>())
            , cancel(addChild<DialogButton>(tr("Cancel")))
            , open(addChild<DialogButton>(tr("Open"), true))
        {
            title->setFontSize(14);
            field->setName("urlField");
            field->setPlaceholder("https://");
            field->setInputPurpose(TextPurpose::Url);
            header->setMinimizeVisible(false);
            header->setMaximizeVisible(false);
            // Cancel closes it.
            header->setCloseVisible(false);
            header->setButtonMargin(8);
            cancel->onClicked = [&dialog] { dialog.close(); };
            open->onClicked = [&dialog] { dialog.accept(); };
            field->onTextChanged = [this] { update(); };
            field->onEditingFinished = [] {};
            field->onAccepted = [&dialog] { dialog.accept(); };
            update();
        }

        void update() { open->setEnabled(!::Application::urlFromInput(field->text()).empty()); }

        double heightForWidth(double width) const override
        {
            // The column, 16 above it and 12 below.
            return 16 + std::ceil(title->sizeHint().height) + 16 + std::ceil(field->heightForWidth(width - 32)) + 16
                    + std::ceil(open->sizeHint().height) + 12;
        }

        WindowHeader* header;
        Label* title;
        TextField* field;
        DialogButton* cancel;
        DialogButton* open;

    protected:
        void layout() override
        {
            const double width = geometry().width;
            double y = 16;
            const SizeF titleSize = title->sizeHint();
            title->setGeometry({16, y, std::min(std::ceil(titleSize.width), width - 32), titleSize.height});
            y += std::ceil(titleSize.height) + 16;
            const double fieldHeight = std::ceil(field->heightForWidth(width - 32));
            field->setGeometry({16, y, width - 32, fieldHeight});
            y += fieldHeight + 16;
            const SizeF openSize = open->sizeHint();
            const SizeF cancelSize = cancel->sizeHint();
            const double openWidth = std::ceil(openSize.width);
            const double cancelWidth = std::ceil(cancelSize.width);
            open->setGeometry({width - 16 - openWidth, y, openWidth, openSize.height});
            cancel->setGeometry({width - 16 - openWidth - 8 - cancelWidth, y, cancelWidth, cancelSize.height});
            header->setGeometry({0, 0, width, 44});
            raiseChild(header);
        }
    };

    void accept()
    {
        const std::string url = ::Application::urlFromInput(m_root ? m_root->field->text() : std::string());
        if (url.empty())
            return;
        m_owner.app().openUrls({url});
        close();
    }

    MainWindow& m_owner;
    std::unique_ptr<Window> m_window;
    Root* m_root = nullptr;
    // Counts the windows made, so a clipboard answer fills only its own.
    uint64_t m_built = 0;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

Dialogs::Dialogs(MainWindow& owner)
    : m_owner(owner)
    , m_openUrl(std::make_unique<OpenUrl>(owner))
{
}

Dialogs::~Dialogs() = default;

// Each open dialog is made again in place; the folder chooser of Settings
// keeps Settings as it is until it answers.
void Dialogs::retranslate()
{
    m_openUrl->retranslate();
    if (m_about && m_about->isShown()) {
        m_about.reset();
        about();
    }
    if (m_preferences && m_preferences->window() && !(m_folderChooser && m_folderChooser->isOpen()))
        preferences();
    if (m_shortcuts && m_shortcuts->window())
        shortcuts();
    if (m_mediaInfo && m_mediaInfo->window())
        m_owner.showMediaInfo();
    if (m_playlistName && m_playlistName->window())
        playlistName(m_nameTitle, m_nameAction, m_nameField ? m_nameField->text() : m_nameInitial, m_nameCallback);
}

void Dialogs::about()
{
    if (!m_about) {
        m_about = std::make_unique<AboutDialog>(&m_owner.window());
        m_about->setName(tr("Music Player"));
        m_about->setDescription(tr("Play and manage your music collection."));
        m_about->setIconSource("cutefish-music");
        m_about->setLink("https://github.com/taroxc/music-player");
    }
    m_about->show();
}

void Dialogs::preferences()
{
    PlayerSettings& settings = m_owner.app().settings();
    m_preferences = std::make_unique<DialogWindow>(&m_owner.window(), tr("Settings"), 460);
    m_preferences->window()->setBackgroundColor(ColorId::Background);
    closeOnEscape(m_preferences.get());
    m_preferences->setEdgeToEdge(true);
    auto* scroller = m_preferences->setContent<Scroller>();
    auto* column = scroller->scroll->setContent<Column>();
    column->setInsets(kInset, kInset);

    column->addSectionLabel(tr("Library"));
    auto* library = column->addChild<Card>(kPrefRowHeight);
    for (const std::string& folder : settings.libraryFolders()) {
        Row* row = library->addChild<Row>(folder);
        auto* remove = row->addControl<Button>(0, tr("Remove"));
        const std::string path = folder;
        remove->onClicked = [this, path] {
            m_owner.app().library().removeFolder(path);
            // Reopened in place, without the folder.
            preferences();
        };
    }
    if (settings.libraryFolders().empty())
        library->addChild<Row>(tr("No folders"));
    auto* add = library->addChild<Row>(tr("Add a music folder"))->addControl<Button>(0, tr("Add…"));
    add->onClicked = [this] {
        m_folderChooser = std::make_unique<FileChooser>(
                m_preferences ? m_preferences->window() : &m_owner.window());
        m_folderChooser->setMode(FileChooser::Mode::OpenFolder);
        m_folderChooser->setTitle(tr("Add Music Folder"));
        const std::string last = urls::toLocalFile(m_owner.app().settings().lastFolder());
        m_folderChooser->setCurrentFolder(
                !last.empty() ? last : base::paths::userDirectory(base::paths::UserDirectory::Music));
        m_folderChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
            if (paths.empty())
                return;
            m_owner.app().settings().setLastFolder(urls::fromLocalFile(paths.front()));
            m_owner.app().library().addFolder(paths.front());
            if (m_preferences) {
                // Reopened in place, showing the new folder.
                preferences();
            }
        };
        m_folderChooser->open();
    };
    m_preferences->show();
}

bool Dialogs::preferencesOpen() const
{
    return m_preferences && m_preferences->window();
}

void Dialogs::openUrl()
{
    m_openUrl->open();
}

void Dialogs::shortcuts()
{
    m_shortcuts = std::make_unique<DialogWindow>(&m_owner.window(), tr("Keyboard Shortcuts"), 480);
    m_shortcuts->window()->setBackgroundColor(ColorId::Background);
    closeOnEscape(m_shortcuts.get());

    struct Section
    {
        const char* title;
        std::vector<std::pair<const char*, const char*>> keys;
    };
    static const std::vector<Section> sections = {
        {trNoop("Playback"), {
            {trNoop("Play or pause"), "Space, K"},
            {trNoop("Previous or next song"), "B, N"},
            {trNoop("Back or forward 5 seconds"), "← →"},
            {trNoop("Back or forward 30 seconds"), "Shift+← →"},
            {trNoop("Go to the start"), "Home"},
            {trNoop("Volume up or down"), "↑ ↓"},
            {trNoop("Mute"), "M"},
            {trNoop("Save Queue as Playlist"), "Ctrl+S"},
        }},
        {trNoop("Window"), {
            {trNoop("Open a file"), "Ctrl+O"},
            {trNoop("Open a URL"), "Ctrl+L"},
            {trNoop("Settings"), "Ctrl+,"},
            // TRANSLATORS: key names stay as they are.
            {trNoop("Keyboard shortcuts"), trNoop("Ctrl+?")},
            {trNoop("Close"), "Ctrl+W"},
        }},
    };

    // 600 tall in all; the list scrolls inside.
    m_shortcuts->setEdgeToEdge(true);
    auto* scroller = m_shortcuts->setContent<Scroller>();
    auto* column = scroller->scroll->setContent<Column>(4);
    column->setInsets(kInset, kInset);
    for (const Section& section : sections) {
        column->addSectionLabel(tr(section.title));
        auto* card = column->addChild<Card>(kInfoRowHeight);
        for (const auto& [text, keys] : section.keys)
            card->addChild<Row>(tr(text), tr(keys));
    }
    m_shortcuts->show();
}

void Dialogs::mediaInfo(const MpvNode::Map& details, const std::string& name)
{
    const MpvNode info(details);
    m_mediaInfo = std::make_unique<DialogWindow>(&m_owner.window(), tr("Media Info"), 440);
    m_mediaInfo->window()->setBackgroundColor(ColorId::Background);
    closeOnEscape(m_mediaInfo.get());
    auto* column = m_mediaInfo->setContent<Column>();

    Label* title = views::addLabel(column, name, 12, std::nullopt, 500);
    title->setWrap(true);
    title->setWrapAnywhere(true);
    title->setMaximumLineCount(2);
    title->setName("mediaTitle");
    const auto value = [&info](const char* key) {
        const MpvNode& node = info[key];
        return node.isNone() ? std::string() : number(node);
    };
    const auto bitrate = [&info](const char* key) {
        const MpvNode& node = info[key];
        return node.isNone() || node.toDouble() == 0
                ? std::string()
                // TRANSLATORS: a bit rate in kilobits per second.
                : format(tr("{rate} kb/s"), {{"rate", std::to_string(std::lround(node.toDouble() / 1000))}});
    };
    const auto addRow = [](Card* card, const char* text, const std::string& rowValue) {
        Row* row = card->addChild<Row>(text, rowValue);
        row->setVisible(!rowValue.empty());
    };

    auto* file = column->addChild<Card>(kInfoRowHeight);
    file->addChild<Row>(tr("Location"), value("path"));
    addRow(file, tr("Format"), value("file-format"));
    addRow(file, tr("Size"), info["file-size"].isNone() ? std::string()
                                                     : ::Application::formatBytes(info["file-size"].toInt()));
    addRow(file, tr("Duration"), info["duration"].isNone() || info["duration"].toDouble() == 0
                                     ? std::string()
                                     : ::Application::formatTime(info["duration"].toDouble()));

    const bool video = !value("video-codec").empty();
    column->addSectionLabel(tr("Video"))->setVisible(video);
    auto* videoCard = column->addChild<Card>(kInfoRowHeight);
    videoCard->setVisible(video);
    addRow(videoCard, tr("Codec"), value("video-codec"));
    addRow(videoCard, tr("Resolution"),
           info["width"].isNone() || info["width"].toInt() == 0
                   ? std::string()
                   // TRANSLATORS: a picture's width and height in pixels.
                   : format(tr("{width} × {height}"), {{"width", value("width")}, {"height", value("height")}}));
    addRow(videoCard, tr("Frame rate"),
           info["container-fps"].isNone() || info["container-fps"].toDouble() == 0
                   ? std::string()
                   // TRANSLATORS: a frame rate in frames per second.
                   : format(tr("{rate} fps"),
                            {{"rate", base::Locale::system().toString(info["container-fps"].toDouble(), 2)}}));
    addRow(videoCard, tr("Bit rate"), bitrate("video-bitrate"));

    const bool audio = !value("audio-codec-name").empty();
    column->addSectionLabel(tr("Audio"))->setVisible(audio);
    auto* audioCard = column->addChild<Card>(kInfoRowHeight);
    audioCard->setVisible(audio);
    addRow(audioCard, tr("Codec"), value("audio-codec-name"));
    addRow(audioCard, tr("Channels"), value("audio-params/channel-count"));
    addRow(audioCard, tr("Sample rate"), info["audio-params/samplerate"].isNone()
                                             ? std::string()
                                             // TRANSLATORS: a sample rate in hertz.
                                             : format(tr("{rate} Hz"), {{"rate", value("audio-params/samplerate")}}));
    addRow(audioCard, tr("Bit rate"), bitrate("audio-bitrate"));

    // The title row is padded as the cards' text.
    title->setName("sectionLabel");
    m_mediaInfo->show();
}

void Dialogs::playlistName(const std::string& title, const std::string& action, const std::string& initial,
                           std::function<void(const std::string&)> onName)
{
    m_nameTitle = title;
    m_nameAction = action;
    m_nameInitial = initial;
    m_nameCallback = onName;

    m_playlistName = std::make_unique<DialogWindow>(&m_owner.window(), title, 400);
    DialogWindow* dialog = m_playlistName.get();
    dialog->window()->setBackgroundColor(ColorId::Background);
    // Cancel closes it.
    dialog->setCloseVisible(false);
    dialog->window()->addShortcut(NoModifier, key::Escape, [dialog] { dialog->close(); });

    auto* content = m_playlistName->setContent<NameContent>(action);
    m_nameField = content->field();
    m_nameField->setText(initial);
    auto* accept = content->accept();
    content->cancel()->onClicked = [dialog] { dialog->close(); };

    const auto update = [this, accept] {
        accept->setEnabled(SavedPlaylists::validName(std::string(base::strings::trimmed(m_nameField->text()))));
    };
    m_nameField->onTextChanged = update;
    m_nameField->onAccepted = [this, dialog] {
        const std::string value = std::string(base::strings::trimmed(m_nameField->text()));
        if (SavedPlaylists::validName(value) && m_nameCallback) {
            m_nameCallback(value);
            dialog->close();
        }
    };
    accept->onClicked = m_nameField->onAccepted;

    update();
    dialog->show();
    m_nameField->selectAll();
    m_nameField->setFocus();
}

