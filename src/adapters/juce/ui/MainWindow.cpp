// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/MainWindow.h"

#include "adapters/juce/ui/AudioStatusText.h"
#include "adapters/juce/ui/BackingStrip.h"
#include "adapters/juce/ui/CameraModePicker.h"
#include "adapters/juce/ui/PluginBrowser.h"
#include "adapters/juce/ui/PluginChainView.h"
#include "adapters/juce/ui/PluginText.h"
#include "adapters/juce/ui/RecordingPanel.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/SettingsView.h"
#include "adapters/juce/ui/Theme.h"
#include "adapters/juce/ui/TrackStrip.h"
#include "adapters/juce/ui/VideoView.h"
#include "adapters/juce/ui/WindowFit.h"

#include <functional>
#include <memory>
#include <utility>

namespace gc::adapters {

namespace {

constexpr int initialWidth = 1280;
constexpr int initialHeight = 820;
constexpr int wideWidth = 1180;   // from here the dock's four panels stand side by side; below, in two rows
constexpr int minimumWidth = 640; // half a small screen: two panels side by side
constexpr int minimumHeight = 640;
constexpr int narrowMinimumHeight = 820; // the two rows of panels leave room for the picture
constexpr int lineHeight = 24;
constexpr int bannerMessageLines = 2;
constexpr int dockHeight = 224;
constexpr int recordingWidth = 240;
constexpr int pluginsWidthPercent = 40; // of the dock without the recording panel
constexpr int monitorWidthPercent = 25;
constexpr int trackSwitchWidth = 104; // each half of the Plugins panel's switch
constexpr int statusBarHeight = 36;

void styleLabel(::juce::Label& label, const ::juce::FontOptions& font, ::juce::Colour colour)
{
    label.setFont(::juce::Font{font});
    label.setColour(::juce::Label::textColourId, colour);
    label.setJustificationType(::juce::Justification::topLeft);
}

/// A message with a heading in `accent`, a body and one or two buttons: problems, hints and the unfinished take.
class Banner final : public ::juce::Component {
public:
    explicit Banner(::juce::Colour accent)
        : accent_(accent)
    {
        styleLabel(heading_, theme::labelFont(), accent);
        styleLabel(message_, theme::bodyFont(), theme::textPrimary);
        message_.setMinimumHorizontalScale(1.0F); // wrap, never squeeze the letters
        addAndMakeVisible(heading_);
        addAndMakeVisible(message_);
        addChildComponent(button_);
        addChildComponent(secondButton_);
        setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);
    }

    void setText(const ::juce::String& heading, const ::juce::String& message)
    {
        heading_.setText(heading, ::juce::dontSendNotification);
        message_.setText(message, ::juce::dontSendNotification);
        setTitle(heading);
    }

    ::juce::TextButton& button() { return button_; }
    ::juce::TextButton& secondButton() { return secondButton_; }
    [[nodiscard]] static int preferredHeight()
    {
        return (theme::space2 * 2) + lineHeight + (lineHeight * bannerMessageLines);
    }

    void paint(::juce::Graphics& g) override
    {
        g.setColour(theme::surfaceRaised);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), theme::radiusPanel);
        g.setColour(accent_);
        g.fillRect(getLocalBounds().withWidth(theme::space1));
    }

    void resized() override
    {
        auto inside = getLocalBounds().reduced(theme::space4, theme::space2);
        for (auto* button : {&secondButton_, &button_}) {
            if (button->isVisible()) {
                button->setBounds(inside.removeFromRight(theme::buttonWidth)
                        .withSizeKeepingCentre(theme::buttonWidth, theme::controlHeight));
                inside.removeFromRight(theme::space2);
            }
        }
        heading_.setBounds(inside.removeFromTop(lineHeight));
        message_.setBounds(inside);
    }

private:
    ::juce::Colour accent_;
    ::juce::Label heading_;
    ::juce::Label message_;
    ::juce::TextButton button_;
    ::juce::TextButton secondButton_;
};

/// A window beside the main one, closed with its button or Esc.
/// It joins the desktop when it first opens: on Linux, JUCE shows a native window as soon as it has a title bar.
class ToolWindow : public ::juce::DocumentWindow {
public:
    explicit ToolWindow(const ::juce::String& title)
        : DocumentWindow(title, theme::surface, ::juce::DocumentWindow::closeButton, false)
    {
        setUsingNativeTitleBar(true);
    }

    /// Shows the window in front, centred over `owner` unless it is already open.
    void open(::juce::Component& owner)
    {
        if (!isVisible()) {
            if (!isOnDesktop()) {
                addToDesktop();
            }
            centreAroundComponent(&owner, getWidth(), getHeight());
            setVisible(true);
        }
        toFront(true);
    }

    void closeButtonPressed() override { setVisible(false); }
    bool keyPressed(const ::juce::KeyPress& key) override
    {
        if (key == ::juce::KeyPress::escapeKey) {
            closeButtonPressed();
            return true;
        }
        return DocumentWindow::keyPressed(key);
    }
};

/// The plugin browser in its own window, so the main window stays visible while choosing.
class BrowserWindow final : public ToolWindow {
public:
    explicit BrowserWindow(application::AppActions& actions)
        : ToolWindow(TRANS("Add a plugin"))
        , browser_(new PluginBrowser(actions)) // NOLINT(cppcoreguidelines-owning-memory) -- handed to setContentOwned
    {
        setContentOwned(browser_, true);
        setResizable(true, false);
        browser_->setOnAdded([this] { setVisible(false); });
    }

    PluginBrowser& browser() { return *browser_; }

private:
    PluginBrowser* browser_; // owned by the window
};

/// The camera and mode picker in its own window; closing it cancels.
class PickerWindow final : public ToolWindow {
public:
    explicit PickerWindow(application::AppActions& actions)
        : ToolWindow(TRANS("Choose camera and mode"))
        , actions_(actions)
        , picker_(new CameraModePicker(actions)) // NOLINT(cppcoreguidelines-owning-memory) -- handed to setContentOwned
    {
        setContentOwned(picker_, true);
        setResizable(true, false);
    }

    CameraModePicker& picker() { return *picker_; }

    void closeButtonPressed() override { actions_.cancelCameraPicker(); }

private:
    application::AppActions& actions_;
    CameraModePicker* picker_; // owned by the window
};

/// The settings in their own window, so they can stay open between takes.
class SettingsWindow final : public ToolWindow {
public:
    SettingsWindow(application::AppActions& actions, const ::juce::String& version, AppFolders folders)
        : ToolWindow(TRANS("Settings"))
        , view_(new SettingsView(actions, version,
              std::move(folders))) // NOLINT(cppcoreguidelines-owning-memory) -- handed to setContentOwned
    {
        setContentOwned(view_, true);
    }

    SettingsView& view() { return *view_; }

private:
    SettingsView* view_; // owned by the window
};

/// The plugins of the instrument or, with a song, of the track chosen in the switch that takes the heading's place.
class PluginPanel final : public ::juce::Component {
public:
    PluginPanel(application::AppActions& actions, std::function<void()> onAddPlugin)
        : chain_(actions)
    {
        setTitle(TRANS("Plugins"));
        setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);
        heading_.setText(TRANS("Plugins"), ::juce::dontSendNotification);
        styleLabel(heading_, theme::labelFont(), theme::textPrimary);
        heading_.setJustificationType(::juce::Justification::centredLeft);
        addAndMakeVisible(heading_);
        const auto prepareSwitch = [&](::juce::TextButton& half, const char* id, const ::juce::String& text,
                                       const ::juce::String& tooltip, audio::TrackId track, int joinedEdge) {
            half.setComponentID(id);
            half.setButtonText(text);
            half.setTitle(tooltip);
            half.setTooltip(tooltip);
            half.setConnectedEdges(joinedEdge);
            half.onClick = [&actions, track] { actions.showPluginsOf(track); };
            addChildComponent(half);
        };
        prepareSwitch(instrument_, "instrumentPlugins", TRANS("Instrument"), TRANS("Show the instrument's plugins"),
            audio::TrackId::Instrument, ::juce::Button::ConnectedOnRight);
        prepareSwitch(backing_, "backingPlugins", TRANS("Backing"), TRANS("Show the backing track's plugins"),
            audio::TrackId::Backing, ::juce::Button::ConnectedOnLeft);
        add_.setButtonText(TRANS("Add..."));
        add_.setTitle(TRANS("Add plugin"));
        add_.onClick = std::move(onAddPlugin);
        addAndMakeVisible(add_);
        viewport_.setViewedComponent(&chain_, false);
        viewport_.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport_);
        chain_.setOnHeightChanged([this] { resized(); });
        chain_.setOnFocusLeft([this] { add_.grabKeyboardFocus(); });
    }

    void show(const application::AppState& state)
    {
        lockWhileRecording(add_, state, TRANS("Choose a plugin to add at the end of the chain"));
        const bool showsBacking = state.pluginTrack == audio::TrackId::Backing;
        const bool hasSwitch = showsBacking || state.backing.status != application::BackingStatus::None;
        instrument_.setVisible(hasSwitch);
        backing_.setVisible(hasSwitch);
        heading_.setVisible(!hasSwitch);
        instrument_.setToggleState(!showsBacking, ::juce::dontSendNotification);
        backing_.setToggleState(showsBacking, ::juce::dontSendNotification);
        chain_.show(state);
    }
    void paint(::juce::Graphics& g) override
    {
        g.setColour(theme::surfaceRaised.withAlpha(0.5F));
        g.fillRoundedRectangle(getLocalBounds().toFloat(), theme::radiusPanel);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(theme::space4);
        auto header = area.removeFromTop(theme::controlHeight);
        add_.setBounds(header.removeFromRight(theme::smallButtonWidth));
        heading_.setBounds(header);
        instrument_.setBounds(header.removeFromLeft(trackSwitchWidth));
        backing_.setBounds(header.removeFromLeft(trackSwitchWidth));
        area.removeFromTop(theme::space2);
        viewport_.setBounds(area);
        const int height = chain_.preferredHeight();
        const int scrollBar = height > area.getHeight() ? viewport_.getScrollBarThickness() + theme::space1 : 0;
        chain_.setSize(area.getWidth() - scrollBar, height);
    }

private:
    ::juce::Label heading_;
    ::juce::TextButton instrument_;
    ::juce::TextButton backing_;
    ::juce::TextButton add_;
    PluginChainView chain_;
    ::juce::Viewport viewport_;
};

} // namespace

/// Main window content: problems and hints, the camera as large as it fits, the backing track, and under it a dock with
/// the plugin chain, the instrument, the monitor and the recording panel; then the status bar.
class MainContent final : public ::juce::Component {
public:
    MainContent(
        const ::juce::String& title, application::AppActions& actions, video::FrameBuffer& preview, AppFolders folders)
        : actions_(actions)
        , video_(actions, preview)
        , backing_(actions)
        , picker_(actions)
        , recording_(actions, [this] { settings_.open(*this); })
        , settings_(actions, title, std::move(folders))
        , track_(actions)
        , monitor_(actions)
        , plugins_(actions, [this] { openBrowser(); })
        , browser_(actions)
        , problem_(theme::warning)
        , pluginProblem_(theme::warning)
        , recordingProblem_(theme::warning)
        , unfinished_(theme::accent)
        , safeMode_(theme::warning)
        , hint_(theme::accent)
    {
        problem_.button().setButtonText(TRANS("Retry"));
        problem_.button().setTooltip(TRANS("Open the chosen audio device again"));
        problem_.button().onClick = [&actions] { actions.retryAudioDevice(); };
        addChildComponent(problem_);

        hint_.setText(TRANS("Turn off direct monitoring on your interface"),
            TRANS("GuitarCam plays your instrument through its own sound. If your interface also sends the input "
                  "straight to your headphones (a \"direct monitor\" knob or switch), you hear it twice."));
        hint_.button().setButtonText(TRANS("Got it"));
        hint_.button().onClick = [&actions] { actions.dismissDirectMonitorHint(); };
        addChildComponent(hint_);

        pluginProblem_.button().setButtonText(TRANS("OK"));
        pluginProblem_.button().setVisible(true);
        pluginProblem_.button().onClick = [&actions] { actions.dismissPluginProblem(); };
        addChildComponent(pluginProblem_);

        recordingProblem_.button().setButtonText(TRANS("OK"));
        recordingProblem_.button().setVisible(true);
        recordingProblem_.button().onClick = [&actions] { actions.dismissRecordingProblem(); };
        addChildComponent(recordingProblem_);

        unfinished_.button().setButtonText(TRANS("Finish it"));
        unfinished_.button().setVisible(true);
        unfinished_.button().setTooltip(TRANS("Make the take's video now"));
        unfinished_.button().onClick = [&actions] { actions.finalizeUnfinishedTake(); };
        unfinished_.secondButton().setButtonText(TRANS("Keep as is"));
        unfinished_.secondButton().setVisible(true);
        unfinished_.secondButton().setTooltip(TRANS("Leave the take's files in its folder and do not ask again"));
        unfinished_.secondButton().onClick = [&actions] { actions.keepUnfinishedTake(); };
        addChildComponent(unfinished_);

        safeMode_.setText(TRANS("Plugins are bypassed"),
            TRANS("GuitarCam did not close properly last time, so your plugins were loaded bypassed. Turn them on "
                  "one by one with their Bypass button."));
        safeMode_.button().setButtonText(TRANS("Got it"));
        safeMode_.button().setVisible(true);
        safeMode_.button().onClick = [&actions] { actions.dismissSafeMode(); };
        addChildComponent(safeMode_);

        styleLabel(notice_, theme::bodyFont(), theme::textSecondary);
        addChildComponent(notice_);

        addAndMakeVisible(backing_);
        addAndMakeVisible(recording_);
        addAndMakeVisible(track_);
        addAndMakeVisible(monitor_);
        addAndMakeVisible(plugins_);
        addAndMakeVisible(video_);

        styleLabel(device_, theme::bodyFont(), theme::textSecondary);
        device_.setJustificationType(::juce::Justification::centredLeft);
        addAndMakeVisible(device_);
        styleLabel(telemetry_, theme::bodyFont(), theme::textSecondary);
        telemetry_.setJustificationType(::juce::Justification::centredRight);
        addAndMakeVisible(telemetry_);

        loading_.setComponentID("loading");
        loading_.setText(TRANS("Loading your plugins and devices..."), ::juce::dontSendNotification);
        styleLabel(loading_, theme::headingFont(), theme::textPrimary);
        loading_.setColour(::juce::Label::backgroundColourId, theme::surface);
        loading_.setJustificationType(::juce::Justification::centred);
        addAndMakeVisible(loading_); // last: it covers everything

        setWantsKeyboardFocus(true);
    }

    void show(const application::AppState& state)
    {
        muted_ = state.track.muted;
        takeRuns_ = state.recording.structureLocked() || state.recording.countdownLeft.has_value();
        loading_.setVisible(false);
        bool relayout = false;
        const auto setVisible = [&relayout](::juce::Component& component, bool visible) {
            if (component.isVisible() != visible) {
                component.setVisible(visible);
                relayout = true;
            }
        };

        const auto problem = describeProblem(state.audio);
        const bool hasProblem = problem.heading.isNotEmpty();
        problem_.setText(problem.heading, problem.message);
        problem_.button().setVisible(hasProblem && state.audio.status != application::AudioDeviceStatus::NoDevice);
        setVisible(problem_, hasProblem);
        if (hasProblem && problem.heading != shownProblem_) {
            // Screen readers announce a new problem once, not on every refresh.
            if (getAccessibilityHandler() != nullptr) {
                ::juce::AccessibilityHandler::postAnnouncement(
                    problem.heading + ". " + problem.message, ::juce::AccessibilityHandler::AnnouncementPriority::high);
            }
        }
        shownProblem_ = problem.heading;

        hint_.button().setVisible(true);
        setVisible(hint_, state.showDirectMonitorHint);

        if (state.pluginProblem) {
            const auto text = describePluginProblem(*state.pluginProblem);
            pluginProblem_.setText(text.heading, text.message);
            if (!pluginProblem_.isVisible() && getAccessibilityHandler() != nullptr) {
                ::juce::AccessibilityHandler::postAnnouncement(
                    text.heading + ". " + text.message, ::juce::AccessibilityHandler::AnnouncementPriority::high);
            }
        }
        setVisible(pluginProblem_, state.pluginProblem.has_value());
        if (state.recording.problem) {
            const auto text = describeRecordingProblem(*state.recording.problem);
            recordingProblem_.setText(text.heading, text.message);
            if (!recordingProblem_.isVisible() && getAccessibilityHandler() != nullptr) {
                ::juce::AccessibilityHandler::postAnnouncement(
                    text.heading + ". " + text.message, ::juce::AccessibilityHandler::AnnouncementPriority::high);
            }
        }
        setVisible(recordingProblem_, state.recording.problem.has_value());
        if (state.recording.unfinishedTake) {
            unfinished_.setText(TRANS("A take was not finished"),
                TRANS("GuitarCam closed before making the video of {name}. Its sound and video are safe.")
                    .replace("{name}", takeName(*state.recording.unfinishedTake)));
        }
        unfinished_.button().setEnabled(state.recording.transport == audio::TransportState::Stopped);
        setVisible(unfinished_, state.recording.unfinishedTake.has_value() && !state.recording.structureLocked());
        setVisible(safeMode_, state.safeMode);
        const auto notice = describeReset(state);
        notice_.setText(notice, ::juce::dontSendNotification);
        setVisible(notice_, notice.isNotEmpty());

        const int backingHeight = backing_.preferredHeight();
        backing_.show(state);
        relayout = relayout || backing_.preferredHeight() != backingHeight;
        recording_.show(state);
        settings_.view().show(state);
        track_.show(state);
        monitor_.show(state);
        plugins_.show(state);
        browser_.browser().show(state);
        video_.show(state);
        showPicker(state.camera);
        browserNeedsScan_ = state.pluginBrowser.knownCount == 0 && state.pluginBrowser.failedCount == 0 &&
            !state.pluginBrowser.scanning;
        device_.setText(describeDevice(state.audio), ::juce::dontSendNotification);
        telemetry_.setText(
            describeTelemetry(state.audio, state.track.pluginLatencyFrames), ::juce::dontSendNotification);
        if (relayout) {
            resized();
        }
    }

    bool keyPressed(const ::juce::KeyPress& key) override
    {
        if (key == ::juce::KeyPress{',', ::juce::ModifierKeys::commandModifier, 0}) {
            settings_.open(*this);
            return true;
        }
        if (key.getTextCharacter() == 'm' || key.getTextCharacter() == 'M') {
            actions_.setTrackMuted(!muted_);
            return true;
        }
        if (key.getTextCharacter() == 'r' || key.getTextCharacter() == 'R') {
            if (firstPress(key)) {
                actions_.toggleRecording();
            }
            return true;
        }
        if (key.isKeyCode(::juce::KeyPress::spaceKey)) {
            if (firstPress(key)) {
                // The largest key is the easiest to hit with a guitar on: it ends whatever runs.
                takeRuns_ ? actions_.toggleRecording() : actions_.togglePlayback();
            }
            return true;
        }
        return false;
    }

    bool keyStateChanged(bool /*isKeyDown*/) override
    {
        forgetReleasedKey();
        return false;
    }

    /// The key may be released while another window has the focus.
    void focusOfChildComponentChanged(FocusChangeType /*cause*/) override { forgetReleasedKey(); }

    void paint(::juce::Graphics& g) override
    {
        g.fillAll(theme::surface);
        g.setColour(theme::surfaceRaised);
        g.fillRect(statusBar_);
    }

    void resized() override
    {
        auto bounds = getLocalBounds();
        loading_.setBounds(bounds);
        statusBar_ = bounds.removeFromBottom(statusBarHeight);
        auto bar = statusBar_.reduced(theme::space4, 0);
        telemetry_.setBounds(bar.removeFromRight(bar.getWidth() / 2));
        bar.removeFromRight(theme::space4); // the two never touch in a narrow window
        device_.setBounds(bar);

        auto area = bounds.reduced(theme::space2);
        for (auto* banner : {&problem_, &recordingProblem_, &unfinished_, &pluginProblem_, &safeMode_, &hint_}) {
            if (banner->isVisible()) {
                banner->setBounds(area.removeFromTop(Banner::preferredHeight()));
                banner->resized(); // its buttons may have come or gone
                area.removeFromTop(theme::space2);
            }
        }
        if (notice_.isVisible()) {
            notice_.setBounds(area.removeFromTop(lineHeight * 2));
            area.removeFromTop(theme::space2);
        }

        const bool wide = getWidth() >= wideWidth;
        auto dock = area.removeFromBottom(wide ? dockHeight : (2 * dockHeight) + theme::space2);
        area.removeFromBottom(theme::space2);
        backing_.setBounds(area.removeFromBottom(backing_.preferredHeight()));
        area.removeFromBottom(theme::space2);
        video_.setBounds(area);

        if (!wide) { // a narrow window, e.g. on half the screen: two rows of two panels
            auto top = dock.removeFromTop(dockHeight);
            dock.removeFromTop(theme::space2);
            const int half = (top.getWidth() - theme::space2) / 2;
            plugins_.setBounds(top.removeFromLeft(half));
            top.removeFromLeft(theme::space2);
            track_.setBounds(top);
            monitor_.setBounds(dock.removeFromLeft(half));
            dock.removeFromLeft(theme::space2);
            recording_.setBounds(dock);
            return;
        }
        recording_.setBounds(dock.removeFromRight(recordingWidth));
        dock.removeFromRight(theme::space2);
        const int shared = dock.getWidth() - (2 * theme::space2);
        plugins_.setBounds(dock.removeFromLeft(shared * pluginsWidthPercent / 100));
        dock.removeFromLeft(theme::space2);
        monitor_.setBounds(dock.removeFromRight(shared * monitorWidthPercent / 100));
        dock.removeFromRight(theme::space2);
        track_.setBounds(dock);
    }

    /// Opens the plugin browser; the first time, it looks for installed plugins.
    void openBrowser()
    {
        if (browserNeedsScan_) {
            actions_.scanPlugins();
        }
        browser_.open(*this);
    }

private:
    /// A held key repeats: it must not start and stop the take (or the song) over and over.
    bool firstPress(const ::juce::KeyPress& key)
    {
        return std::exchange(heldKey_, key.getKeyCode()) != key.getKeyCode();
    }

    void forgetReleasedKey()
    {
        if (heldKey_ != 0 && !::juce::KeyPress::isKeyCurrentlyDown(heldKey_)) {
            heldKey_ = 0;
        }
    }

    /// Opens or closes the picker window with the picker state; it opens in front of the main window.
    void showPicker(const application::CameraState& camera)
    {
        picker_.picker().show(camera);
        if (camera.picker.open && !picker_.isVisible()) {
            picker_.open(*this);
        } else if (!camera.picker.open && picker_.isVisible()) {
            picker_.setVisible(false);
        }
    }

    application::AppActions& actions_;
    VideoView video_;
    BackingStrip backing_;
    PickerWindow picker_;
    RecordingPanel recording_;
    SettingsWindow settings_;
    TrackStrip track_;
    MonitorStrip monitor_;
    PluginPanel plugins_;
    BrowserWindow browser_;
    Banner problem_;
    Banner pluginProblem_;
    Banner recordingProblem_;
    Banner unfinished_;
    Banner safeMode_;
    Banner hint_;
    ::juce::Label notice_;
    ::juce::Label device_;
    ::juce::Label telemetry_;
    ::juce::Label loading_; ///< covers the window until the first state: restoring plugins takes seconds
    ::juce::Rectangle<int> statusBar_;
    ::juce::String shownProblem_;
    bool muted_{false};
    bool takeRuns_{false}; ///< a take records or its countdown runs
    int heldKey_{0};       ///< key code of a Record or Play key that is still down; 0 = none
    bool browserNeedsScan_{false};
};

MainWindow::MainWindow(
    const ::juce::String& title, application::AppActions& actions, video::FrameBuffer& preview, AppFolders folders)
    : DocumentWindow(title, theme::surface, DocumentWindow::allButtons)
    , actions_(actions)
    , content_(new MainContent(title, actions, preview,
          std::move(folders))) // NOLINT(cppcoreguidelines-owning-memory) -- handed to setContentOwned
{
    setUsingNativeTitleBar(true);
    setContentOwned(content_, false);
    setResizable(true, false);
    setResizeLimits(minimumWidth, minimumHeight, 10000, 10000);
    openOnScreen();
    setVisible(true);
}

void MainWindow::openOnScreen()
{
    auto& desktop = ::juce::Desktop::getInstance();
    desktop.setGlobalScaleFactor(1.0F);
    const auto* const display = desktop.getDisplays().getPrimaryDisplay();
    const auto fit = fitWindow(display != nullptr ? display->userBounds.toNearestInt() : ::juce::Rectangle<int>{},
        {initialWidth, initialHeight}, {wideWidth, minimumHeight});
    desktop.setGlobalScaleFactor(fit.scale);
    setBounds(fit.bounds);
}

void MainWindow::resized()
{
    DocumentWindow::resized();
    // A narrow window stacks the panels, so it needs more height (DocumentWindow takes the limits for the whole
    // window).
    const int lowest = getWidth() < wideWidth ? narrowMinimumHeight : minimumHeight;
    if (getConstrainer() != nullptr && getConstrainer()->getMinimumHeight() != lowest) {
        setResizeLimits(minimumWidth, lowest, 10000, 10000);
    }
}

void MainWindow::closeButtonPressed()
{
    actions_.quit();
}

void MainWindow::show(const application::AppState& state)
{
    content_->show(state);
}

} // namespace gc::adapters
