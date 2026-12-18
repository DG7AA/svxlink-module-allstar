###############################################################################
#
# AllStar module event handlers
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
# Ansage beim Aktivieren: "activating A S L" (ohne eigene Sounddatei)
#
proc activating_module {} {
  ::playMsg "Default" "activating";
  playSilence 100;
  spellWord "ASL";
  playSilence 200;
}


#
# Ansage beim Deaktivieren
#
proc deactivating_module {} {
  ::playMsg "Default" "deactivating";
  playSilence 100;
  spellWord "ASL";
  playSilence 200;
}


#
# Hilfe (0#) – keine Sounddatei vorhanden, daher nur Modulname
#
proc play_help {} {
  spellWord "ASL";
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
