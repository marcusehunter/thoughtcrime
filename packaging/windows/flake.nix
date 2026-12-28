# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
{
  description = "Thoughtcrime Windows cross-build shells";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/50ab793786d9de88ee30ec4e4c24fb4236fc2674";

  outputs = { nixpkgs, ... }:
    let
      system = "x86_64-linux";
      native = import nixpkgs { inherit system; };
      shellFor = target:
        let
          cross = import nixpkgs {
            localSystem = system;
            crossSystem = target;
          };
          cc = cross.stdenv.cc;
        in native.mkShell {
          packages = [ native.cmake native.python3 cc ];
          TC_CC = "${cc}/bin/${cc.targetPrefix}cc";
          shellHook = ''
            export CXX="${cc}/bin/${cc.targetPrefix}c++"
          '';
        };
    in {
      devShells.${system} = {
        x86 = shellFor nixpkgs.lib.systems.examples.mingw32;
        x86_64 = shellFor nixpkgs.lib.systems.examples.mingwW64;
        arm64 = shellFor nixpkgs.lib.systems.examples.ucrtAarch64;
      };
    };
}
