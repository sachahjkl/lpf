{
  description = "LPF: Language Plugin Format — binary protocol, shared-memory ring transport, and plugin ABI for code editors.";

  nixConfig = {
    extra-substituters = ["https://cache.froment.software"];
    extra-trusted-public-keys = ["homelab-cache-1:ZaUHSv8slKsAKc9kd0AGI8p1HUjUumfho7ShgUVlnUg="];
  };

  inputs = {
    nixpkgs.url = "https://flakehub.com/f/NixOS/nixpkgs/0.2611";
    formula = {
      url = "github:sachahjkl/formula/v0.11.0";
      inputs.nixpkgs.follows = "nixpkgs";
    };
    git-hooks = {
      url = "https://flakehub.com/f/cachix/git-hooks.nix/0.1";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = inputs: let
    system = "x86_64-linux";
    pkgs = inputs.nixpkgs.legacyPackages.${system};
    formulaPkg = inputs.formula.packages.${system}.default;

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

    providerPkg = pkgs.stdenvNoCC.mkDerivation {
      pname = "lpf-provider";
      version = "0.1.0";
      src = pkgs.lib.cleanSource ./.;
      nativeBuildInputs = [formulaPkg];
      buildPhase = ''
        runHook preBuild
        mkdir -p build
        formula --release build src/provider_bin -o build/lpf_provider
        runHook postBuild
      '';
      installPhase = ''
        runHook preInstall
        mkdir -p $out/bin
        cp build/lpf_provider $out/bin/lpf_provider
        chmod 0755 $out/bin/lpf_provider
        runHook postInstall
      '';
    };

    testCheck = pkgs.stdenvNoCC.mkDerivation {
      pname = "lpf-tests";
      version = "0.1.0";
      src = pkgs.lib.cleanSource ./.;
      nativeBuildInputs = [formulaPkg];
      buildPhase = ''
        runHook preBuild
        mkdir -p build
        formula check --target windows src/wire
        formula check --target modus src/wire
        formula check --target windows src/transport
        formula check --target windows src/doc_store
        formula build src/provider_bin -o build/lpf_provider
        formula test src/tests
        runHook postBuild
      '';
      installPhase = ''
        mkdir -p $out
        touch $out/passed
      '';
    };
  in {
    formatter.${system} = pkgs.alejandra;

    packages.${system} = {
      default = providerPkg;
      provider = providerPkg;
    };

    checks.${system} = {
      pre-commit = preCommitCheck;
      tests = testCheck;
    };

    devShells.${system}.default = pkgs.mkShell {
      packages = preCommitCheck.enabledPackages ++ [formulaPkg];
      inherit (preCommitCheck) shellHook;
    };
  };
}
