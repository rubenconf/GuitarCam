// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/PluginScanProtocol.h"

namespace gc::adapters::scanprotocol {

namespace {

constexpr const char* listTag = "PLUGINS";

} // namespace

::juce::MemoryBlock encodeRequest(const Request& request)
{
    ::juce::MemoryBlock block;
    ::juce::MemoryOutputStream stream{block, false};
    stream.writeString(request.formatName);
    stream.writeString(request.file);
    stream.flush();
    return block;
}

Request decodeRequest(const ::juce::MemoryBlock& message)
{
    ::juce::MemoryInputStream stream{message, false};
    Request request;
    request.formatName = stream.readString();
    request.file = stream.readString();
    return request;
}

::juce::MemoryBlock encodeResponse(const ::juce::OwnedArray<::juce::PluginDescription>& found)
{
    ::juce::XmlElement list{listTag};
    for (const auto* description : found) {
        list.addChildElement(description->createXml().release());
    }
    const auto text = list.toString();
    return {text.toRawUTF8(), text.getNumBytesAsUTF8()};
}

std::optional<std::vector<::juce::PluginDescription>> decodeResponse(const ::juce::MemoryBlock& message)
{
    const auto xml = ::juce::parseXML(message.toString());
    if (xml == nullptr || !xml->hasTagName(listTag)) {
        return std::nullopt;
    }
    std::vector<::juce::PluginDescription> found;
    for (const auto* item : xml->getChildIterator()) {
        ::juce::PluginDescription description;
        if (description.loadFromXml(*item)) {
            found.push_back(description);
        }
    }
    return found;
}

} // namespace gc::adapters::scanprotocol
