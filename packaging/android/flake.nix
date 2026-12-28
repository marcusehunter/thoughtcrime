# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
{
  description = "Thoughtcrime Android build tools";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/50ab793786d9de88ee30ec4e4c24fb4236fc2674";
  outputs = { nixpkgs, ... }: {
    devShells.x86_64-linux.default =
      let pkgs = import nixpkgs { system = "x86_64-linux"; };
      in pkgs.mkShell {
        packages = [ pkgs.cmake pkgs.ninja pkgs.python3 pkgs.jdk17 ];
      };
  };
}
