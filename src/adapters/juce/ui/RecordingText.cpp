// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/RecordingText.h"

#include "adapters/juce/ui/CameraText.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gc::adapters {

namespace {

::juce::String number(std::uint64_t value)
{
    return ::juce::String{static_cast<::juce::int64>(value)};
}

::juce::String twoDigits(int value)
{
    return ::juce::String{value}.paddedLeft('0', 2);
}

} // namespace

::juce::String describeElapsed(double seconds)
{
    const auto total = static_cast<int>(std::floor(std::max(seconds, 0.0)));
    const int hours = total / 3600;
    const int minutes = (total / 60) % 60;
    const auto rest = ":" + twoDigits(total % 60);
    return hours > 0 ? ::juce::String{hours} + ":" + twoDigits(minutes) + rest : ::juce::String{minutes} + rest;
}

RecordingHealth describeHealth(const application::RecordingState& recording)
{
    ::juce::StringArray parts;
    if (recording.droppedAudioFrames > 0) {
        parts.add(TRANS("{count} sound samples lost").replace("{count}", number(recording.droppedAudioFrames)));
    }
    if (recording.droppedVideoFrames > 0) {
        parts.add(TRANS("{count} video frames lost").replace("{count}", number(recording.droppedVideoFrames)));
    }
    return {.text = parts.joinIntoString(utf8(middleDot)), .problem = !parts.isEmpty()};
}

::juce::String describeSilentTake(const application::AppState& state)
{
    const bool deviceRuns = state.audio.status == application::AudioDeviceStatus::Running;
    if (!deviceRuns || state.track.input != audio::InputSource::none()) {
        return {};
    }
    return state.backing.status == application::BackingStatus::Ready
        ? TRANS("No input chosen: the take will have only the song")
        : TRANS("No input chosen: the take will be silent");
}

RecordingProblemText describeRecordingProblem(const application::RecordingProblem& problem)
{
    using Kind = application::RecordingProblem::Kind;
    const bool diskFull = problem.error.code == ErrorCode::ResourceExhausted;
    switch (problem.kind) {
    case Kind::NotStarted:
        return {.heading = TRANS("The take did not start"),
            .message = diskFull ? TRANS("There is not enough free space on the disk of your takes. Free some space and "
                                        "press Record again.")
                                : TRANS("GuitarCam could not create the take's files. Check that you may write in the "
                                        "takes folder or choose another one in Settings, then press Record again.")};
    case Kind::AudioStopped:
        return {.heading = TRANS("The audio device stopped during the take"),
            .message = TRANS("What was recorded until then is kept. Check the cable or the device's settings.")};
    case Kind::EndedEarly:
        return {.heading = TRANS("The take ended early"),
            .message = diskFull
                ? TRANS("The disk is almost full. What was recorded until then is kept; free some space before the "
                        "next take.")
                : TRANS("GuitarCam could not write the take's files. What was recorded until then is kept.")};
    case Kind::VideoCutShort:
        return {.heading = TRANS("The phone stopped sending during the take"),
            .message = TRANS("The sound is whole, and the video shows what had arrived. Keep the page open and the "
                             "screen on until the take is finished.")};
    case Kind::Empty:
        return {.heading = TRANS("Nothing was recorded"),
            .message = TRANS("The take stopped before any sound arrived. Check that your audio device is running.")};
    case Kind::NotFinalized: break;
    }
    if (problem.error.code == ErrorCode::NotFound) {
        return {.heading = TRANS("The video could not be made: ffmpeg is missing"),
            .message = TRANS("Your take is safe. Extract the whole GuitarCam ZIP again and start it: it will offer to "
                             "finish the take.")};
    }
    return {.heading = TRANS("The video could not be made"),
        .message =
            TRANS("The take's sound and video are kept in its folder. The log says what happened: Settings opens it.")};
}

::juce::String pathText(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return ::juce::String{text.c_str()};
}

::juce::String takeName(const std::filesystem::path& folder)
{
    return pathText(folder.filename());
}

::juce::String lockedTooltip()
{
    return TRANS("Not while recording: stop the take first");
}

} // namespace gc::adapters
