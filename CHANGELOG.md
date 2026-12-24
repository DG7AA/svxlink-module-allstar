# Changelog

## 1.6.0 – 2026-12-24
- Beim Beenden des Moduls werden alle ASL-Verbindungen getrennt (`DISCONNECT_ON_EXIT=1`)
- `LOCAL_TIMEOUT` (Standard 600 s): ohne lokale Aktivität auf dem Relais wird getrennt
  und das Modul beendet; Audio aus ASL hält es nicht offen
- `build.sh`: erkennt SvxLink-Versionen ohne Git-Stand (z.B. `1.9.99.29`) und sucht den passenden Quellstand selbst
- `build.sh`: läuft auch als root ohne `sudo`

## 1.5.1 – 2026-12-20
- Statusdatei für Dashboards (`STATUS_FILE`, Standard `/dev/shm/svxlink_allstar.json`):
  Modulzustand, AMI, verbundene Nodes mit Tastzustand, Audio und Last Heard als JSON,
  bei Änderungen und alle 5 s geschrieben – unabhängig von Log-Länge und Log-Rotation

## 1.5.0 – 2026-12-19
- Inaktivitäts-Timeout wie beim EchoLink-Modul: `TIMEOUT` läuft nur, wenn keine
  ASL-Verbindung besteht und die Logik ruhig ist (benötigt AMI-Daten; ohne AMI
  wie bisher nur nach Logik-Aktivität). Standard in der Beispielkonfiguration: 120 s

## 1.4.0 – 2026-12-19
- Ansage des Modulnamens über die Sounddatei `Core/allstar` (Fallback: "A S L" buchstabiert)
- Log-Zeilen `AllStar: Audio start` / `Audio stop (x s)` für Sprachaktivität aus ASL
- Optionale Abfrage des Linkstatus über das Asterisk Manager Interface
  (`RptStatus`/`XStat`, `RPT_ALINKS`): Log-Zeilen für verbundene/getrennte Nodes,
  `Connected nodes: …` und `Talker start/stop on node …`
- Neue Parameter `ASL_NODE`, `AMI_HOST`, `AMI_PORT`, `AMI_USER`, `AMI_SECRET`, `AMI_POLL_MS`

## 1.3.0 – 2026-12-19
- Kurzbefehl `1#`: trennt alle Verbindungen (sendet `*76#`, ASL: `76 = ilink,6`),
  konfigurierbar über `DISCONNECT_ALL_CMD` / `DISCONNECT_ALL_DTMF`

## 1.2.1 – 2026-12-19
- Langer, sehr leiser Nachlauf nach DTMF-Befehlen (`DTMF_TAIL_MS`, Standard 800 ms).
  Ohne ihn erkennt `chan_usrp` das Ende der Aussendung nicht, und ASL sendet
  danach nicht mehr zum Relais
- Doku: `linktolink = yes` aus dem ASL-Beispiel entfernt

## 1.2.0 – 2026-12-18
- DTMF-Weiterleitung: Unterbefehle im Modul (z. B. `355553#`) werden als
  `*355553#` per DTMF-Ton an AllStarLink gesendet (verbinden/trennen/Status)

## 1.1.0 – 2026-12-18
- `TX_GAIN` / `RX_GAIN`: getrennte Pegelregelung nur für den AllStar-Weg

## 1.0.0 – 2026-12-18
- Erste Version: USRP-Anbindung an AllStarLink (chan_usrp), Aktivierung per
  DTMF wie EchoLink/Parrot, `MUTE_LOGIC_LINKING` schaltet Reflector-Links stumm
