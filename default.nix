{ pkgs ? import <nixpkgs> {}
, lib ? pkgs.lib
, stdenv ? pkgs.stdenv
, runCommand ? pkgs.runCommand
, nix-gitignore ? pkgs.nix-gitignore
, mkShell ? pkgs.mkShell

, gcc ? pkgs.gcc
, shellcheck ? pkgs.shellcheck
, time ? pkgs.time
, gawk ? pkgs.gawk
, valgrind ? pkgs.valgrind

, inNixShell ? false
}:

let
  projectName = "lispico";

  shell = mkShell {
    pname = "${projectName}-shell";

    packages =
      [
        gcc
        shellcheck

        # For testing scripts
        time # For memory footprint measurements and evaluation time
        gawk
      ]
      # For Memcheck leak and invalid-access tests
      ++ lib.optional stdenv.hostPlatform.isLinux valgrind
      ;
  };

  lispico = stdenv.mkDerivation (lib.fix (self: {
    pname = projectName;
    version = "0.0.0";

    meta = {
      description = "A general-purpose, explicitly typed Lisp-like scripting language interpreter";
      homepage = "https://github.com/unclechu/lispico";
      license = lib.licenses.mit;
      mainProgram = self.pname;
      platforms = lib.platforms.unix;
    };

    src = nix-gitignore.gitignoreFilterRecursiveSource (path: type:
      (type == "directory" && builtins.baseNameOf path == "src") ||
      (type == "regular" && (lib.hasSuffix ".c" path || lib.hasSuffix ".h" path))
    ) [] ./.;

    dontConfigure = true;

    nativeBuildInputs = [
      # No extra dependencies needed
    ];

    buildInputs = [
      # No extra dependencies needed
    ];

    buildPhase = ''
      runHook preBuild
      (
        set -- # Clear "$@" in this subshell
        MAIN_SOURCE_FILE=interpreter.c
        OUTPUT_EXECUTABLE_NAME=${lib.escapeShellArg self.pname}
        ${builtins.readFile ./build.sh}
      )
      runHook postBuild
    '';

    installPhase = ''
      runHook preInstall
      install -Dm755 \
        ${lib.escapeShellArg self.pname} \
        "$out/bin/"${lib.escapeShellArg self.pname}
      runHook postInstall
    '';
  }));
in

(if inNixShell then shell else {}) // {
  inherit shell;
  inherit lispico;
}
