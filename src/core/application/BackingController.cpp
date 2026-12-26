// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/BackingController.h"

#include "core/application/SessionMapping.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <stop_token>
#include <thread>
#include <utility>

namespace gc::application {

namespace {

/// The loudest sample of each of `waveformColumns` equal parts, both sides together.
std::vector<float> waveformOf(const audio::BackingAudio& song)
{
    const std::size_t frames = song.left.size();
    std::vector<float> columns(std::min(BackingController::waveformColumns, frames), 0.0F);
    for (std::size_t column = 0; column < columns.size(); ++column) {
        const std::size_t first = column * frames / columns.size();
        const std::size_t count = ((column + 1) * frames / columns.size()) - first;
        for (const auto* side : {&song.left, &song.right}) {
            for (const float sample : std::span{*side}.subspan(first, count)) {
                columns[column] = std::max(columns[column], std::abs(sample));
            }
        }
    }
    return columns;
}

} // namespace

/// One load on its own thread; destroying it cancels it.
struct BackingController::Job {
    struct Loaded {
        std::unique_ptr<audio::BackingAudio> song;
        std::shared_ptr<const std::vector<float>> waveform;
    };

    Job(const audio::BackingLoader& loader, std::filesystem::path file, double sampleRate)
        : rate(sampleRate)
        , thread([this, &loader, path = std::move(file)](const std::stop_token& stop) {
            result = loader.load(path, rate, stop).transform([](audio::BackingAudio song) {
                auto waveform = std::make_shared<const std::vector<float>>(waveformOf(song));
                return Loaded{
                    .song = std::make_unique<audio::BackingAudio>(std::move(song)), .waveform = std::move(waveform)};
            });
            done.store(true, std::memory_order_release);
        })
    {}

    double rate;
    Expected<Loaded> result{std::unexpected(Error{})}; // the thread's until `done`
    std::atomic<bool> done{false};
    std::jthread thread; // last: it uses the members above
};

BackingController::BackingController(const audio::BackingLoader& loader, audio::AudioEngine& engine, Log& log)
    : loader_(loader)
    , engine_(engine)
    , log_(log)
{}

BackingController::~BackingController() = default;

void BackingController::choose(std::filesystem::path file, double playheadSeconds)
{
    remove();
    file_ = std::move(file);
    playhead_ = std::isfinite(playheadSeconds) ? std::max(playheadSeconds, 0.0) : 0.0;
    if (!file_.empty()) {
        load();
    }
}

void BackingController::remove()
{
    job_.reset();
    engine_.setBacking(nullptr);
    file_.clear();
    playhead_ = 0.0;
    loadedRate_ = 0.0;
    duration_ = 0.0;
    waveform_.reset();
    problem_.reset();
}

void BackingController::load()
{
    engine_.stopBacking();
    problem_.reset();
    job_.reset(); // before the new one starts
    job_ = std::make_unique<Job>(loader_, file_, wantedRate());
}

void BackingController::finishLoading()
{
    const auto job = std::move(job_);
    if (!job->result) {
        problem_ = std::move(job->result.error());
        log_.warn("The backing track did not load ({}: {} {})", toString(problem_->code), problem_->message,
            problem_->context);
        engine_.setBacking(nullptr);
        loadedRate_ = 0.0;
        return;
    }
    auto& [song, waveform] = *job->result;
    loadedRate_ = song->sampleRate;
    duration_ = static_cast<double>(song->left.size()) / loadedRate_;
    waveform_ = std::move(waveform);
    playhead_ = std::min(playhead_, duration_);
    log_.info("Backing track loaded: {:.1f} s at {:.0f} Hz", duration_, loadedRate_);
    engine_.setBacking(std::move(song));
}

void BackingController::poll()
{
    if (job_ && job_->done.load(std::memory_order_acquire)) {
        finishLoading();
    }
    const double wanted = wantedRate();
    const double have = job_ ? job_->rate : loadedRate_;
    if (!file_.empty() && !problem_ && wanted > 0.0 && wanted != have) {
        load();
    }
}

bool BackingController::ready() const
{
    return !job_ && loadedRate_ > 0.0 && loadedRate_ == wantedRate();
}

void BackingController::setPlayhead(double seconds)
{
    if (!std::isfinite(seconds) || duration_ <= 0.0) {
        return;
    }
    playhead_ = std::clamp(seconds, 0.0, duration_);
    if (engine_.backingPosition()) {
        engine_.playBacking(std::llround(playhead_ * loadedRate_));
    }
}

void BackingController::togglePlayback()
{
    if (engine_.backingPosition()) {
        engine_.stopBacking();
    } else if (ready()) {
        engine_.playBacking(std::llround(playhead_ * loadedRate_));
    }
}

BackingState BackingController::state() const
{
    BackingState state;
    state.status = [this] {
        if (file_.empty()) {
            return BackingStatus::None;
        }
        if (job_) {
            return BackingStatus::Loading;
        }
        return problem_ ? BackingStatus::Failed : BackingStatus::Ready;
    }();
    state.name = toText(file_.filename());
    state.problem = problem_;
    state.durationSeconds = duration_;
    state.playheadSeconds = playhead_;
    if (const auto position = engine_.backingPosition(); position && loadedRate_ > 0.0) {
        state.positionSeconds = static_cast<double>(*position) / loadedRate_;
    }
    state.waveform = waveform_;
    return state;
}

} // namespace gc::application
