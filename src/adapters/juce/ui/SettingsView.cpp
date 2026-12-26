// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/SettingsView.h"

#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <utility>

namespace gc::adapters {

namespace {

constexpr int width = 520;
constexpr int height = 640;
constexpr int headingHeight = 24;
constexpr int syncHelpHeight = 80;
constexpr int logsHelpHeight = 40;
constexpr int aboutHeight = 80;
constexpr double stepMs = 1.0;

void styleSlider(::juce::Slider& slider, ::juce::Label& label, const ::juce::String& title)
{
    slider.setSliderStyle(::juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(::juce::Slider::TextBoxRight, false, theme::smallButtonWidth, theme::controlHeight);
    slider.setRange(-application::maxSyncOffsetMs, application::maxSyncOffsetMs, stepMs);
    slider.setTextValueSuffix(" ms");
    slider.setDoubleClickReturnValue(true, 0.0);
    slider.setChangeNotificationOnlyOnRelease(true); // every change is saved
    slider.setTitle(title);
    label.setText(title, ::juce::dontSendNotification);
    label.setFont(::juce::Font{theme::bodyFont()});
    label.setColour(::juce::Label::textColourId, theme::textSecondary);
}

void setValue(::juce::Slider& slider, double milliseconds)
{
    if (!slider.isMouseButtonDown(true) && slider.getValue() != milliseconds) {
        slider.setValue(milliseconds, ::juce::dontSendNotification);
    }
}

void styleText(::juce::Label& label, const ::juce::FontOptions& font, ::juce::Colour colour, const ::juce::String& text)
{
    label.setText(text, ::juce::dontSendNotification);
    label.setFont(::juce::Font{font});
    label.setColour(::juce::Label::textColourId, colour);
    label.setJustificationType(::juce::Justification::topLeft);
    label.setMinimumHorizontalScale(1.0F); // wrap, never squeeze the letters
}

} // namespace

SettingsView::SettingsView(application::AppActions& actions, const ::juce::String& version, AppFolders folders)
    : actions_(actions)
    , folders_(std::move(folders))
{
    setTitle(TRANS("Settings"));

    styleText(takesHeading_, theme::labelFont(), theme::textPrimary, TRANS("Takes folder"));
    addAndMakeVisible(takesHeading_);
    styleText(folder_, theme::bodyFont(), theme::textSecondary, {});
    folder_.setComponentID("takesFolder");
    addAndMakeVisible(folder_);
    change_.setComponentID("changeFolder");
    change_.setButtonText(TRANS("Change..."));
    change_.setTitle(TRANS("Change the takes folder"));
    change_.setTooltip(TRANS("New takes go there; the ones you have stay where they are"));
    change_.onClick = [this] { chooseFolder(); };
    addAndMakeVisible(change_);
    useDefault_.setComponentID("defaultFolder");
    useDefault_.setButtonText(TRANS("Use default"));
    useDefault_.setTooltip(TRANS("The GuitarCam folder in your videos"));
    useDefault_.onClick = [this] { actions_.setTakesFolder({}); };
    addAndMakeVisible(useDefault_);

    styleText(syncHeading_, theme::labelFont(), theme::textPrimary, TRANS("Sync"));
    addAndMakeVisible(syncHeading_);
    styleText(help_, theme::bodyFont(), theme::textSecondary,
        TRANS("GuitarCam lines up sound and video by itself. Correct it only if a take shows a difference: "
              "clap in front of the camera and compare. A positive value moves the video (or the "
              "instrument) earlier. It applies to the takes you record from now on."));
    addAndMakeVisible(help_);

    styleSlider(camera_, cameraLabel_, TRANS("Camera correction"));
    camera_.setComponentID("cameraOffset");
    camera_.onValueChange = [this] { actions_.setCameraOffsetMs(camera_.getValue()); };
    addAndMakeVisible(cameraLabel_);
    addAndMakeVisible(camera_);

    styleSlider(instrument_, instrumentLabel_, TRANS("Instrument correction"));
    instrument_.setComponentID("instrumentOffset");
    instrument_.setTooltip(TRANS("For audio drivers that report a wrong latency"));
    instrument_.onValueChange = [this] { actions_.setInstrumentOffsetMs(instrument_.getValue()); };
    addAndMakeVisible(instrumentLabel_);
    addAndMakeVisible(instrument_);

    styleText(logsHeading_, theme::labelFont(), theme::textPrimary, TRANS("If something goes wrong"));
    addAndMakeVisible(logsHeading_);
    styleText(logsHelp_, theme::bodyFont(), theme::textSecondary,
        TRANS("The newest file in the logs folder says what happened. It stays on this computer."));
    addAndMakeVisible(logsHelp_);
    openLogs_.setComponentID("openLogs");
    openLogs_.setButtonText(TRANS("Open logs"));
    openLogs_.onClick = [this] { ::juce::File{pathText(folders_.logs)}.startAsProcess(); };
    addAndMakeVisible(openLogs_);

    styleText(aboutHeading_, theme::labelFont(), theme::textPrimary, TRANS("About"));
    addAndMakeVisible(aboutHeading_);
    styleText(about_, theme::bodyFont(), theme::textSecondary,
        TRANS(
            "{version}, created by Ruben. Free software under the GNU AGPLv3, without any warranty.\n"
            "VST is a registered trademark and ASIO is a trademark and software of Steinberg Media Technologies GmbH.")
            .replace("{version}", version));
    about_.setComponentID("about");
    addAndMakeVisible(about_);
    openLicences_.setComponentID("openLicences");
    openLicences_.setButtonText(TRANS("Licences"));
    openLicences_.setTooltip(TRANS("Licences of GuitarCam and of the software it uses"));
    openLicences_.onClick = [this] { ::juce::File{pathText(folders_.licences)}.startAsProcess(); };
    addAndMakeVisible(openLicences_);

    setSize(width, height);
}

void SettingsView::show(const application::AppState& state)
{
    if (state.recording.takesFolder != takesFolder_) {
        takesFolder_ = state.recording.takesFolder;
        folder_.setText(pathText(takesFolder_), ::juce::dontSendNotification);
        folder_.setTooltip(pathText(takesFolder_)); // a long path is cut on screen
    }
    const bool hasCamera = state.camera.status != application::CameraStatus::Off;
    camera_.setEnabled(hasCamera);
    camera_.setTooltip(hasCamera ? TRANS("Remembered for this camera") : TRANS("Choose a camera first"));
    setValue(camera_, state.recording.cameraOffsetMs);
    setValue(instrument_, state.recording.instrumentOffsetMs);
}

void SettingsView::chooseFolder()
{
    chooser_ = std::make_unique<::juce::FileChooser>(
        TRANS("Choose where to save your takes"), ::juce::File{pathText(takesFolder_)});
    chooser_->launchAsync(::juce::FileBrowserComponent::openMode | ::juce::FileBrowserComponent::canSelectDirectories,
        [this](const ::juce::FileChooser& chooser) {
            const auto folder = chooser.getResult();
            if (folder != ::juce::File{}) {
                actions_.setTakesFolder(folder.getFullPathName().toStdString());
            }
        });
}

void SettingsView::paint(::juce::Graphics& g)
{
    g.fillAll(theme::surface);
}

void SettingsView::resized()
{
    auto area = getLocalBounds().reduced(theme::space4);
    takesHeading_.setBounds(area.removeFromTop(headingHeight));
    folder_.setBounds(area.removeFromTop(theme::space6));
    auto buttons = area.removeFromTop(theme::controlHeight);
    change_.setBounds(buttons.removeFromLeft(theme::buttonWidth));
    buttons.removeFromLeft(theme::space2);
    useDefault_.setBounds(buttons.removeFromLeft(theme::buttonWidth));
    area.removeFromTop(theme::space6);

    syncHeading_.setBounds(area.removeFromTop(headingHeight));
    help_.setBounds(area.removeFromTop(syncHelpHeight));
    cameraLabel_.setBounds(area.removeFromTop(theme::space6));
    camera_.setBounds(area.removeFromTop(theme::controlHeight));
    instrumentLabel_.setBounds(area.removeFromTop(theme::space6));
    instrument_.setBounds(area.removeFromTop(theme::controlHeight));
    area.removeFromTop(theme::space6);

    logsHeading_.setBounds(area.removeFromTop(headingHeight));
    logsHelp_.setBounds(area.removeFromTop(logsHelpHeight));
    openLogs_.setBounds(area.removeFromTop(theme::controlHeight).removeFromLeft(theme::buttonWidth));
    area.removeFromTop(theme::space6);

    aboutHeading_.setBounds(area.removeFromTop(headingHeight));
    about_.setBounds(area.removeFromTop(aboutHeight));
    openLicences_.setBounds(area.removeFromTop(theme::controlHeight).removeFromLeft(theme::buttonWidth));
}

} // namespace gc::adapters
