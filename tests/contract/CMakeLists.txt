# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Port contract suites: one suite per port, run against the fake and every adapter.
gc_add_tests(contract_log_sink
    SOURCES
        log_sink/LogSinkContractTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_test_support gc_juce_runtime gc_juce)

gc_add_tests(contract_document_store
    SOURCES
        document_store/DocumentStoreContractTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_test_support gc_juce_store gc_juce)

gc_add_tests(contract_audio_device
    SOURCES
        audio_device/AudioDeviceContractTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_test_support gc_juce_audio_device gc_juce)

gc_add_tests(contract_plugin_instance
    SOURCES
        plugin_instance/PluginInstanceContractTests.cpp
        ../support/AllocationGuard.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_test_support gc_juce_plugin_host gc_juce)

gc_add_tests(contract_camera_catalog
    SOURCES
        camera_catalog/CameraCatalogContractTests.cpp
    LINKS gc_test_support gc_os)
