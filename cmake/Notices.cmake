# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# THIRD_PARTY_NOTICES.txt: the licence texts of everything compiled into the app, read from the pinned sources themselves.
# Written at configure time on every platform, so a library that moves its licence file fails the build, not the release.
# When a dependency is added: a line here (JUCE's vendored libraries are listed in its JUCE.spdx.json).

set(GC_THIRD_PARTY_NOTICES "${CMAKE_BINARY_DIR}/THIRD_PARTY_NOTICES.txt")

# gc_add_notice(<name and version> <licence file>)
function(gc_add_notice name file)
    if(NOT EXISTS "${file}")
        message(FATAL_ERROR "Notices: no licence file for ${name}: ${file}")
    endif()
    file(READ "${file}" text)
    string(REPEAT "=" 100 rule)
    file(APPEND "${GC_THIRD_PARTY_NOTICES}.new" "\n${rule}\n${name}\n${rule}\n\n${text}\n")
endfunction()

file(WRITE "${GC_THIRD_PARTY_NOTICES}.new" "GuitarCam ${PROJECT_VERSION}: third-party notices

GuitarCam is made with the JUCE ${GC_JUCE_TAG} framework, Copyright (c) Raw Material Software Limited (https://juce.com),
under the GNU AGPLv3, and with the ASIO SDK, (c) Steinberg Media Technologies GmbH, under the GNU GPLv3. Both licences allow
them to be combined under the AGPLv3, whose text is in GuitarCam-LICENSE.txt.
VST is a registered trademark of Steinberg Media Technologies GmbH.
ASIO is a trademark and software of Steinberg Media Technologies GmbH.

GuitarCam uses the FFmpeg libraries (https://ffmpeg.org) as separate DLLs under the LGPL, which you may replace with your own
build, and runs ffmpeg.exe, a separate program with x264 (https://www.videolan.org/developers/x264.html), under the GPL.
Their licences are in FFmpeg-libraries-LICENSE.txt and ffmpeg-exe-LICENSE.txt, and those of the MinGW-w64 runtime they
contain in the folder MinGW-w64-runtime. Their complete source, and the script that built them, is in FFmpeg-source.zip.

The libraries below are part of GuitarCam.exe.
")

set(juce_modules "${juce_SOURCE_DIR}/modules")
set(juce_codecs "${juce_modules}/juce_audio_formats/codecs")
set(juce_graphics "${juce_modules}/juce_graphics")
gc_add_notice("Inter font 4.1" "${PROJECT_SOURCE_DIR}/resources/fonts/Inter-OFL.txt")
gc_add_notice("SPSCQueue ${GC_SPSCQUEUE_TAG}" "${spscqueue_SOURCE_DIR}/LICENSE")
gc_add_notice("reproc ${GC_REPROC_TAG}" "${reproc_SOURCE_DIR}/LICENSE")
gc_add_notice("cpp-httplib ${GC_HTTPLIB_TAG}" "${cpp-httplib_SOURCE_DIR}/LICENSE")
gc_add_notice("Mbed TLS ${GC_MBEDTLS_TAG} (used under the Apache License 2.0)" "${mbedtls_SOURCE_DIR}/LICENSE")
gc_add_notice("QR Code generator ${GC_QRCODEGEN_TAG}" "${qrcodegen_SOURCE_DIR}/Readme.markdown")
gc_add_notice("VST 3 SDK" "${juce_modules}/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt")
gc_add_notice("zlib" "${juce_modules}/juce_core/zip/zlib/LICENSE")
gc_add_notice("FLAC" "${juce_codecs}/flac/Flac Licence.txt")
gc_add_notice("libogg" "${juce_codecs}/ogg/COPYING")
gc_add_notice("libvorbis" "${juce_codecs}/vorbis/COPYING")
gc_add_notice("Opus" "${juce_codecs}/opus/opus/COPYING")
gc_add_notice("opusfile" "${juce_codecs}/opus/opusfile/COPYING")
gc_add_notice("libopusenc" "${juce_codecs}/opus/libopusenc/COPYING")
gc_add_notice("HarfBuzz" "${juce_graphics}/fonts/harfbuzz/COPYING")
gc_add_notice("SheenBidi" "${juce_graphics}/unicode/sheenbidi/LICENSE")
gc_add_notice("LunaSVG" "${juce_graphics}/drawables/lunasvg/LICENSE")
gc_add_notice("PlutoVG" "${juce_graphics}/drawables/lunasvg/plutovg/LICENSE")
gc_add_notice("libpng" "${juce_graphics}/image_formats/pnglib/LICENSE")
gc_add_notice("libwebp" "${juce_graphics}/image_formats/libwebp/COPYING")
gc_add_notice("Independent JPEG Group's library (this software is based in part on its work)"
    "${juce_graphics}/image_formats/jpglib/README")

file(RENAME "${GC_THIRD_PARTY_NOTICES}.new" "${GC_THIRD_PARTY_NOTICES}")
