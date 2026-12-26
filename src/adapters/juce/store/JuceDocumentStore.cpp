// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/store/JuceDocumentStore.h"

#include <chrono>
#include <format>
#include <memory>
#include <utility>

namespace gc::adapters {

namespace {

::juce::String toJuce(std::string_view text)
{
    return ::juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

session::Document toDocument(const ::juce::XmlElement& element)
{
    session::Document document{.type = element.getTagName().toStdString(), .attributes = {}, .children = {}};
    for (int i = 0; i < element.getNumAttributes(); ++i) {
        document.attributes.emplace_back(
            element.getAttributeName(i).toStdString(), element.getAttributeValue(i).toStdString());
    }
    for (const auto* child : element.getChildIterator()) {
        if (!child->isTextElement()) {
            document.children.push_back(toDocument(*child));
        }
    }
    return document;
}

/// Builds the XML tree, or returns the first type or attribute name that is not a valid XML name.
Expected<std::unique_ptr<::juce::XmlElement>> toXml(const session::Document& document)
{
    const auto invalid = [](const std::string& name) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
            .message = std::format("'{}' is not a valid document name", name),
            .context = name});
    };
    if (!::juce::XmlElement::isValidXmlName(toJuce(document.type))) {
        return invalid(document.type);
    }
    auto element = std::make_unique<::juce::XmlElement>(toJuce(document.type));
    for (const auto& [name, value] : document.attributes) {
        if (!::juce::XmlElement::isValidXmlName(toJuce(name))) {
            return invalid(name);
        }
        element->setAttribute(::juce::Identifier{toJuce(name)}, toJuce(value));
    }
    for (const auto& child : document.children) {
        auto childElement = toXml(child);
        if (!childElement) {
            return childElement;
        }
        element->addChildElement(childElement->release());
    }
    return element;
}

Error fileError(ErrorCode code, std::string message, const ::juce::File& file)
{
    return Error{.code = code, .message = std::move(message), .context = file.getFullPathName().toStdString()};
}

} // namespace

JuceDocumentStore::JuceDocumentStore(::juce::File directory)
    : directory_{std::move(directory)}
{}

Expected<session::Document> JuceDocumentStore::load(std::string_view name)
{
    const auto file = fileFor(name);
    if (!file.existsAsFile()) {
        return std::unexpected(fileError(ErrorCode::NotFound, "no stored document", file));
    }
    // JUCE's parser accepts a file cut off inside the root's opening tag (e.g. `<Settings a="1"`) without an
    // error, so a document that does not end with '>' is rejected first.
    const auto text = file.loadFileAsString();
    const auto xml = text.trimEnd().endsWithChar('>') ? ::juce::parseXML(text) : nullptr;
    if (xml == nullptr) {
        return std::unexpected(fileError(ErrorCode::DataLoss, "the file is not readable XML", file));
    }
    return toDocument(*xml);
}

Expected<void> JuceDocumentStore::save(std::string_view name, const session::Document& document)
{
    auto xml = toXml(document);
    if (!xml) {
        return std::unexpected(std::move(xml.error()));
    }
    const auto file = fileFor(name);
    if (const auto created = directory_.createDirectory(); created.failed()) {
        return std::unexpected(fileError(ErrorCode::Unavailable, created.getErrorMessage().toStdString(), directory_));
    }
    if (!(*xml)->writeTo(file)) {
        return std::unexpected(fileError(ErrorCode::Unavailable, "could not write the file", file));
    }
    return {};
}

Expected<std::string> JuceDocumentStore::moveAside(std::string_view name)
{
    const auto file = fileFor(name);
    // UTC with no ':' so the name is valid on Windows; a number is added if a backup with that time exists.
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto prefix = std::format("{}.bak-{:%Y%m%dT%H%M%SZ}", file.getFileName().toStdString(), now);
    const auto backup = directory_.getNonexistentChildFile(toJuce(prefix), {}, false);
    if (!file.moveFileTo(backup)) {
        return std::unexpected(fileError(ErrorCode::Unavailable, "could not move the file aside", file));
    }
    return backup.getFileName().toStdString();
}

::juce::File JuceDocumentStore::fileFor(std::string_view name) const
{
    return directory_.getChildFile(toJuce(std::string{name} + ".xml"));
}

} // namespace gc::adapters
