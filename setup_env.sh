# setup_env.sh -- environment for building and running esprop.
#
#   source setup_env.sh          # (bash or zsh; must be SOURCED, not executed)
#   mkdir -p build && cd build && cmake .. && make -j
#
# Edit the four *_PREFIX lines below. A "prefix" is the directory that contains
# bin/, lib/ (or lib64/), include/ for that package -- i.e. what you passed as
# CMAKE_INSTALL_PREFIX / --prefix when it was installed. Leave a line empty
# ("") to skip that package (HepMC3 and Pythia8 are optional; ROOT and Geant4
# are required).
#
# How to find them if you don't remember:
#   geant4-config --prefix        (or: find / -name Geant4Config.cmake 2>/dev/null)
#   root-config --prefix          (or: find / -name ROOTConfig.cmake 2>/dev/null)
#   find / -name HepMC3Config.cmake 2>/dev/null     -> prefix is 3 levels up
#   pythia8-config --prefix       (or: find / -name Pythia.h -path "*Pythia8*")
#   Homebrew: $(brew --prefix geant4), $(brew --prefix root), ...
#   conda:    $CONDA_PREFIX for all of them

# ============================ EDIT THESE ====================================
GEANT4_PREFIX="/home/bellis/GEANT4/geant4-v11.4.3-install"
ROOT_PREFIX="/home/bellis/root_install"
HEPMC3_PREFIX="/home/bellis/hepmc3-install/"     # optional ("" to skip)
PYTHIA8_PREFIX="/home/bellis/pythia8317"   # optional but STRONGLY recommended

# Geant4 data sets. Leave empty to use what geant4-config reports (normal case).
# Set this if you downloaded the data somewhere else (the directory that holds
# G4EMLOW*, G4ENSDFSTATE*, G4PARTICLEXS*, ...).
GEANT4_DATA_DIR=""
# ============================================================================

_es_ok=1
_es_say()  { printf '  %-10s %s\n' "$1" "$2"; }
_es_fail() { _es_say "$1" "MISSING: $2"; _es_ok=0; }

# Prepend to a colon-separated variable without duplicates.
_es_prepend() {  # _es_prepend VAR value
  local var="$1" val="$2" cur
  eval "cur=\${$var:-}"
  case ":$cur:" in *":$val:"*) ;; *) eval "export $var=\"$val\${cur:+:\$cur}\"" ;; esac
}

# Add a prefix's bin/, lib/, lib64/ and the prefix itself (for CMake).
_es_add_prefix() {
  local p="$1" d
  [ -d "$p/bin" ] && _es_prepend PATH "$p/bin"
  for d in lib lib64; do
    if [ -d "$p/$d" ]; then
      if [ "$(uname)" = "Darwin" ]; then _es_prepend DYLD_LIBRARY_PATH "$p/$d"
      else _es_prepend LD_LIBRARY_PATH "$p/$d"; fi
    fi
  done
  _es_prepend CMAKE_PREFIX_PATH "$p"
}

# Find "<Name>Config.cmake" under a prefix; echo its directory.
_es_find_cmake_config() {  # prefix Name
  find "$1" -maxdepth 5 \( -name "$2Config.cmake" -o -name "$(echo "$2" | tr '[:upper:]' '[:lower:]')-config.cmake" \) \
       2>/dev/null | head -1 | xargs -r dirname 2>/dev/null
}

echo "esprop environment:"

# ---------------------------------------------------------------- ROOT
if [ -n "$ROOT_PREFIX" ] && [ -d "$ROOT_PREFIX" ]; then
  # thisroot.sh sets ROOTSYS, PATH, (DY)LD_LIBRARY_PATH, PYTHONPATH, CMAKE_PREFIX_PATH
  # (conda ships a stub thisroot.sh that refuses to run; skip it there)
  if [ -f "$ROOT_PREFIX/bin/thisroot.sh" ] && [ ! -d "$ROOT_PREFIX/conda-meta" ]; then
    _es_here="$PWD"; cd "$ROOT_PREFIX/bin" && . ./thisroot.sh; cd "$_es_here"
  fi
  _es_add_prefix "$ROOT_PREFIX"
  ROOT_DIR="$(_es_find_cmake_config "$ROOT_PREFIX" ROOT)"
  [ -n "$ROOT_DIR" ] && export ROOT_DIR
  if command -v root-config >/dev/null 2>&1; then
    _es_say ROOT "$(root-config --version)  cxx=$(root-config --cflags | grep -o 'c++[0-9]*' | head -1)  [$ROOT_DIR]"
  else
    _es_fail ROOT "root-config not found under $ROOT_PREFIX/bin"
  fi
else
  _es_fail ROOT "ROOT_PREFIX='$ROOT_PREFIX' is not a directory"
fi

# ---------------------------------------------------------------- Geant4
if [ -n "$GEANT4_PREFIX" ] && [ -d "$GEANT4_PREFIX" ]; then
  # geant4.sh sets PATH, library path and (if data were installed) G4*DATA vars
  if [ -f "$GEANT4_PREFIX/bin/geant4.sh" ]; then
    # geant4.sh locates itself via BASH_SOURCE/$0; cd makes that robust in zsh too
    _es_here="$PWD"; cd "$GEANT4_PREFIX/bin" && . ./geant4.sh >/dev/null 2>&1; cd "$_es_here"
  fi
  _es_add_prefix "$GEANT4_PREFIX"
  Geant4_DIR="$(_es_find_cmake_config "$GEANT4_PREFIX" Geant4)"
  [ -n "$Geant4_DIR" ] && export Geant4_DIR
  if command -v geant4-config >/dev/null 2>&1; then
    _es_say Geant4 "$(geant4-config --version)  mt=$(geant4-config --has-feature multithreading)  [$Geant4_DIR]"
  else
    _es_fail Geant4 "geant4-config not found under $GEANT4_PREFIX/bin"
  fi
else
  _es_fail Geant4 "GEANT4_PREFIX='$GEANT4_PREFIX' is not a directory"
fi

# Geant4 data: export every G4*DATA variable, pointing at a directory that exists.
# geant4-config --datasets prints "NAME  ENVVAR  PATH" per data set. Some
# packagings (e.g. conda) drop the "G4" from directory names, so try both.
if command -v geant4-config >/dev/null 2>&1; then
  _es_missing=""
  while read -r _name _var _path; do
    [ -z "$_var" ] && continue
    _base="$(basename "$_path")"
    _dir="$(dirname "$_path")"
    [ -n "$GEANT4_DATA_DIR" ] && _dir="$GEANT4_DATA_DIR"
    _found=""
    for _cand in "$_dir/$_base" "$_dir/${_base#G4}"; do
      [ -d "$_cand" ] && { _found="$_cand"; break; }
    done
    if [ -n "$_found" ]; then export "$_var=$_found"
    else _es_missing="$_es_missing $_base"; fi
  done <<EOF
$(geant4-config --datasets 2>/dev/null)
EOF
  if [ -n "$_es_missing" ]; then
    _es_say G4data "MISSING:$_es_missing"
    _es_say ""     "-> run 'geant4-config --install-datasets' or set GEANT4_DATA_DIR"
    _es_ok=0
  else
    _es_say G4data "all data sets found (e.g. G4LEDATA=$G4LEDATA)"
  fi
fi

# ---------------------------------------------------------------- HepMC3
if [ -n "$HEPMC3_PREFIX" ]; then
  if [ -d "$HEPMC3_PREFIX" ]; then
    _es_add_prefix "$HEPMC3_PREFIX"
    HepMC3_DIR="$(_es_find_cmake_config "$HEPMC3_PREFIX" HepMC3)"
    if [ -n "$HepMC3_DIR" ]; then export HepMC3_DIR; _es_say HepMC3 "[$HepMC3_DIR]"
    else _es_fail HepMC3 "no HepMC3Config.cmake under $HEPMC3_PREFIX"; fi
  else
    _es_fail HepMC3 "HEPMC3_PREFIX='$HEPMC3_PREFIX' is not a directory"
  fi
else
  _es_say HepMC3 "skipped (gst input only)"
fi

# ---------------------------------------------------------------- Pythia8
if [ -n "$PYTHIA8_PREFIX" ]; then
  if [ -d "$PYTHIA8_PREFIX" ]; then
    _es_add_prefix "$PYTHIA8_PREFIX"
    export PYTHIA8="$PYTHIA8_PREFIX"          # CMakeLists looks in $PYTHIA8/bin
    if command -v pythia8-config >/dev/null 2>&1; then
      export PYTHIA8DATA="$(pythia8-config --xmldoc)"
      _es_say Pythia8 "$(grep -m1 -o 'PYTHIA_VERSION [0-9.]*' "$(pythia8-config --includedir)/Pythia8/Pythia.h" 2>/dev/null | awk '{print $2}')  [PYTHIA8DATA=$PYTHIA8DATA]"
    else
      for _x in "$PYTHIA8_PREFIX/share/Pythia8/xmldoc" "$PYTHIA8_PREFIX/xmldoc"; do
        [ -d "$_x" ] && export PYTHIA8DATA="$_x"
      done
      _es_fail Pythia8 "pythia8-config not in $PYTHIA8_PREFIX/bin (CMake needs it)"
    fi
    [ -d "${PYTHIA8DATA:-/nonexistent}" ] || _es_fail Pythia8 "xmldoc directory not found (PYTHIA8DATA)"
  else
    _es_fail Pythia8 "PYTHIA8_PREFIX='$PYTHIA8_PREFIX' is not a directory"
  fi
else
  _es_say Pythia8 "skipped -- WARNING: no semileptonic charm decays"
fi

# ---------------------------------------------------------------- summary
if [ "$_es_ok" = 1 ]; then
  echo "OK. Build with:  mkdir -p build && cd build && cmake .. && make -j"
else
  echo "Fix the MISSING items above (edit the *_PREFIX lines in setup_env.sh), then re-source."
fi
echo "CMAKE_PREFIX_PATH=$CMAKE_PREFIX_PATH"

unset -f _es_say _es_fail _es_prepend _es_add_prefix _es_find_cmake_config
unset _es_ok _es_missing _es_here _name _var _path _base _dir _found _cand _x
