###############################################################################
#
# AllStar module event handlers
#
# Ansagen: Sounddatei Core/allstar (z.B. sounds/de_DE/Core/allstar.wav).
# Fehlt sie, wird "A S L" buchstabiert.
#
###############################################################################

#
# Namespace muss zu NAME in [ModuleAllStar] passen
#
namespace eval AllStar {

# Load Module core handlers
sourceTclWithOverrides "Module.tcl"
mixin Module


#
# Modulname ansagen: eigene Sounddatei, sonst buchstabieren
#
proc say_name {} {
  if {![::playMsg "Core" "allstar" 0]} {
    spellWord "ASL";
  }
}


#
# Ansage beim Aktivieren
#
proc activating_module {} {
  ::playMsg "Default" "activating";
  playSilence 100;
  say_name;
  playSilence 200;
}


#
# Ansage beim Deaktivieren
#
proc deactivating_module {} {
  ::playMsg "Default" "deactivating";
  playSilence 100;
  say_name;
  playSilence 200;
}


#
# Hilfe (0#)
#
proc play_help {} {
  say_name;
  playSilence 200;
}


#
# Unbekannter Unterbefehl
#
proc unknown_command {cmd} {
  playNumber $cmd;
  playMsg "unknown_command";
}


# end of namespace
}


#
# This file has not been truncated
#
