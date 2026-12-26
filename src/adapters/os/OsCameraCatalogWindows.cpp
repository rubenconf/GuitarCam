// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/os/OsCameraCatalog.h"

// DirectShow camera enumeration: devices of CLSID_VideoInputDeviceCategory and the media types of their
// capture pin.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h first: the DirectShow and COM headers need its types.
#include <dshow.h>
#include <dvdmedia.h> // VIDEOINFOHEADER2
#include <objbase.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gc::adapters {

namespace {

using Microsoft::WRL::ComPtr;

/// Initialises COM for this thread when it is not yet (JUCE's message thread usually has already).
class ComScope {
public:
    ComScope() noexcept
        : result_{::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)}
    {}
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    ComScope(ComScope&&) = delete;
    ComScope& operator=(ComScope&&) = delete;
    ~ComScope()
    {
        if (SUCCEEDED(result_)) {
            ::CoUninitialize();
        }
    }
    [[nodiscard]] bool usable() const noexcept { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }

private:
    HRESULT result_;
};

std::string utf8(const wchar_t* text)
{
    if (text == nullptr) {
        return {};
    }
    const int size = ::WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string result(static_cast<std::size_t>(size - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return result;
}

std::string friendlyName(IMoniker& moniker)
{
    ComPtr<IPropertyBag> properties;
    if (FAILED(moniker.BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&properties)))) {
        return {};
    }
    VARIANT value;
    ::VariantInit(&value);
    std::string name;
    if (SUCCEEDED(properties->Read(L"FriendlyName", &value, nullptr)) && value.vt == VT_BSTR) {
        name = utf8(value.bstrVal);
    }
    ::VariantClear(&value);
    return name;
}

/// FFmpeg's dshow input accepts a device's moniker display name with ':' replaced by '_' (its "alternative name"),
/// which stays distinct for two cameras of the same model.
std::string uniqueName(IMoniker& moniker)
{
    LPOLESTR display = nullptr;
    if (FAILED(moniker.GetDisplayName(nullptr, nullptr, &display))) {
        return {};
    }
    auto name = utf8(display);
    ::CoTaskMemFree(display);
    std::ranges::replace(name, ':', '_');
    return name;
}

void freeMediaType(AM_MEDIA_TYPE* type)
{
    if (type == nullptr) {
        return;
    }
    if (type->cbFormat != 0) {
        ::CoTaskMemFree(type->pbFormat);
    }
    if (type->pUnk != nullptr) {
        type->pUnk->Release();
    }
    ::CoTaskMemFree(type);
}

std::string fourccName(DWORD code)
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

constexpr DWORD makeFourcc(char a, char b, char c, char d)
{
    return static_cast<DWORD>(static_cast<unsigned char>(a)) |
        (static_cast<DWORD>(static_cast<unsigned char>(b)) << 8U) |
        (static_cast<DWORD>(static_cast<unsigned char>(c)) << 16U) |
        (static_cast<DWORD>(static_cast<unsigned char>(d)) << 24U);
}

/// Name and kind of a media subtype. FOURCC subtypes keep the code in Data1; RGB subtypes are named by their GUID.
std::pair<video::PixelFormat, std::string> format(const GUID& subtype)
{
    if (subtype == MEDIASUBTYPE_RGB24) {
        return {video::PixelFormat::Other, "RGB24"};
    }
    if (subtype == MEDIASUBTYPE_RGB32) {
        return {video::PixelFormat::Other, "RGB32"};
    }
    const DWORD code = subtype.Data1;
    switch (code) {
    case makeFourcc('M', 'J', 'P', 'G'): return {video::PixelFormat::Mjpeg, "MJPG"};
    case makeFourcc('Y', 'U', 'Y', '2'):
    case makeFourcc('Y', 'U', 'Y', 'V'): return {video::PixelFormat::Yuyv422, fourccName(code)};
    case makeFourcc('N', 'V', '1', '2'): return {video::PixelFormat::Nv12, "NV12"};
    case makeFourcc('H', '2', '6', '4'): return {video::PixelFormat::H264, "H264"};
    default: return {video::PixelFormat::Other, fourccName(code)};
    }
}

/// A rate from a frame duration in 100 ns units.
video::FrameRate rateFromInterval(REFERENCE_TIME interval)
{
    if (interval <= 0 || interval > 0xFFFFFFFFLL) {
        return {};
    }
    return video::FrameRate{.numerator = 10'000'000U, .denominator = static_cast<std::uint32_t>(interval)}.reduced();
}

/// The capture pin's stream configuration (the first output pin that offers one).
ComPtr<IAMStreamConfig> streamConfig(IBaseFilter& filter)
{
    ComPtr<IEnumPins> pins;
    if (FAILED(filter.EnumPins(&pins))) {
        return nullptr;
    }
    ComPtr<IPin> pin;
    while (pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION direction{};
        ComPtr<IAMStreamConfig> config;
        if (SUCCEEDED(pin->QueryDirection(&direction)) && direction == PINDIR_OUTPUT && SUCCEEDED(pin.As(&config))) {
            return config;
        }
        pin.Reset();
    }
    return nullptr;
}

std::vector<video::CameraMode> modes(IAMStreamConfig& config)
{
    std::vector<video::CameraMode> result;
    int count = 0;
    int size = 0;
    if (FAILED(config.GetNumberOfCapabilities(&count, &size)) ||
        static_cast<std::size_t>(size) != sizeof(VIDEO_STREAM_CONFIG_CAPS)) {
        return result;
    }
    for (int i = 0; i < count; ++i) {
        AM_MEDIA_TYPE* type = nullptr;
        VIDEO_STREAM_CONFIG_CAPS caps{};
        if (FAILED(config.GetStreamCaps(
                i, &type, reinterpret_cast<BYTE*>(&caps)))) { // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            continue;
        }
        const BITMAPINFOHEADER* header = nullptr;
        REFERENCE_TIME average = 0;
        if (type->formattype == FORMAT_VideoInfo && type->cbFormat >= sizeof(VIDEOINFOHEADER)) {
            const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(
                type->pbFormat); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            header = &info->bmiHeader;
            average = info->AvgTimePerFrame;
        } else if (type->formattype == FORMAT_VideoInfo2 && type->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
            const auto* info = reinterpret_cast<const VIDEOINFOHEADER2*>(
                type->pbFormat); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            header = &info->bmiHeader;
            average = info->AvgTimePerFrame;
        }
        if (header != nullptr && header->biWidth > 0 && header->biHeight != 0) {
            const auto [kind, name] = format(type->subtype);
            std::vector<video::FrameRate> rates{rateFromInterval(average), rateFromInterval(caps.MinFrameInterval)};
            for (const auto& rate : rates) {
                const video::CameraMode mode{.width = static_cast<std::uint32_t>(header->biWidth),
                    .height = static_cast<std::uint32_t>(header->biHeight < 0 ? -header->biHeight : header->biHeight),
                    .fps = rate,
                    .format = kind,
                    .formatName = name};
                if (rate.numerator != 0 && !std::ranges::contains(result, mode)) {
                    result.push_back(mode);
                }
            }
        }
        freeMediaType(type);
    }
    return result;
}

} // namespace

Expected<std::vector<video::CameraDevice>> OsCameraCatalog::list()
{
    const ComScope com;
    if (!com.usable()) {
        return std::unexpected(Error{.code = ErrorCode::Unavailable, .message = "COM is not available", .context = {}});
    }
    ComPtr<ICreateDevEnum> enumerator;
    if (FAILED(::CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&enumerator)))) {
        return std::unexpected(Error{
            .code = ErrorCode::Unavailable, .message = "DirectShow device enumerator unavailable", .context = {}});
    }
    std::vector<video::CameraDevice> devices;
    ComPtr<IEnumMoniker> monikers;
    if (enumerator->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &monikers, 0) != S_OK) {
        return devices; // S_FALSE: no camera
    }
    ComPtr<IMoniker> moniker;
    while (monikers->Next(1, &moniker, nullptr) == S_OK) {
        ComPtr<IBaseFilter> filter;
        if (SUCCEEDED(moniker->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&filter)))) {
            if (const auto config = streamConfig(*filter.Get())) {
                auto found = modes(*config.Get());
                auto id = uniqueName(*moniker.Get());
                if (!found.empty() && !id.empty()) {
                    devices.push_back(
                        {.id = std::move(id), .name = friendlyName(*moniker.Get()), .modes = std::move(found)});
                }
            }
        }
        moniker.Reset();
    }
    return devices;
}

} // namespace gc::adapters
