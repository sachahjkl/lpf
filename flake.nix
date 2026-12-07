{
  description = "LPF: Language Plugin Format — binary protocol specification, shared-memory ring transport contract, and C11 ABI header for code editors.";

  inputs = {
    nixpkgs.url = "https://flakehub.com/f/NixOS/nixpkgs/0.2611";
    git-hooks = {
      url = "https://flakehub.com/f/cachix/git-hooks.nix/0.1";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = inputs: let
    system = "x86_64-linux";
    pkgs = inputs.nixpkgs.legacyPackages.${system};

    preCommitCheck = inputs.git-hooks.lib.${system}.run {
      package = pkgs.prek;
      src = ./.;
      hooks = {
        alejandra.enable = true;
        deadnix.enable = true;
        statix.enable = true;
        end-of-file-fixer.enable = true;
        trim-trailing-whitespace.enable = true;
      };
    };

    headerPkg = pkgs.stdenvNoCC.mkDerivation {
      pname = "lpf-spec";
      version = "1.0.0";
      src = pkgs.lib.cleanSource ./.;
      installPhase = ''
        mkdir -p $out/include $out/share/doc/lpf
        cp include/lpf.h $out/include/lpf.h
        cp -r docs/* $out/share/doc/lpf/
      '';
    };

    cHeaderCheck = pkgs.stdenv.mkDerivation {
      pname = "lpf-c-header-check";
      version = "1.0.0";
      src = pkgs.lib.cleanSource ./.;
      buildPhase = ''
        cat << 'EOF' > check.c
        #include "include/lpf.h"
        int main(void) { return 0; }
        EOF
        $CC -std=c11 -Wall -Wextra -Werror check.c -o check_bin
        ./check_bin
      '';
      installPhase = ''
        mkdir -p $out
        touch $out/passed
      '';
    };
  in {
    formatter.${system} = pkgs.alejandra;

    packages.${system} = {
      default = headerPkg;
      spec = headerPkg;
    };

    checks.${system} = {
      pre-commit = preCommitCheck;
      c-header = cHeaderCheck;
    };

    devShells.${system}.default = pkgs.mkShell {
      packages = preCommitCheck.enabledPackages ++ [pkgs.gcc];
      inherit (preCommitCheck) shellHook;
    };
  };
}
