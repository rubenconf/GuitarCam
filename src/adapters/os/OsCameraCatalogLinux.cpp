// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/os/OsCameraCatalog.h"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace gc::adapters {

// The V4L2 API returns sizes and frame intervals in unions selected by a `type` field, which this file checks first.
// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)

namespace {

/// Closes the descriptor when it goes out of scope.
class Descriptor {
public:
    explicit Descriptor(int fd) noexcept
        : fd_{fd}
    {}
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    Descriptor(Descriptor&&) = delete;
    Descriptor& operator=(Descriptor&&) = delete;
    ~Descriptor()
    {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }
    [[nodiscard]] int get() const noexcept { return fd_; }

private:
    int fd_;
};

/// `ioctl`, retried when a signal interrupts it.
template <typename Argument>
bool query(int fd, unsigned long request, Argument& argument) // NOLINT(google-runtime-int): ioctl's own type
{
    int result = 0;
    do {
        result = ::ioctl(fd, request, &argument); // NOLINT(cppcoreguidelines-pro-type-vararg): the V4L2 API
    } while (result == -1 && errno == EINTR);
    return result == 0;
}

std::string fourcc(std::uint32_t code)
{
    std::string text;
    for (int shift = 0; shift < 32; shift += 8) {
        const auto c = static_cast<char>((code >> static_cast<unsigned>(shift)) & 0xFFU);
        if (c != ' ' && c != '\0') {
            text.push_back(c);
        }
    }
    return text;
}

video::PixelFormat pixelFormat(std::uint32_t code)
{
    switch (code) {
    case V4L2_PIX_FMT_MJPEG:
    case V4L2_PIX_FMT_JPEG: return video::PixelFormat::Mjpeg;
    case V4L2_PIX_FMT_YUYV: return video::PixelFormat::Yuyv422;
    case V4L2_PIX_FMT_NV12: return video::PixelFormat::Nv12;
    case V4L2_PIX_FMT_H264: return video::PixelFormat::H264;
    default: return video::PixelFormat::Other;
    }
}

/// Frame rates for one size: a frame interval of n/d seconds is d/n frames per second. Stepwise ranges give their ends.
std::vector<video::FrameRate> frameRates(int fd, std::uint32_t format, std::uint32_t width, std::uint32_t height)
{
    std::vector<video::FrameRate> rates;
    v4l2_frmivalenum interval{};
    interval.pixel_format = format;
    interval.width = width;
    interval.height = height;
    for (interval.index = 0; query(fd, VIDIOC_ENUM_FRAMEINTERVALS, interval); ++interval.index) {
        if (interval.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
            rates.push_back({.numerator = interval.discrete.denominator, .denominator = interval.discrete.numerator});
            continue;
        }
        const auto& range = interval.stepwise;
        rates.push_back({.numerator = range.min.denominator, .denominator = range.min.numerator});
        rates.push_back({.numerator = range.max.denominator, .denominator = range.max.numerator});
        break;
    }
    return rates;
}

std::vector<video::CameraMode> modes(int fd)
{
    std::vector<video::CameraMode> result;
    v4l2_fmtdesc description{};
    description.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    for (description.index = 0; query(fd, VIDIOC_ENUM_FMT, description); ++description.index) {
        const auto format = description.pixelformat;
        const auto addSize = [&](std::uint32_t width, std::uint32_t height) {
            for (const auto& rate : frameRates(fd, format, width, height)) {
                result.push_back({.width = width,
                    .height = height,
                    .fps = rate.reduced(),
                    .format = pixelFormat(format),
                    .formatName = fourcc(format)});
            }
        };
        v4l2_frmsizeenum size{};
        size.pixel_format = format;
        for (size.index = 0; query(fd, VIDIOC_ENUM_FRAMESIZES, size); ++size.index) {
            if (size.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                addSize(size.discrete.width, size.discrete.height);
                continue;
            }
            addSize(size.stepwise.max_width, size.stepwise.max_height); // a range: its largest and smallest sizes
            addSize(size.stepwise.min_width, size.stepwise.min_height);
            break;
        }
    }
    return result;
}

/// The N of /dev/videoN, for ordering; -1 for other names.
int deviceNumber(const std::filesystem::path& path)
{
    const auto name = path.filename().string();
    constexpr std::string_view prefix = "video";
    int number = -1;
    if (name.starts_with(prefix)) {
        const std::string_view digits = std::string_view{name}.substr(prefix.size());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic): from_chars takes a [first, last) range
        std::from_chars(digits.data(), digits.data() + digits.size(), number);
    }
    return number;
}

} // namespace

Expected<std::vector<video::CameraDevice>> OsCameraCatalog::list()
{
    std::error_code error;
    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator{"/dev", error}) {
        if (deviceNumber(entry.path()) >= 0) {
            paths.push_back(entry.path());
        }
    }
    if (error) {
        return std::unexpected(
            Error{.code = ErrorCode::Unavailable, .message = "Cannot list /dev", .context = error.message()});
    }
    std::ranges::sort(paths, {}, deviceNumber);

    std::vector<video::CameraDevice> devices;
    for (const auto& path : paths) {
        const Descriptor fd{
            ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC)}; // NOLINT(cppcoreguidelines-pro-type-vararg)
        if (fd.get() < 0) {
            continue; // busy nodes still open; this one is not ours to read (permissions) or vanished
        }
        v4l2_capability capability{};
        if (!query(fd.get(), VIDIOC_QUERYCAP, capability)) {
            continue;
        }
        const auto caps =
            (capability.capabilities & V4L2_CAP_DEVICE_CAPS) != 0 ? capability.device_caps : capability.capabilities;
        if ((caps & V4L2_CAP_VIDEO_CAPTURE) == 0) {
            continue; // metadata or output nodes of the same camera
        }
        auto found = modes(fd.get());
        if (found.empty()) {
            continue;
        }
        const auto* card =
            reinterpret_cast<const char*>(capability.card); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        devices.push_back({.id = path.string(),
            .name = std::string{card, ::strnlen(card, sizeof(capability.card))},
            .modes = std::move(found)});
    }
    return devices;
}

// NOLINTEND(cppcoreguidelines-pro-type-union-access)

} // namespace gc::adapters
