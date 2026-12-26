# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

{
  description = "GuitarCam - development environment (Linux). Windows builds use MSVC.";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      devShells = forAllSystems (pkgs:
        let
          # Libraries JUCE loads at runtime with dlopen (X11, JACK through PipeWire).
          runtimeLibs = with pkgs; [
            libx11 libxext libxrandr libxinerama
            libxcursor libxrender libxcomposite libxi
            alsa-lib freetype fontconfig
            pipewire.jack
          ];

          # Free native VST3 plugins to develop with (Neural DSP has no Linux build).
          testPlugins = with pkgs; [ surge-xt dragonfly-reverb ];

          mkGuitarCamShell = { extraPackages ? [ ], vst3Plugins ? [ ] }: pkgs.mkShell {
            # Build tools and developer tooling.
            packages = with pkgs; [
              cmake ninja pkg-config ccache mold
              clang-tools # clang-format, clang-tidy, clangd
              gitleaks    # secret scan in tools/verify
              git
              util-linux  # flock: one tools/verify at a time
              ffmpeg      # ffmpeg/ffprobe executables (recorder + integration tests)
              xvfb-run    # virtual display for the tests that open windows (build servers have no display)
            ] ++ extraPackages ++ vst3Plugins;

            # Libraries the app links against (exposed through pkg-config).
            # libjack2 only provides <jack/jack.h> for JUCE_JACK; at runtime libjack comes from PipeWire (LD_LIBRARY_PATH first).
            buildInputs = runtimeLibs ++ (with pkgs; [ ffmpeg libjack2 ]);

            # Nix's compiler wrapper adds -fno-strict-overflow by default, which defines signed overflow: UBSan then cannot
            # report it and the Linux build would not match MSVC's semantics.
            hardeningDisable = [ "strictoverflow" ];

            LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath runtimeLibs;
            VST3_PATH = pkgs.lib.concatMapStringsSep ":" (p: "${p}/lib/vst3") vst3Plugins;
            FONTCONFIG_FILE = pkgs.makeFontsConf { fontDirectories = [ pkgs.dejavu_fonts pkgs.inter ]; };

            shellHook = ''
              echo "GuitarCam dev shell: cmake $(cmake --version | head -1 | cut -d' ' -f3), $(c++ --version | head -1)"
            '';
          };
        in
        {
          # Local development: debugger, GitHub CLI, camera tools and test plugins.
          default = mkGuitarCamShell {
            extraPackages = with pkgs; [ gdb gh v4l-utils ];
            vst3Plugins = testPlugins;
          };

          # CI: same toolchain and libraries, nothing interactive (`nix develop .#ci`).
          ci = mkGuitarCamShell { };
        });
    };
}
