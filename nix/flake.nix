# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
{
  description = "Thoughtcrime pinned toolchains";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/50ab793786d9de88ee30ec4e4c24fb4236fc2674";

  outputs = { nixpkgs, ... }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };

      windows = target:
        let
          cross = import nixpkgs {
            localSystem = system;
            crossSystem = target;
          };
          cc = cross.stdenv.cc;
        in pkgs.mkShell {
          packages = [ pkgs.cmake pkgs.python3 cc ];
          TC_CC = "${cc}/bin/${cc.targetPrefix}cc";
          shellHook = ''
            export CXX="${cc}/bin/${cc.targetPrefix}c++"
          '';
        };
    in {
      devShells.${system} = {
        # `./build nix`: a native build without distribution packages.
        build = pkgs.mkShell {
          packages = with pkgs; [ bash cmake ninja gcc pkg-config git ];
        };
        # Portable and PortMaster builds: zig cc against glibc 2.30.
        portable = pkgs.mkShellNoCC {
          packages = with pkgs; [ cmake ninja python3 zig_0_13 ];
        };
        windows-x86 = windows nixpkgs.lib.systems.examples.mingw32;
        windows-x86_64 = windows nixpkgs.lib.systems.examples.mingwW64;
        windows-arm64 = windows nixpkgs.lib.systems.examples.ucrtAarch64;
        android = pkgs.mkShell {
          packages = with pkgs; [ cmake ninja python3 jdk17 ];
        };
        appimage = pkgs.mkShellNoCC {
          packages = with pkgs; [ appimagekit squashfsTools python3 ];
        };
      };
    };
}
