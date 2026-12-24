#!/bin/bash
#
# Baut und installiert ModuleAllStar passend zur installierten SvxLink-Version.
#
#   ./scripts/build.sh              # Version automatisch erkennen, bauen, installieren
#   ./scripts/build.sh --no-install # nur bauen
#   SVXLINK_REF=26.05.2 ./scripts/build.sh   # Tag/Commit manuell vorgeben
#
set -euo pipefail

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK_DIR="${WORK_DIR:-$HOME/.cache/svxlink-module-allstar}"
SVXLINK_GIT="${SVXLINK_GIT:-https://github.com/sm0svx/svxlink.git}"
INSTALL=1
[ "${1:-}" = "--no-install" ] && INSTALL=0

info() { echo -e "\e[1;32m==>\e[0m $*"; }
die()  { echo -e "\e[1;31mFEHLER:\e[0m $*" >&2; exit 1; }
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO=sudo

# ---------------------------------------------------------------------------
# 1. SvxLink-Version ermitteln
# ---------------------------------------------------------------------------
if [ -z "${SVXLINK_REF:-}" ]; then
  command -v svxlink >/dev/null || die "svxlink nicht gefunden – SVXLINK_REF setzen"
  VER_LINE="$(svxlink --version 2>&1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+(\.[0-9]+)?(@[^ ]+)?' | head -1 || true)"
  [ -n "$VER_LINE" ] || die "Version nicht erkannt: '$(svxlink --version 2>&1 | head -1)' – SVXLINK_REF setzen"
  if [[ "$VER_LINE" == *@* ]]; then
    GITDESC="${VER_LINE#*@}"                     # z.B. 25.05.1-83-gf479562b oder 26.05.2
    if [[ "$GITDESC" =~ -g([0-9a-f]{7,})$ ]]; then
      SVXLINK_REF="${BASH_REMATCH[1]}"           # Entwicklungsstand -> Commit
    else
      SVXLINK_REF="$GITDESC"                     # Release -> Tag
    fi
    info "Installierte SvxLink-Version: $VER_LINE  ->  Quellstand $SVXLINK_REF"
  else
    PLAIN_VER="$VER_LINE"                        # nur z.B. 1.9.99.29 -> Commit wird nach dem Klonen gesucht
    info "Installierte SvxLink-Version: $PLAIN_VER (ohne Git-Stand)"
  fi
fi

# ---------------------------------------------------------------------------
# 2. Abhängigkeiten
# ---------------------------------------------------------------------------
if command -v apt-get >/dev/null; then
  PKGS="git cmake g++ make libsigc++-2.0-dev libpopt-dev tcl-dev libgcrypt20-dev
        libasound2-dev libopus-dev libspeex-dev libgsm1-dev libjsoncpp-dev
        libcurl4-openssl-dev libssl-dev"
  MISSING=$(for p in $PKGS; do dpkg -s "$p" >/dev/null 2>&1 || echo "$p"; done)
  if [ -n "$MISSING" ]; then
    info "Installiere Build-Abhängigkeiten: $MISSING"
    $SUDO apt-get install -y $MISSING
  fi
fi

# ---------------------------------------------------------------------------
# 3. SvxLink-Quellen holen
# ---------------------------------------------------------------------------
SRC="$WORK_DIR/svxlink"
mkdir -p "$WORK_DIR"
if [ ! -d "$SRC/.git" ]; then
  info "Klone SvxLink-Quellen nach $SRC"
  git clone "$SVXLINK_GIT" "$SRC"
fi
git -C "$SRC" fetch --tags --quiet origin || true
if [ -z "${SVXLINK_REF:-}" ]; then
  # Commit suchen, mit dem SVXLINK=<Version> in src/versions eingeführt wurde
  SVXLINK_REF="$(git -C "$SRC" log --all --reverse --format=%h -S"SVXLINK=$PLAIN_VER" -- src/versions | head -1)"
  [ -n "$SVXLINK_REF" ] || die "Kein Quellstand für SvxLink $PLAIN_VER gefunden – SVXLINK_REF setzen"
  info "SvxLink $PLAIN_VER  ->  Quellstand $SVXLINK_REF"
fi
git -C "$SRC" checkout --quiet --force "$SVXLINK_REF" || die "Quellstand $SVXLINK_REF nicht gefunden"
info "SvxLink-Quellstand: $(git -C "$SRC" describe --tags --always)"

# ---------------------------------------------------------------------------
# 4. Modul einhängen und bauen
# ---------------------------------------------------------------------------
MODSRC="$SRC/src/svxlink/modules/allstar"
rm -rf "$MODSRC"
cp -r "$REPO_DIR/src" "$MODSRC"
grep -q 'add_subdirectory(allstar)' "$SRC/src/svxlink/modules/CMakeLists.txt" || \
  echo 'add_subdirectory(allstar)' >> "$SRC/src/svxlink/modules/CMakeLists.txt"

BUILD="$WORK_DIR/build-$SVXLINK_REF"
mkdir -p "$BUILD"
info "Konfiguriere (cmake)"
cmake -S "$SRC/src" -B "$BUILD" -DUSE_QT=OFF -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr -DSYSCONF_INSTALL_DIR=/etc -DLOCAL_STATE_DIR=/var >/dev/null
info "Baue ModuleAllStar"
cmake --build "$BUILD" --target ModuleAllStar -- -j"$(nproc)"
SO="$BUILD/lib/ModuleAllStar.so"
[ -f "$SO" ] || die "Build fehlgeschlagen"
info "Fertig: $SO"

[ "$INSTALL" -eq 1 ] || exit 0

# ---------------------------------------------------------------------------
# 5. Installieren
# ---------------------------------------------------------------------------
MODDIR="$(dirname "$(find /usr /usr/local -name 'ModuleParrot.so' 2>/dev/null | head -1)")"
[ -d "$MODDIR" ] && [ "$MODDIR" != "." ] || die "SvxLink-Modulverzeichnis (ModuleParrot.so) nicht gefunden"
EVENTS_DIR="$(dirname "$(find /usr /usr/local -path '*events.d/Parrot.tcl' 2>/dev/null | head -1)")"
[ -d "$EVENTS_DIR" ] && [ "$EVENTS_DIR" != "." ] || EVENTS_DIR=/usr/share/svxlink/events.d
CONF_DIR=/etc/svxlink/svxlink.d

$SUDO install -m 644 "$SO" "$MODDIR/"
$SUDO install -m 644 "$REPO_DIR/src/AllStar.tcl" "$EVENTS_DIR/"
if [ -f "$CONF_DIR/ModuleAllStar.conf" ]; then
  info "$CONF_DIR/ModuleAllStar.conf existiert – wird nicht überschrieben"
else
  $SUDO install -m 644 "$REPO_DIR/src/ModuleAllStar.conf" "$CONF_DIR/"
  info "Konfiguration installiert: $CONF_DIR/ModuleAllStar.conf (ASL_HOST anpassen!)"
fi
info "Installiert nach $MODDIR und $EVENTS_DIR"
echo
echo "Nächste Schritte:"
echo "  1. ModuleAllStar in MODULES= der Logik eintragen (/etc/svxlink/svxlink.conf)"
echo "  2. ASL_HOST/BIND_ADDR in $CONF_DIR/ModuleAllStar.conf prüfen"
echo "  3. sudo systemctl restart svxlink"
