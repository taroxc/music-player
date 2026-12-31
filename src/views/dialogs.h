// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "mpvnode.h"

#include <functional>
#include <memory>
#include <string>

class MainWindow;

namespace cutefish::ui {
class AboutDialog;
class DialogWindow;
class FileChooser;
class TextField;
class Window;
}

// The player's dialogs, each a window of its own made on first use:
// Settings, Keyboard Shortcuts, Media Info and About.
class Dialogs
{
public:
    explicit Dialogs(MainWindow& owner);
    ~Dialogs();

    void preferences();
    bool preferencesOpen() const;
    void openUrl();
    void shortcuts();
    void about();
    void mediaInfo(const MpvNode::Map& info, const std::string& name);
    // A one-field dialog for a playlist's name; onName runs once with the
    // trimmed name when the action is accepted.
    void playlistName(const std::string& title, const std::string& action, const std::string& initial,
                      std::function<void(const std::string&)> onName);
    void retranslate();

private:
    class OpenUrl;

    MainWindow& m_owner;
    std::unique_ptr<OpenUrl> m_openUrl;
    std::unique_ptr<cutefish::ui::DialogWindow> m_preferences;
    std::unique_ptr<cutefish::ui::DialogWindow> m_shortcuts;
    std::unique_ptr<cutefish::ui::DialogWindow> m_mediaInfo;
    std::unique_ptr<cutefish::ui::AboutDialog> m_about;
    std::unique_ptr<cutefish::ui::FileChooser> m_folderChooser;
    std::unique_ptr<cutefish::ui::DialogWindow> m_playlistName;
    cutefish::ui::TextField* m_nameField = nullptr;
    std::string m_nameTitle;
    std::string m_nameAction;
    std::string m_nameInitial;
    std::function<void(const std::string&)> m_nameCallback;
};
