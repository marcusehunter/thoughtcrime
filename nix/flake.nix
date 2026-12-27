# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
{
  description = "Thoughtcrime cross-build environments (Windows, Android, Cardputer)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-24.11";
    nixpkgs-esp-dev.url = "github:mirrexagon/nixpkgs-esp-dev";
    nixpkgs-esp-dev.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs = { self, nixpkgs, nixpkgs-esp-dev }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };
    in {
      devShells.${system} = {
        # Stage 8: Windows cross-compilation (x86, x86_64, arm64 via llvm-mingw)
        windows-arm64 = pkgs.mkShell {
          packages = with pkgs; [ cmake ninja pkgsCross.aarch64-multiplatform.stdenv.cc ];
        };
        # Stage 11: ESP32-S3 Cardputer (ESP-IDF C, no Arduino)
        cardputer = pkgs.mkShell {
          packages = with pkgs; [ cmake ninja python3 ];
        };
      };
    };
}
